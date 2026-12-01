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

/* Dad Chat / Family Radio: which room a voice note goes to.
 *
 * The kid picks a room on the standby face BEFORE speaking (design
 * artifact `quan-jia-dui-jiang-ji-jiao-hu-she-ji`, R2: pick the
 * recipient first; the gadget pills say 只找X, the phone says 只跟X).
 * The choice is recorded with the note's upload so the backend relay
 * can label it (today every upload lands as "-> 全家群聊").
 *
 * Pure C (no IDF), so the host tests can compile it standalone.
 * The current selection itself lives in muse_dadchat_room.c; this file
 * only knows the rooms and their rules.
 *
 * 悠悠 = Yo-yo, the assistant — NOT a kid. Never route on "悠悠" as a
 * child (Family Radio skill). A 悠悠 note is a private live turn to
 * Yo-yo in the main chat; it is never uploaded and never touches a
 * family device.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DADCHAT_ROOM_YOYO = 0, /* 悠悠: private chat with Yo-yo */
    DADCHAT_ROOM_GROUP,    /* 全家群聊: broadcast (the default) */
    DADCHAT_ROOM_DAD,      /* 只跟爸爸 / 只找爸爸 */
    DADCHAT_ROOM_YOUBANG,  /* 只跟佑邦 / 只找佑邦 */
    DADCHAT_ROOM_YOUSHI,   /* 只跟悠式 / 只找悠式 */
    DADCHAT_ROOM_COUNT,
    DADCHAT_ROOM_NONE = -1, /* not one of the kids' gadgets */
} dadchat_room_t;

/* The default room: waking always lands back on the group (R2). */
#define DADCHAT_ROOM_DEFAULT DADCHAT_ROOM_GROUP

/* The upload filename's room tag, e.g. note-3-1234-group.wav.
 * "yoyo" never appears in a filename: a 悠悠 note is never uploaded.
 * "" for an invalid room. */
const char *dadchat_room_token(dadchat_room_t room);

/* Parses a filename's room tag; DADCHAT_ROOM_NONE when unknown, so a
 * 1.3.1 file (no tag) and a corrupted tag both default to the group. */
dadchat_room_t dadchat_room_from_token(const char *token);

/* The standby pill's text, in the gadget's wording (只找X). */
const char *dadchat_room_pill_label(dadchat_room_t room);

/* The room's colour from the design (悠悠橘紅 #d9480f, 爸爸藍
 * #2f5d8a, 佑邦綠 #0f7a5c, 悠式橘 #c05f06). The group has no person
 * colour on the phone (ink); on the gadget's dark face ink is
 * unreadable, so it maps to a light grey. 0 for an invalid room. */
uint32_t dadchat_room_color(dadchat_room_t room);

/* Whether the room can be picked by this gadget: a kid never
 * single-chats themself (their own DM pill is disabled on the face),
 * and an invalid room is never selectable. The group is always
 * selectable; DADCHAT_ROOM_NONE as `self` means "not a kid's gadget",
 * so nothing is selectable. */
bool dadchat_room_selectable(dadchat_room_t room, dadchat_room_t self);

/* Which kid this gadget is, from its BLE name's six-hex tail — the
 * same rule muse_home.c uses for the standby name (424B98 -> Youbang,
 * 424280 -> Youshi). DADCHAT_ROOM_NONE when the tail matches neither.
 * Kept as a fallback only: the BLE name is a display string owned by
 * the BLE stack, and on 1.3.2 it never mapped on either shipped
 * gadget (the name the tick sees falls back to "Muse"), which hid
 * the pills, the replay button, the shrunk disc and the standby
 * name together. Prefer dadchat_room_self(). */
dadchat_room_t dadchat_room_self_from_ble_tail(const char *ble_name);

/* Which kid this gadget is, from its node id — the identity the
 * backend already knows (homelink-424b98 -> Youbang, homelink-424280
 * -> Youshi; a "gadget-" prefix maps the same way). The node id is
 * stored at setup and does not depend on the BLE stack, so it is the
 * primary source. DADCHAT_ROOM_NONE when the tail matches neither. */
dadchat_room_t dadchat_room_self_from_node_id(const char *node_id);

/* Tells the core this gadget's node id, once identity is known
 * (muse_glue_storage_ready, and again if a setup commit changes it).
 * The id is copied; NULL clears it. */
void dadchat_room_set_self_node_id(const char *node_id);

/* The node id main pushed in ("" until then): the identity the
 * backend knows. The chatroom page's diagnostic line shows it, so a
 * gadget that never resolves a kid still says what it is. */
const char *dadchat_room_self_node_id(void);

/* Whether a room gets a button on the chatroom page. Fail open: a
 * gadget whose kid is unknown (NONE) shows every room, so picking
 * still works and the diagnostic line — not a missing page — says
 * what went wrong. A known kid never sees their own room. */
bool dadchat_room_page_visible(dadchat_room_t room, dadchat_room_t self);

/* Which kid this gadget is: the stored node id first, the BLE
 * name's tail as a fallback. DADCHAT_ROOM_NONE only when neither
 * names one of the kids. Every Dad Chat call site (the chatroom
 * page, the standby name, the voice flow) must use this one helper,
 * so they can never disagree about who this gadget belongs to. */
dadchat_room_t dadchat_room_self(const char *ble_name);

/* The kid's name for the standby date line ("Youbang" / "Youshi"),
 * "" for any other room. */
const char *dadchat_room_person_name(dadchat_room_t room);

#ifdef __cplusplus
}
#endif
