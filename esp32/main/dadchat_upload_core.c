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

#include "dadchat_upload_core.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static void put_u32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void put_u16le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

void dadchat_upload_wav_header(uint8_t out[44], uint32_t frames)
{
    uint32_t data = frames * 2;   /* mono 16-bit */
    memcpy(out, "RIFF", 4);
    put_u32le(out + 4, 36 + data);
    memcpy(out + 8, "WAVE", 4);
    memcpy(out + 12, "fmt ", 4);
    put_u32le(out + 16, 16);
    put_u16le(out + 20, 1);   /* PCM */
    put_u16le(out + 22, 1);   /* mono */
    put_u32le(out + 24, DADCHAT_UPLOAD_RATE);
    put_u32le(out + 28, DADCHAT_UPLOAD_RATE * 2);   /* byte rate */
    put_u16le(out + 32, 2);   /* block align */
    put_u16le(out + 34, 16);  /* bits per sample */
    memcpy(out + 36, "data", 4);
    put_u32le(out + 40, data);
}

size_t dadchat_upload_path(char *out, size_t cap, const char *node, uint32_t seq, uint32_t rnd,
                           dadchat_room_t room)
{
    /* uint32_t is unsigned long on this target, so %u/%x would trip
     * -Werror=format: use the PRI macros. A 悠悠 note is never
     * uploaded, so its tag ("yoyo") must never reach a filename
     either; an invalid room falls back to the group tag, so the
     * relay still gets a readable label. */
    const char *tag = dadchat_room_token(room);
    if (room == DADCHAT_ROOM_YOYO || !tag[0]) tag = dadchat_room_token(DADCHAT_ROOM_GROUP);
    int n = snprintf(out, cap, "%s/%s/note-%" PRIu32 "-%08" PRIx32 "-%s.wav",
                     DADCHAT_UPLOAD_DIR, node, seq, rnd, tag);
    if (n < 0 || (size_t)n >= cap) return 0;
    return (size_t)n;
}

size_t dadchat_upload_preamble(char *out, size_t cap, const char *path)
{
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    /* The fields POST /fs/upload takes (AGENTS.md): path, overwrite,
     * create_parent, then the file part. No Content-Type on the file
     * part, matching the daemon-requests harness's example. */
    int n = snprintf(out, cap,
                     "--" DADCHAT_UPLOAD_BOUNDARY "\r\n"
                     "content-disposition: form-data; name=\"path\"\r\n"
                     "\r\n"
                     "%s\r\n"
                     "--" DADCHAT_UPLOAD_BOUNDARY "\r\n"
                     "content-disposition: form-data; name=\"overwrite\"\r\n"
                     "\r\n"
                     "true\r\n"
                     "--" DADCHAT_UPLOAD_BOUNDARY "\r\n"
                     "content-disposition: form-data; name=\"create_parent\"\r\n"
                     "\r\n"
                     "true\r\n"
                     "--" DADCHAT_UPLOAD_BOUNDARY "\r\n"
                     "content-disposition: form-data; name=\"file\"; filename=\"%s\"\r\n"
                     "\r\n",
                     path, base);
    if (n < 0 || (size_t)n >= cap) return 0;
    return (size_t)n;
}

bool dadchat_upload_emit(dadchat_upload_send_fn send, void *ctx,
                         const int16_t *pcm, size_t frames,
                         const char *path)
{
    char pre[512];
    size_t pre_len = dadchat_upload_preamble(pre, sizeof(pre), path);
    if (!pre_len) return false;
    if (!send(ctx, pre, pre_len, false)) return false;
    /* The WAV header goes as its own small piece, then the PCM in
     * 8 KB pieces: no 8 KB staging buffer on the task's stack. */
    uint8_t head[44];
    dadchat_upload_wav_header(head, (uint32_t)frames);
    if (!send(ctx, head, sizeof(head), false)) return false;
    const uint8_t *bytes = (const uint8_t *)pcm;
    size_t total = frames * sizeof(int16_t);
    size_t off = 0;
    while (off < total) {
        size_t n = total - off;
        if (n > DADCHAT_UPLOAD_MAX_PIECE) n = DADCHAT_UPLOAD_MAX_PIECE;
        if (!send(ctx, bytes + off, n, false)) return false;
        off += n;
    }
    return send(ctx, DADCHAT_UPLOAD_EPILOGUE, sizeof(DADCHAT_UPLOAD_EPILOGUE) - 1, true);
}
