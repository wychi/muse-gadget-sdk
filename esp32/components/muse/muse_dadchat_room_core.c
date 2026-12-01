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

#include <stdio.h>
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

/* This gadget's node id, once main reports it ("" until then). The
 * node id is the identity the backend knows (homelink-424b98,
 * homelink-424280); it survives reboots and re-pairing, unlike the
 * BLE display name. */
static char s_self_node_id[32];

/* The kid for a six-hex tail, compared case-insensitively: node ids
 * are lowercase hex (homelink-424b98) and BLE names uppercase
 * (MuseGadget-424B98). */
static dadchat_room_t room_from_tail(const char *tail)
{
    char lower[7];
    size_t i;
    if (!tail) return DADCHAT_ROOM_NONE;
    for (i = 0; i < 6 && tail[i]; i++) {
        char c = tail[i];
        lower[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    }
    lower[i] = '\0';
    if (i != 6) return DADCHAT_ROOM_NONE;
    if (strcmp(lower, "424b98") == 0) return DADCHAT_ROOM_YOUBANG;
    if (strcmp(lower, "424280") == 0) return DADCHAT_ROOM_YOUSHI;
    return DADCHAT_ROOM_NONE;
}

/* The kid for the last six characters of an identifier (a BLE name
 * or a node id). DADCHAT_ROOM_NONE when it is too short or unmapped. */
static dadchat_room_t room_from_last6(const char *s)
{
    size_t n;
    if (!s) return DADCHAT_ROOM_NONE;
    n = strlen(s);
    if (n < 6) return DADCHAT_ROOM_NONE;
    return room_from_tail(s + n - 6);
}

dadchat_room_t dadchat_room_self_from_ble_tail(const char *ble_name)
{
    return room_from_last6(ble_name);
}

dadchat_room_t dadchat_room_self_from_node_id(const char *node_id)
{
    return room_from_last6(node_id);
}

void dadchat_room_set_self_node_id(const char *node_id)
{
    /* Copied once identity is known (and again if a setup commit
     * changes it); the readers run after that point, on the UI and
     * voice tasks. NULL clears it back to "unknown". */
    if (!node_id) node_id = "";
    snprintf(s_self_node_id, sizeof(s_self_node_id), "%s", node_id);
}

const char *dadchat_room_self_node_id(void)
{
    return s_self_node_id;
}

bool dadchat_room_page_visible(dadchat_room_t room, dadchat_room_t self)
{
    if (room < 0 || room >= DADCHAT_ROOM_COUNT) return false;
    if (self == DADCHAT_ROOM_NONE) return true;   /* unknown kid: fail open, show all */
    return room != self;
}

dadchat_room_t dadchat_room_self(const char *ble_name)
{
    /* The node id first: it is stored at setup, it is the identity
     * the backend already knows, and it does not depend on the BLE
     * stack. The BLE tail is only a fallback for a board whose node
     * id is not known yet (or maps to nobody). */
    dadchat_room_t self = room_from_last6(s_self_node_id[0] ? s_self_node_id : NULL);
    if (self != DADCHAT_ROOM_NONE) return self;
    return room_from_last6(ble_name);
}

const char *dadchat_room_person_name(dadchat_room_t room)
{
    if (room == DADCHAT_ROOM_YOUBANG) return "Youbang";
    if (room == DADCHAT_ROOM_YOUSHI) return "Youshi";
    return "";
}
