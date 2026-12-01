/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License, distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "dadchat_replay.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "dadchat_replay_core.h"
#include "muse_avatar.h"
#include "muse_chat.h"
#include "muse_state.h"
#include "muse_voice.h"

#define TAG "link.dadchat_replay"

#define REPLAY_DIR "/files/dadchat/replay"
#define REPLAY_INDEX_PATH "/files/dadchat/replay/index"
#define REPLAY_INDEX_TMP_PATH "/files/dadchat/replay/index.tmp"
#define REPLAY_TASK_STACK 6144
#define REPLAY_TASK_PRIO 2
#define REPLAY_QUEUE_LEN 1
/* The voice task takes a queued clip when idle; a turn in progress
 * holds it. Waiting this long per part, then giving up, keeps a
 * stuck replay from pinning the task. */
#define REPLAY_SLOT_WAIT_MS 60000
#define REPLAY_SLOT_POLL_MS 50
/* Wall-clock seconds before this are "not synced" (the device had no
 * clock yet); such notes store received_at 0 and show no age. */
#define REPLAY_EPOCH_FLOOR 1700000000LL

typedef enum {
    REPLAY_LATEST,
    REPLAY_OLDER,
} replay_req_t;

static SemaphoreHandle_t s_lock;    /* guards s_index + s_loaded */
static dadchat_replay_index_t *s_index;   /* PSRAM, loaded lazily */
static bool s_loaded;
static int s_count_cached;   /* atomic: the home tick reads it without the lock */
static QueueHandle_t s_queue;
static bool s_task_started;
static int s_cursor = -1;   /* the selected entry: -1 means the newest */

/* The lock is taken with a bounded wait everywhere: the home tick
 * must never block the LVGL task on a slow flash operation. */
static bool lock_take(void)
{
    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
        if (!s_lock) return false;
    }
    return xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE;
}

