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

/* Host harness for main/dadchat_upload_core.c: the multipart body a
 * voice note uploads as, checked byte for byte. Prints "ok". */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dadchat_upload_core.h"

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

/* ---- the WAV header ---- */
static void check_wav(void)
{
    uint8_t h[44];
    dadchat_upload_wav_header(h, 0);
    assert(!memcmp(h, "RIFF", 4) && rd32(h + 4) == 36 && !memcmp(h + 8, "WAVE", 4));
    assert(!memcmp(h + 12, "fmt ", 4) && rd32(h + 16) == 16 && rd16(h + 20) == 1);
    assert(rd16(h + 22) == 1 && rd32(h + 24) == 16000 && rd32(h + 28) == 32000);
    assert(rd16(h + 32) == 2 && rd16(h + 34) == 16);
    assert(!memcmp(h + 36, "data", 4) && rd32(h + 40) == 0);

    dadchat_upload_wav_header(h, 16000);   /* 1 s */
    assert(rd32(h + 4) == 36 + 32000 && rd32(h + 40) == 32000);
    dadchat_upload_wav_header(h, 960000);   /* 60 s, the PTT cap */
    assert(rd32(h + 4) == 36 + 1920000 && rd32(h + 40) == 1920000);
}

/* ---- the path ---- */
static void check_path(void)
{
    char path[160];
    size_t n = dadchat_upload_path(path, sizeof(path), "homelink-424280", 7, 0x1234abcd, DADCHAT_ROOM_GROUP);
    assert(n == strlen("workspace/gadget-audio/dad-chat-uploads/homelink-424280/note-7-1234abcd-group.wav"));
    assert(!strcmp(path, "workspace/gadget-audio/dad-chat-uploads/homelink-424280/note-7-1234abcd-group.wav"));
    /* The room tag is the relay's routing label. */
    n = dadchat_upload_path(path, sizeof(path), "homelink-424b98", 3, 0x00ff00ff, DADCHAT_ROOM_DAD);
    assert(!strcmp(path, "workspace/gadget-audio/dad-chat-uploads/homelink-424b98/note-3-00ff00ff-dad.wav"));
    n = dadchat_upload_path(path, sizeof(path), "homelink-424280", 2, 0xabcdef01, DADCHAT_ROOM_YOUSHI);
    assert(!strcmp(path, "workspace/gadget-audio/dad-chat-uploads/homelink-424280/note-2-abcdef01-youshi.wav"));
    /* A 悠悠 note is never uploaded, so its tag falls back to the group. */
    n = dadchat_upload_path(path, sizeof(path), "homelink-424280", 1, 1, DADCHAT_ROOM_YOYO);
    assert(!strcmp(path, "workspace/gadget-audio/dad-chat-uploads/homelink-424280/note-1-00000001-group.wav"));
    /* Too small a buffer is refused, not truncated. */
    char tiny[10];
    assert(dadchat_upload_path(tiny, sizeof(tiny), "homelink-424280", 7, 0x1234abcd, DADCHAT_ROOM_GROUP) == 0);
}

/* ---- the preamble ---- */
static void check_preamble(void)
{
    const char *path = "workspace/gadget-audio/dad-chat-uploads/homelink-424b98/note-3-00ff00ff-dad.wav";
    char pre[512];
    size_t n = dadchat_upload_preamble(pre, sizeof(pre), path);
    assert(n > 0 && n < sizeof(pre) && pre[n] == '\0');
    assert(strstr(pre, "--muse-dadchat-note\r\n") == pre);
    assert(strstr(pre, "content-disposition: form-data; name=\"path\"\r\n\r\n"));
    assert(strstr(pre, path));
    assert(strstr(pre, "content-disposition: form-data; name=\"overwrite\"\r\n\r\ntrue\r\n"));
    assert(strstr(pre, "content-disposition: form-data; name=\"create_parent\"\r\n\r\ntrue\r\n"));
    assert(strstr(pre, "content-disposition: form-data; name=\"file\"; filename=\"note-3-00ff00ff-dad.wav\"\r\n\r\n"));
    /* The preamble ends with the blank line before the file bytes. */
    assert(n >= 4 && !memcmp(pre + n - 4, "\r\n\r\n", 4));
}

