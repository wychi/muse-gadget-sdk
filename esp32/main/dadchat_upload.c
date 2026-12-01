// Copyright (c) Meta Platforms, Inc. and affiliates.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

/* Dad Chat: the kid->dad leg's firmware half.
 *
 * The gadget streams a PTT note as a live turn, and the platform only
 * hands Muse the transcript — the raw voice never reaches the backend.
 * So, once a note's audio has gone up to Muse, this module also files
 * the recording as a WAV on the VM (POST /fs/upload), where the backend
 * (dad-chat-relay) picks it up and forwards the kid's actual voice to
 * the right Dad Chat side chat. The node id in the path is the device
 * identity, so the backend routes by folder.
 *
 * Best-effort: the live turn is the note's delivery to Muse, and this
 * file is an extra. A failed upload is logged and the recording
 * dropped, never retried forever — holding it would pin up to 1.9 MB
 * of PSRAM (a 60 s note) and block the next recording.
 */

#include "dadchat_upload_core.h"

#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "identity.h"
#include "muse_voice.h"
#include "noise_control.h"

#define TAG "link.dadchat_up"

/* A 60 s note is ~1.9 MB of PSRAM; two queued plus one in flight is
 * already more than the board keeps free, so the queue is short and
 * the oldest queued note is dropped for the newest (the kid's latest
 * message is the one dad most needs). */
#define UPLOAD_QUEUE_LEN 2
#define UPLOAD_TASK_STACK 4096
#define UPLOAD_TASK_PRIO 2
/* The whole upload (open, stream, reply) gets this long. */
#define UPLOAD_DEADLINE_US (120LL * 1000000)
#define UPLOAD_SEND_WAIT_MS 5000
#define UPLOAD_OPEN_RETRY_MS 5000

typedef struct {
    int16_t *pcm;   /* PSRAM, owned by the uploader once queued */
    size_t frames;
    dadchat_room_t room;   /* the standby face's pick for this note */
} upload_item_t;

static QueueHandle_t s_queue;
static bool s_task_started;
static uint32_t s_seq;   /* per-boot note counter; the upload task only */

/* The reply to the one POST in flight, written on the Noise session
 * task. Same shape as audio_fetch's s_req, separate so the two
 * can't cross replies. */
static struct {
    SemaphoreHandle_t lock;
    uint32_t gen;
    int status;   /* HTTP status, or a noise_ctrl_req_cb failure below 0 */
    bool done;
} s_resp;

static void resp_on_frame(void *ctx, int status, const uint8_t *data, size_t len, bool end)
{
    (void)data;
    (void)len;
    xSemaphoreTake(s_resp.lock, portMAX_DELAY);
    if ((uint32_t)(uintptr_t)ctx == s_resp.gen && !s_resp.done) {
        if (status) s_resp.status = status;
        s_resp.done = end || status < 0;
    }
    xSemaphoreGive(s_resp.lock);
}

static bool resp_done(void)
{
    xSemaphoreTake(s_resp.lock, portMAX_DELAY);
    bool done = s_resp.done;
    xSemaphoreGive(s_resp.lock);
    return done;
}

typedef struct {
    int64_t id;
    bool failed;
} send_ctx_t;

static bool upload_send(void *ctx, const void *data, size_t len, bool end_body)
{
    send_ctx_t *sc = (send_ctx_t *)ctx;
    if (sc->failed) return false;
    if (!noise_ctrl_req_send(sc->id, data, len, end_body, UPLOAD_SEND_WAIT_MS)) {
        sc->failed = true;
        return false;
    }
    return true;
}

/* Uploads one note's WAV and frees nothing (the caller frees pcm).
 * False when the file didn't land. The room tag in the filename is
 * the relay's routing label (muse_dadchat_room_core.h). */