static void ensure_index_locked(void)
{
    if (s_loaded) return;
    if (!s_index) {
        s_index = heap_caps_malloc(sizeof(*s_index), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (s_index) {
        dadchat_replay_index_init(s_index);
        if (muse_avatar_files_mount()) {
            FILE *f = fopen(REPLAY_INDEX_PATH, "r");
            if (f) {
                char *text = heap_caps_malloc(4096, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (text) {
                    size_t n = fread(text, 1, 4095, f);
                    text[n] = '\0';
                    dadchat_replay_index_load(s_index, text);
                    free(text);
                }
                fclose(f);
            }
        }
        s_count_cached = s_index->count;
    }
    s_loaded = true;
}

static bool save_index_locked(void)
{
    if (!s_index) return false;
    char *text = heap_caps_malloc(4096, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!text) return false;
    size_t n = dadchat_replay_index_save(s_index, text, 4096);
    bool ok = n > 0 || s_index->count == 0;
    if (ok) {
        FILE *f = fopen(REPLAY_INDEX_TMP_PATH, "w");
        if (f) {
            if (n && fwrite(text, 1, n, f) != n) ok = false;
            if (fclose(f) != 0) ok = false;
        } else {
            ok = false;
        }
        if (ok && rename(REPLAY_INDEX_TMP_PATH, REPLAY_INDEX_PATH) != 0) ok = false;
    }
    free(text);
    if (ok) s_count_cached = s_index->count;
    return ok;
}

/* Deletes replay files no index entry references (evicted entries,
 * or orphans of an interrupted store). Runs after every store. */
static void reconcile_locked(void)
{
    DIR *d = opendir(REPLAY_DIR);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);
        if (n < 5 || strcmp(e->d_name + n - 4, ".mp3") != 0) continue;
        char base[DADCHAT_REPLAY_MAX_BASE_LEN];
        int part = 0;
        bool keep = false;
        if (s_index && dadchat_replay_split_basename(e->d_name, base, sizeof(base), &part)) {
            for (int i = 0; i < s_index->count && !keep; i++) {
                const dadchat_replay_entry_t *en = &s_index->entries[i];
                if (strcmp(en->base, base) != 0) continue;
                char want[96];
                for (int p = 1; p <= en->parts; p++) {
                    if (dadchat_replay_part_name(want, sizeof(want), en->base, p, en->parts) &&
                        strcmp(want, e->d_name) == 0) {
                        keep = true;
                        break;
                    }
                }
            }
        }
        if (!keep) {
            char path[128];
            snprintf(path, sizeof(path), "%s/%s", REPLAY_DIR, e->d_name);
            unlink(path);
        }
    }
    closedir(d);
}

static int64_t wall_now(void)
{
    time_t now = time(NULL);
    if (now < REPLAY_EPOCH_FLOOR) return 0;
    return (int64_t)now;
}

void dadchat_replay_store(const char *vm_path, const uint8_t *mp3, size_t len)
{
    if (!dadchat_replay_is_family_voice(vm_path) || !mp3 || !len) return;
    const char *base = strrchr(vm_path, '/');
    base = base ? base + 1 : vm_path;
    char msg_base[DADCHAT_REPLAY_MAX_BASE_LEN];
    int part = 0;
    if (!dadchat_replay_split_basename(base, msg_base, sizeof(msg_base), &part)) {
        ESP_LOGW(TAG, "not storing %s: not a note file", base);
        return;
    }
    if (!lock_take()) {
        ESP_LOGW(TAG, "not storing %s: index busy", base);
        return;
    }
    ensure_index_locked();
    bool stored = false;
    if (s_index && muse_avatar_files_mount()) {
        mkdir("/files/dadchat", 0777);
        mkdir(REPLAY_DIR, 0777);
        char path[128];
        snprintf(path, sizeof(path), "%s/%s", REPLAY_DIR, base);
        FILE *f = fopen(path, "w");
        if (f) {
            stored = fwrite(mp3, 1, len, f) == len && fclose(f) == 0;
            if (!stored) unlink(path);
        }
        if (stored) {
            if (dadchat_replay_index_add(s_index, msg_base, part, (uint32_t)len,
                                         wall_now(), DADCHAT_REPLAY_SENDER_DAD)) {
                if (!save_index_locked()) {
                    ESP_LOGW(TAG, "stored %s but the index did not save", base);
                }
            } else {
                /* Over the caps even alone: drop the file again. */
                unlink(path);
                stored = false;
            }
        }
        reconcile_locked();
    }
    xSemaphoreGive(s_lock);
    if (stored) {
        ESP_LOGI(TAG, "stored %s for replay (%u bytes, %d stored)", base, (unsigned)len,
                 s_count_cached);
    } else {
        ESP_LOGW(TAG, "could not store %s for replay", base);
    }
}

int dadchat_replay_count(void)
{
    return s_count_cached;
}

/* The age line for a long-press step ("爸爸 · 12 分鐘前"); just the
 * sender when either time is unknown. */
static void show_entry_caption(const dadchat_replay_entry_t *e)
{
    int64_t now = wall_now();
    char age[32] = "";
    if (e->received_at > 0 && now > e->received_at) {
        int64_t s = now - e->received_at;
        if (s < 60) {
            snprintf(age, sizeof(age), "剛剛");
        } else if (s < 3600) {
            snprintf(age, sizeof(age), "%lld 分鐘前", (long long)(s / 60));
        } else if (s < 86400) {
            snprintf(age, sizeof(age), "%lld 小時前", (long long)(s / 3600));
        } else {
            snprintf(age, sizeof(age), "%lld 天前", (long long)(s / 86400));
        }
    }
    if (age[0]) {
        muse_state_set_caption("%s · %s", e->sender, age);
    } else {
        muse_state_set_caption("%s", e->sender);
    }
}

/* Plays one stored entry, part by part, through the voice task's
 * clip slot. Between parts it waits only for the slot to free — the
 * voice task takes each clip when idle and plays them in order, so
 * no duration wait is needed. False when nothing could be queued. */
static bool play_entry(const dadchat_replay_entry_t *e)
{
    for (int p = 1; p <= e->parts; p++) {
        char name[96];
        if (!dadchat_replay_part_name(name, sizeof(name), e->base, p, e->parts)) continue;
        char path[128];
        snprintf(path, sizeof(path), "%s/%s", REPLAY_DIR, name);
        FILE *f = fopen(path, "r");
        if (!f) {
            ESP_LOGW(TAG, "replay file missing: %s", name);
            continue;
        }
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (size <= 0 || size > 512 * 1024) {
            fclose(f);
            continue;
        }
        uint8_t *mp3 = heap_caps_malloc((size_t)size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!mp3) {
            fclose(f);
            continue;
        }
        if (fread(mp3, 1, (size_t)size, f) != (size_t)size) {
            free(mp3);
            fclose(f);
            continue;
        }
        fclose(f);
        int16_t *pcm = NULL;
        size_t frames = muse_hatch_mp3_decode(mp3, (size_t)size, &pcm);
        free(mp3);
        if (!frames || !pcm) {
            free(pcm);
            continue;
        }
        /* Queue the clip; if the slot is busy, wait for it to free. */
        int64_t deadline = esp_timer_get_time() + (int64_t)REPLAY_SLOT_WAIT_MS * 1000;
        while (!muse_voice_request_mp3_play(pcm, frames)) {
            if (esp_timer_get_time() >= deadline) break;
            vTaskDelay(pdMS_TO_TICKS(REPLAY_SLOT_POLL_MS));
        }
        if (muse_voice_clip_waiting()) {
            /* The request landed (or is still queued behind a turn):
             * the voice task owns pcm from here. Wait for it to take
             * the clip before queueing the next part. */
            while (muse_voice_clip_waiting()) {
                if (esp_timer_get_time() >= deadline) break;
                vTaskDelay(pdMS_TO_TICKS(REPLAY_SLOT_POLL_MS));
            }
        } else {
            /* Never queued (still busy after the wait): drop it. */
            free(pcm);
            return false;
        }
    }
    return true;
}

static void replay_task(void *arg)
{
    (void)arg;
    for (;;) {
        replay_req_t req;
        if (xQueueReceive(s_queue, &req, portMAX_DELAY) != pdPASS) continue;
        if (!lock_take()) continue;
        ensure_index_locked();
        dadchat_replay_entry_t e;
        bool have = false;
        if (s_index && s_index->count) {
            if (s_cursor < 0 || s_cursor >= s_index->count) s_cursor = s_index->count - 1;
            if (req == REPLAY_OLDER && s_cursor > 0) s_cursor--;
            e = s_index->entries[s_cursor];
            have = true;
            if (req == REPLAY_OLDER) show_entry_caption(&e);
        }
        xSemaphoreGive(s_lock);
        if (!have) continue;
        if (req == REPLAY_LATEST) {
            play_entry(&e);
            s_cursor = -1;   /* a played selection is consumed */
        }
    }
}

static bool ensure_task(void)
{
    if (s_task_started) return true;
    if (!s_queue) s_queue = xQueueCreate(REPLAY_QUEUE_LEN, sizeof(replay_req_t));
    if (s_queue &&
        xTaskCreate(replay_task, "dadchat_replay", REPLAY_TASK_STACK, NULL,
                    REPLAY_TASK_PRIO, NULL) == pdPASS) {
        s_task_started = true;
    }
    return s_task_started;
}

void dadchat_replay_request_latest(void)
{
    if (!ensure_task()) return;
    replay_req_t req = REPLAY_LATEST;
    if (xQueueSend(s_queue, &req, 0) != pdPASS) {
        /* A request is already queued: the newest is what it plays
         * anyway when the cursor is at the newest; otherwise the
         * queued one wins and this tap is dropped. */
        ESP_LOGW(TAG, "replay busy: dropping a tap");
    }
}

void dadchat_replay_request_older(void)
{
    if (!ensure_task()) return;
    replay_req_t req = REPLAY_OLDER;
    if (xQueueSend(s_queue, &req, 0) != pdPASS) {
        ESP_LOGW(TAG, "replay busy: dropping a long press");
    }
}
