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

#include "dadchat_replay_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool dadchat_replay_is_family_voice(const char *vm_path)
{
    if (!vm_path) return false;
    while (*vm_path == '/') vm_path++;
    size_t n = strlen(DADCHAT_REPLAY_FAMILY_PREFIX);
    return strncmp(vm_path, DADCHAT_REPLAY_FAMILY_PREFIX, n) == 0 &&
           vm_path[n] != '\0';
}

bool dadchat_replay_split_basename(const char *basename, char *base_out, size_t cap, int *part_out)
{
    if (!basename || !base_out || cap == 0 || !part_out) return false;
    size_t n = strlen(basename);
    if (n < 5 || strcmp(basename + n - 4, ".mp3") != 0) return false;
    /* "<id>-part<N>.mp3": the "-part" marker is the only dash-suffix
     * the relay writes, so a plain "<id>.mp3" is part 1. */
    const char *mark = strstr(basename, "-part");
    int part = 1;
    size_t base_len = n - 4;
    if (mark) {
        const char *num = mark + 5;
        if (num >= basename + n - 4) return false;
        char *end = NULL;
        long v = strtol(num, &end, 10);
        if (end != basename + n - 4 || v < 1 || v > DADCHAT_REPLAY_MAX_PARTS) return false;
        part = (int)v;
        base_len = (size_t)(mark - basename);
    }
    if (base_len == 0 || base_len >= cap) return false;
    memcpy(base_out, basename, base_len);
    base_out[base_len] = '\0';
    *part_out = part;
    return true;
}

bool dadchat_replay_part_name(char *out, size_t cap, const char *base, int part, int parts_total)
{
    if (!out || !base || !base[0] || part < 1 || part > DADCHAT_REPLAY_MAX_PARTS ||
        parts_total < 1 || parts_total > DADCHAT_REPLAY_MAX_PARTS || part > parts_total) {
        return false;
    }
    int n = parts_total == 1
                ? snprintf(out, cap, "%s.mp3", base)
                : snprintf(out, cap, "%s-part%d.mp3", base, part);
    if (n < 0 || (size_t)n >= cap) return false;
    return true;
}

void dadchat_replay_index_init(dadchat_replay_index_t *idx)
{
    memset(idx, 0, sizeof(*idx));
}

static void drop_oldest(dadchat_replay_index_t *idx)
{
    if (!idx->count) return;
    idx->total_bytes -= idx->entries[0].bytes;
    memmove(&idx->entries[0], &idx->entries[1],
            (idx->count - 1) * sizeof(idx->entries[0]));
    idx->count--;
    memset(&idx->entries[idx->count], 0, sizeof(idx->entries[0]));
}

bool dadchat_replay_index_add(dadchat_replay_index_t *idx, const char *base, int part,
                              uint32_t bytes, int64_t received_at, const char *sender)
{
    if (!idx || !base || !base[0] || strlen(base) >= DADCHAT_REPLAY_MAX_BASE_LEN ||
        part < 1 || part > DADCHAT_REPLAY_MAX_PARTS || bytes == 0) {
        return false;
    }
    if (!sender || !sender[0]) sender = DADCHAT_REPLAY_SENDER_DAD;
    /* A part of the newest entry appends to it; a re-pushed part is a
     * no-op (the relay re-pushes a part only after an ambiguous send,
     * and the bytes are the same). */
    if (idx->count) {
        dadchat_replay_entry_t *last = &idx->entries[idx->count - 1];
        if (strcmp(last->base, base) == 0) {
            if (part <= last->parts) return true;
            if (part != last->parts + 1) return false;   /* a gap: not this entry */
            /* The byte cap may force out older entries first. */
            while (idx->count > 1 &&
                   idx->total_bytes + bytes > DADCHAT_REPLAY_MAX_BYTES) {
                drop_oldest(idx);
                last = &idx->entries[idx->count - 1];
            }
            if (idx->total_bytes + bytes > DADCHAT_REPLAY_MAX_BYTES) return false;
            last->parts = (uint8_t)part;
            last->bytes += bytes;
            last->received_at = received_at;
            idx->total_bytes += bytes;
            return true;
        }
    }
    /* A new entry: evict the oldest until it fits. A single part is at
     * most 512 KB (audio.play_file's cap), so it always fits alone. */
    while (idx->count >= DADCHAT_REPLAY_MAX_ENTRIES ||
           idx->total_bytes + bytes > DADCHAT_REPLAY_MAX_BYTES) {
        if (!idx->count) return false;
        drop_oldest(idx);
    }
    dadchat_replay_entry_t *e = &idx->entries[idx->count++];
    memset(e, 0, sizeof(*e));
    snprintf(e->base, sizeof(e->base), "%s", base);
    e->parts = (uint8_t)part;
    e->bytes = bytes;
    e->received_at = received_at;
    snprintf(e->sender, sizeof(e->sender), "%s", sender);
    idx->total_bytes += bytes;
    return true;
}

