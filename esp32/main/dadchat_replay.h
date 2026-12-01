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
 * voice notes are stored on-device (last 20) and replayed from one
 * big standby button — no re-send, no heard-status change, no
 * connection needed.
 *
 * The store runs on audio.play_file's fetch callback (the Noise
 * session task): the MP3 bytes are already in hand there, so saving
 * them is a bounded LittleFS write (<=512 KB) before the decode.
 * Playback runs on this module's own task and reuses the voice
 * task's clip slot (muse_voice_request_mp3_play), so a replay plays
 * exactly like a pushed clip and never interrupts a PTT turn.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Stores one pushed MP3 for replay, when it is a family voice note
 * (the relay's out/ directory). Anything else — the chime, a
 * chapter, a test clip — is ignored. Best-effort: a failed store is
 * logged and the note simply isn't replayable. Called from
 * audio.play_file's fetched callback, with the complete MP3. */
void dadchat_replay_store(const char *vm_path, const uint8_t *mp3, size_t len);

/* The standby replay button's actions (declared in
 * components/muse/muse_voice.h for the home UI): tap replays the
 * selected entry (the newest, unless a long press stepped back);
 * long press steps the selection one entry older and shows who said
 * it and how long ago (no playback). */
void dadchat_replay_request_latest(void);
void dadchat_replay_request_older(void);

/* Stored notes, for the replay button's visibility. */
int dadchat_replay_count(void);

#ifdef __cplusplus
}
#endif