static bool upload_one(int16_t *pcm, size_t frames, dadchat_room_t room)
{
    const char *node = identity_node_id();
    if (!node || !node[0]) {
        ESP_LOGW(TAG, "no node id: not uploading a %.1fs note", (double)frames / DADCHAT_UPLOAD_RATE);
        return false;
    }
    char path[160];
    size_t path_len = dadchat_upload_path(path, sizeof(path), node, ++s_seq, esp_random(), room);
    if (!path_len) {
        ESP_LOGW(TAG, "no path for a %.1fs note", (double)frames / DADCHAT_UPLOAD_RATE);
        return false;
    }
    const char *headers[] = {"content-type",
                             "multipart/form-data; boundary=" DADCHAT_UPLOAD_BOUNDARY,
                             NULL};
    xSemaphoreTake(s_resp.lock, portMAX_DELAY);
    uint32_t token = ++s_resp.gen;
    s_resp.status = 0;
    s_resp.done = false;
    xSemaphoreGive(s_resp.lock);

    int64_t id = noise_ctrl_req_open("POST", "/fs/upload", headers, false,
                                     resp_on_frame, (void *)(uintptr_t)token);
    if (!id) {
        /* The session may be reconnecting after the turn: one retry. */
        vTaskDelay(pdMS_TO_TICKS(UPLOAD_OPEN_RETRY_MS));
        id = noise_ctrl_req_open("POST", "/fs/upload", headers, false,
                                 resp_on_frame, (void *)(uintptr_t)token);
    }
    if (!id) {
        ESP_LOGW(TAG, "no VM session: not uploading %s", path);
        return false;
    }
    send_ctx_t sc = {.id = id, .failed = false};
    if (!dadchat_upload_emit(upload_send, &sc, pcm, frames, path)) {
        ESP_LOGW(TAG, "could not stream %s", path);
        noise_ctrl_req_cancel(id);
        return false;
    }
    int64_t deadline = esp_timer_get_time() + UPLOAD_DEADLINE_US;
    while (!resp_done()) {
        if (esp_timer_get_time() >= deadline) break;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    xSemaphoreTake(s_resp.lock, portMAX_DELAY);
    s_resp.gen++;   /* drop anything still to come for this request */
    int status = s_resp.status;
    bool done = s_resp.done;
    xSemaphoreGive(s_resp.lock);
    if (id && !done) noise_ctrl_req_cancel(id);
    if (!done || status < 200 || status >= 300) {
        ESP_LOGW(TAG, "upload of %s failed (HTTP %d, done=%d)", path, status, (int)done);
        return false;
    }
    ESP_LOGI(TAG, "uploaded a %.1fs voice note to %s (HTTP %d)",
             (double)frames / DADCHAT_UPLOAD_RATE, path, status);
    return true;
}

static void upload_task(void *arg)
{
    (void)arg;
    for (;;) {
        upload_item_t item;
        if (xQueueReceive(s_queue, &item, portMAX_DELAY) != pdPASS) continue;
        upload_one(item.pcm, item.frames, item.room);
        free(item.pcm);
    }
}

void dadchat_upload_submit(int16_t *pcm, size_t frames, dadchat_room_t room)
{
    /* Takes ownership of pcm in all cases: frees it when there is
     * nothing to upload, or when the upload can't be queued. */
    if (!pcm || !frames) {
        free(pcm);
        return;
    }
    if (!s_task_started) {
        if (!s_queue) {
            s_queue = xQueueCreate(UPLOAD_QUEUE_LEN, sizeof(upload_item_t));
        }
        if (!s_resp.lock) {
            s_resp.lock = xSemaphoreCreateMutex();
        }
        if (s_queue && s_resp.lock &&
            xTaskCreate(upload_task, "dadchat_up", UPLOAD_TASK_STACK, NULL,
                        UPLOAD_TASK_PRIO, NULL) == pdPASS) {
            s_task_started = true;
        } else {
            ESP_LOGW(TAG, "no upload task: dropping a %.1fs note", (double)frames / DADCHAT_UPLOAD_RATE);
            free(pcm);
            return;
        }
    }
    upload_item_t item = {.pcm = pcm, .frames = frames, .room = room};
    if (xQueueSend(s_queue, &item, 0) != pdPASS) {
        /* Full: the newest note matters most, so the oldest queued
         * one goes. */
        upload_item_t old;
        if (xQueueReceive(s_queue, &old, 0) == pdPASS) {
            ESP_LOGW(TAG, "upload queue full: dropped a %.1fs note", (double)old.frames / DADCHAT_UPLOAD_RATE);
            free(old.pcm);
        }
        if (xQueueSend(s_queue, &item, 0) != pdPASS) {
            free(pcm);
            return;
        }
    }
}
