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

/* Dad Chat replay (Family Radio Phase 2, design §08): received family
 * voice notes are stored on-device so the kid can replay them with
 * one big button — no re-send, no heard-status change, no connection
 * needed.
 *
 * Pure C (no IDF), so the host tests can compile it standalone. The
 * LittleFS I/O and the playback task live in dadchat_replay.c; this
 * file only knows the index: the last 20 messages, oldest first,
 * bounded by total bytes, with multi-part messages (the relay splits
 * a long note into <=40 s chunks, <message_id>-part<N>.mp3) kept as
 * one entry.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The relay's family-voice pushes land here (audio.play_file paths);
 * the chime lives one level up, so it is never stored. A leading
 * slash on the path is tolerated. */
#define DADCHAT_REPLAY_FAMILY_PREFIX "workspace/gadget-audio/dad-chat/out/"

/* The store's bounds: 20 entries (the design's "最近 20 則") and
 * 2 MB of the 4 MB `files` partition, leaving the other half for the
 * avatar and apps' files. A 40 s note at 64 kbps is ~320 KB, so six
 * full-length notes fit; short notes fit all twenty. */
#define DADCHAT_REPLAY_MAX_ENTRIES 20
#define DADCHAT_REPLAY_MAX_BYTES (2u * 1024u * 1024u)
#define DADCHAT_REPLAY_MAX_PARTS 8
#define DADCHAT_REPLAY_MAX_BASE_LEN 64
#define DADCHAT_REPLAY_MAX_SENDER_LEN 16

/* The sender label for a stored note. Only dad's voice is ever pushed
 * to a gadget (the relay never pushes a kid's voice to a gadget), so
 * every stored note is from 爸爸. */
#define DADCHAT_REPLAY_SENDER_DAD "爸爸"

typedef struct {
    char base[DADCHAT_REPLAY_MAX_BASE_LEN]; /* message id, without -part<N> */
    uint8_t parts;      /* 1..DADCHAT_REPLAY_MAX_PARTS */
    uint32_t bytes;     /* total MP3 bytes across the parts */
    int64_t received_at; /* wall-clock seconds, 0 when the clock isn't synced */
    char sender[DADCHAT_REPLAY_MAX_SENDER_LEN];
} dadchat_replay_entry_t;

typedef struct {
    dadchat_replay_entry_t entries[DADCHAT_REPLAY_MAX_ENTRIES];
    uint8_t count;          /* oldest first */
    uint32_t total_bytes;
} dadchat_replay_index_t;

/* Whether this audio.play_file path is a family voice note worth
 * storing (the relay's out/ directory). */
bool dadchat_replay_is_family_voice(const char *vm_path);

/* Splits a pushed filename into its message base and part number:
 * "<id>.mp3" -> base "<id>", part 1; "<id>-part2.mp3" -> base "<id>",
 * part 2. False when the name isn't a stored note's MP3. */
bool dadchat_replay_split_basename(const char *basename, char *base_out, size_t cap, int *part_out);

/* The stored filename for one part of an entry: a single-part message
 * keeps "<base>.mp3"; a multi-part one is "<base>-part<N>.mp3". */
bool dadchat_replay_part_name(char *out, size_t cap, const char *base, int part, int parts_total);

void dadchat_replay_index_init(dadchat_replay_index_t *idx);

/* Records one received part: a part of the newest entry appends to
 * it (a re-pushed part is a no-op); anything else starts a new entry,
 * evicting the oldest entries until the count and byte caps hold.
 * `received_at` is wall-clock seconds (0 when unknown). False on bad
 * arguments (empty base, part out of range, zero bytes). */
bool dadchat_replay_index_add(dadchat_replay_index_t *idx, const char *base, int part,
                              uint32_t bytes, int64_t received_at, const char *sender);

/* The newest entry, or NULL when nothing is stored. */
const dadchat_replay_entry_t *dadchat_replay_index_newest(const dadchat_replay_index_t *idx);

/* The index as lines of "base|parts|bytes|received_at|sender\n", for
 * the index file next to the audio. Returns the length, 0 if it
 * doesn't fit. */
size_t dadchat_replay_index_save(const dadchat_replay_index_t *idx, char *out, size_t cap);

/* Parses what save() wrote; malformed lines are skipped, and entries
 * past the caps are dropped oldest-first. False when nothing parsed. */
bool dadchat_replay_index_load(dadchat_replay_index_t *idx, const char *text);

#ifdef __cplusplus
}
#endif
