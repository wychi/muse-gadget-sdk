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

#include "muse_dadchat_room_core.h"

#include <string.h>

static const char *const kTokens[DADCHAT_ROOM_COUNT] = {
    "yoyo", "group", "dad", "youbang", "youshi",
};

/* The standby pills, in the gadget's wording (the phone says 只跟X). */
static const char *const kPillLabels[DADCHAT_ROOM_COUNT] = {
    "悠悠", "全家群聊", "只找爸爸", "只找佑邦", "只找悠式",
};

/* The design's person colours; the group takes a light grey on the
 * gadget's dark face (ink on the phone). */
static const uint32_t kColors[DADCHAT_ROOM_COUNT] = {
    0xd9480f, /* 悠悠橘紅 */
    0xd8d8d8, /* 全家群聊: ink, lightened for the dark face */
    0x2f5d8a, /* 爸爸藍 */
    0x0f7a5c, /* 佑邦綠 */
    0xc05f06, /* 悠式橘 */
};

const char *dadchat_room_token(dadchat_room_t room)
{
    if (room < 0 || room >= DADCHAT_ROOM_COUNT) return "";
    return kTokens[room];
}

dadchat_room_t dadchat_room_from_token(const char *token)
{
    if (!token) return DADCHAT_ROOM_NONE;
    for (int i = 0; i < DADCHAT_ROOM_COUNT; i++) {
        if (strcmp(token, kTokens[i]) == 0) return (dadchat_room_t)i;
    }
    return DADCHAT_ROOM_NONE;
}

const char *dadchat_room_pill_label(dadchat_room_t room)
{
    if (room < 0 || room >= DADCHAT_ROOM_COUNT) return "";
    return kPillLabels[room];
}

uint32_t dadchat_room_color(dadchat_room_t room)
{
    if (room < 0 || room >= DADCHAT_ROOM_COUNT) return 0;
    return kColors[room];
}

bool dadchat_room_selectable(dadchat_room_t room, dadchat_room_t self)
{
    if (room < 0 || room >= DADCHAT_ROOM_COUNT) return false;
    if (self == DADCHAT_ROOM_NONE) return false;
    if (room == self) return false; /* never single-chat yourself */
    return true;
}

dadchat_room_t dadchat_room_self_from_ble_tail(const char *ble_name)
{
    if (!ble_name) return DADCHAT_ROOM_NONE;
    size_t n = strlen(ble_name);
    if (n < 6) return DADCHAT_ROOM_NONE;
    const char *tail = ble_name + n - 6;
    if (!strcmp(tail, "424B98") || !strcmp(tail, "424b98")) return DADCHAT_ROOM_YOUBANG;
    if (!strcmp(tail, "424280")) return DADCHAT_ROOM_YOUSHI;
    return DADCHAT_ROOM_NONE;
}
