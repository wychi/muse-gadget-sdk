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

/* Dad Chat voice-note upload: the wire format for POST /fs/upload.
 *
 * Pure C (no IDF), so the host tests can compile it standalone
 * (tests/test_dadchat_upload.py). The FreeRTOS task and the Noise
 * request live in dadchat_upload.c; this file only builds the body:
 * a multipart/form-data envelope around a 16 kHz mono 16-bit WAV.
 *
 * The file lands at workspace/gadget-audio/dad-chat-uploads/<node>/
 * on the VM, where the backend (dad-chat-relay) picks it up and
 * forwards the kid's raw voice to the right Dad Chat side chat.
 * The node id in the path is the device identity, so the backend
 * routes by folder, never by guessing. The room tag in the filename
 * (note-<seq>-<rand>-<room>.wav) tells the relay which room the note
 * is for, so it can label it instead of defaulting everything to
 * the group; a file without a tag (1.3.1) still reads as group.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "muse_dadchat_room_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DADCHAT_UPLOAD_BOUNDARY "muse-dadchat-note"
#define DADCHAT_UPLOAD_DIR "workspace/gadget-audio/dad-chat-uploads"
/* noise_ctrl_req_send() takes at most 8 KB a call (AGENTS.md). */
#define DADCHAT_UPLOAD_MAX_PIECE 8192
/* 16 kHz mono 16-bit PCM, the PTT record format (muse_audio.h). */
#define DADCHAT_UPLOAD_RATE 16000

/* The 44-byte RIFF header for `frames` of PCM, with the real sizes
 * (the file is fully known, unlike the streaming turn header). */
void dadchat_upload_wav_header(uint8_t out[44], uint32_t frames);

/* The VM path for one note: <dir>/<node>/note-<seq>-<rand>-<room>.wav.
 * `seq` is a per-boot counter, `rnd` a random 32-bit value; together
 * they make the name unique across reboots. The room tag is the
 * relay's routing label (group/dad/youbang/youshi; a 悠悠 note is
 * never uploaded, so "yoyo" never appears here). Returns the length,
 * 0 if it doesn't fit. */
size_t dadchat_upload_path(char *out, size_t cap, const char *node, uint32_t seq, uint32_t rnd,
                           dadchat_room_t room);

/* The multipart preamble for `path` (the file part is named by its
 * basename). Returns the length, 0 if it doesn't fit. */
size_t dadchat_upload_preamble(char *out, size_t cap, const char *path);

/* Closes the file part and the body; sent last, with end_body true. */
#define DADCHAT_UPLOAD_EPILOGUE "\r\n--" DADCHAT_UPLOAD_BOUNDARY "--\r\n"

/* Streams one note's multipart body through `send` (each call at most
 * DADCHAT_UPLOAD_MAX_PIECE bytes, the last with end_body true).
 * `send` returns false to abort. False if the preamble doesn't fit
 * or a send fails. */
typedef bool (*dadchat_upload_send_fn)(void *ctx, const void *data, size_t len, bool end_body);
bool dadchat_upload_emit(dadchat_upload_send_fn send, void *ctx,
                         const int16_t *pcm, size_t frames,
                         const char *path);

#ifdef __cplusplus
}
#endif