const dadchat_replay_entry_t *dadchat_replay_index_newest(const dadchat_replay_index_t *idx)
{
    if (!idx || !idx->count) return NULL;
    return &idx->entries[idx->count - 1];
}

size_t dadchat_replay_index_save(const dadchat_replay_index_t *idx, char *out, size_t cap)
{
    if (!idx || !out || cap == 0) return 0;
    size_t used = 0;
    for (int i = 0; i < idx->count; i++) {
        const dadchat_replay_entry_t *e = &idx->entries[i];
        int n = snprintf(out + used, cap - used, "%s|%d|%u|%lld|%s\n",
                         e->base, e->parts, (unsigned)e->bytes,
                         (long long)e->received_at, e->sender);
        if (n < 0 || (size_t)n >= cap - used) return 0;
        used += (size_t)n;
    }
    return used;
}

bool dadchat_replay_index_load(dadchat_replay_index_t *idx, const char *text)
{
    if (!idx || !text) return false;
    dadchat_replay_index_init(idx);
    bool any = false;
    const char *p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line[256];
        if (len < sizeof(line)) {
            memcpy(line, p, len);
            line[len] = '\0';
            /* base|parts|bytes|received_at|sender */
            char *save = NULL;
            char *base = strtok_r(line, "|", &save);
            char *parts = strtok_r(NULL, "|", &save);
            char *bytes = strtok_r(NULL, "|", &save);
            char *at = strtok_r(NULL, "|", &save);
            char *sender = strtok_r(NULL, "|", &save);
            if (base && parts && bytes && at && sender) {
                long pr = strtol(parts, NULL, 10);
                long by = strtol(bytes, NULL, 10);
                long long ra = strtoll(at, NULL, 10);
                if (pr >= 1 && pr <= DADCHAT_REPLAY_MAX_PARTS && by > 0) {
                    /* Re-add part by part so the caps hold; a bogus
                     * count (parts > 1 for a fresh base) is repaired
                     * by treating it as its part count. */
                    dadchat_replay_entry_t *e = NULL;
                    if (idx->count < DADCHAT_REPLAY_MAX_ENTRIES) {
                        e = &idx->entries[idx->count++];
                        memset(e, 0, sizeof(*e));
                        snprintf(e->base, sizeof(e->base), "%s", base);
                        e->parts = (uint8_t)pr;
                        e->bytes = (uint32_t)by;
                        e->received_at = ra;
                        snprintf(e->sender, sizeof(e->sender), "%s", sender);
                        idx->total_bytes += e->bytes;
                        any = true;
                    }
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    /* A loaded index past the byte cap drops the oldest first. */
    while (idx->count && idx->total_bytes > DADCHAT_REPLAY_MAX_BYTES) {
        drop_oldest(idx);
    }
    return any;
}