/* ---- the emitted body, recorded piece by piece ---- */
static uint8_t g_body[2200000];
static size_t g_body_len, g_max_piece, g_pieces, g_end_calls;
static bool g_fail_at;   /* fail this send (1-based), 0 for never */
static bool record_send(void *ctx, const void *data, size_t len, bool end_body)
{
    (void)ctx;
    g_pieces++;
    if (g_fail_at && g_pieces == g_fail_at) return false;
    if (len > DADCHAT_UPLOAD_MAX_PIECE) return false;
    if (g_body_len + len > sizeof(g_body)) return false;
    memcpy(g_body + g_body_len, data, len);
    g_body_len += len;
    if (len > g_max_piece) g_max_piece = len;
    if (end_body) g_end_calls++;
    return true;
}

static void reset_rec(void)
{
    g_body_len = g_max_piece = g_pieces = g_end_calls = 0;
    g_fail_at = 0;
}

static void check_emit_small(void)
{
    /* 100 frames of patterned PCM: the body must be preamble + WAV
     * header + PCM + epilogue, byte for byte. */
    int16_t pcm[100];
    for (int i = 0; i < 100; i++) pcm[i] = (int16_t)(i * 257 - 12000);
    const char *path = "workspace/gadget-audio/dad-chat-uploads/homelink-424280/note-1-00000001-group.wav";
    reset_rec();
    assert(dadchat_upload_emit(record_send, NULL, pcm, 100, path));
    assert(g_end_calls == 1 && g_max_piece <= DADCHAT_UPLOAD_MAX_PIECE);

    char pre[512];
    size_t pre_len = dadchat_upload_preamble(pre, sizeof(pre), path);
    uint8_t head[44];
    dadchat_upload_wav_header(head, 100);
    const char *epi = DADCHAT_UPLOAD_EPILOGUE;
    size_t epi_len = sizeof(DADCHAT_UPLOAD_EPILOGUE) - 1;
    assert(g_body_len == pre_len + sizeof(head) + sizeof(pcm) + epi_len);
    assert(!memcmp(g_body, pre, pre_len));
    assert(!memcmp(g_body + pre_len, head, sizeof(head)));
    assert(!memcmp(g_body + pre_len + sizeof(head), pcm, sizeof(pcm)));
    assert(!memcmp(g_body + pre_len + sizeof(head) + sizeof(pcm), epi, epi_len));
    /* A failing send aborts the emit. */
    reset_rec();
    g_fail_at = 2;
    assert(!dadchat_upload_emit(record_send, NULL, pcm, 100, path));
}

static void check_emit_60s(void)
{
    /* A full 60 s note: the PCM goes up in 8 KB pieces, the WAV
     * header carries the real size, and the audio is verbatim. */
    static int16_t pcm[960000];
    for (int i = 0; i < 960000; i++) pcm[i] = (int16_t)(i & 0x7fff);
    const char *path = "workspace/gadget-audio/dad-chat-uploads/homelink-424b98/note-2-abcdef01-youshi.wav";
    reset_rec();
    assert(dadchat_upload_emit(record_send, NULL, pcm, 960000, path));
    assert(g_end_calls == 1 && g_max_piece == DADCHAT_UPLOAD_MAX_PIECE);
    /* preamble + header + ceil(1920000 / 8192) PCM pieces + epilogue. */
    assert(g_pieces == 1 + 1 + 235 + 1);
    char pre[512];
    size_t pre_len = dadchat_upload_preamble(pre, sizeof(pre), path);
    assert(!memcmp(g_body, pre, pre_len));
    assert(rd32(g_body + pre_len + 40) == 1920000);   /* the data size */
    const uint8_t *audio = g_body + pre_len + 44;
    assert(!memcmp(audio, pcm, 1920000));
    size_t epi_len = sizeof(DADCHAT_UPLOAD_EPILOGUE) - 1;
    assert(!memcmp(g_body + g_body_len - epi_len, DADCHAT_UPLOAD_EPILOGUE, epi_len));
}

int main(void)
{
    check_wav();
    check_path();
    check_preamble();
    check_emit_small();
    check_emit_60s();
    printf("ok\n");
    return 0;
}
