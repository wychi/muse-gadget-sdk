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

/* Dad Chat / Family Radio: the room picked on the standby face.
 *
 * RAM only, on purpose: every wake resets to the group (R2), and a
 * reboot does the same. The voice task snapshots this value when a
 * note starts, so a pick made mid-note can never retarget it.
 */

#pragma once

#include "muse_dadchat_room_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The room picked on the standby face, or the default (group). */
dadchat_room_t dadchat_room_get(void);

/* Picks a room; `self` is this gadget's kid (DADCHAT_ROOM_NONE when
 * it isn't a kid's gadget). An unselectable room (your own DM, an
 * invalid room, or any pick on a non-kid gadget) falls back to the
 * group and returns false. */
bool dadchat_room_select(dadchat_room_t room, dadchat_room_t self);

/* Back to the group: called on every wake (muse_input.c), so a
 * gadget that slept mid-pick never wakes into a stale room. */
void dadchat_room_reset(void);

#ifdef __cplusplus
}
#endif
