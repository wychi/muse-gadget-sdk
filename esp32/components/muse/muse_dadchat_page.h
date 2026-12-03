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
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * Dad Chat / Family Radio: the chatroom picker on its own swipe page.
 *
 * 1.3.4 — moved off the Main screen, where the room pills never showed
 * on either shipped gadget (1.3.2's BLE-tail gate, then 1.3.3's node-id
 * fix, both verified correct on the inputs yet still no pills). The
 * page is a plain tile in the swipe pager (Latest reply / Status /
 * Main / Chat rooms / Settings), built always and never hidden as a
 * whole: when kid detection fails it shows all five rooms (fail open)
 * and the diagnostic line below says what the gadget thinks it is,
 * so the next failure is visible instead of silent. Room selection,
 * the 30-min window, replay storage and the Yo-yo live-only rule are
 * unchanged (muse_dadchat_room.c, muse_voice.c).
 *
 * 1.3.5 — the pager registers this page on every profile
 * (muse_ui_pages/build_pager in muse_ui.c). 1.3.4 had it behind
 * `if (s_home)`, which is false on the s3 Wi-Fi profile (the v1.0
 * home only exists with BLE gadget audio), so the page never
 * existed there and the pager counted only three pages.
 *
 * LVGL-task-only, like the rest of the UI.
 */

#pragma once

#include <stdbool.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Builds the page's tile at column `col` of the pager. */
void muse_dadchat_page_build(lv_obj_t *tileview, int col);

/* The page's tile (NULL until built): the dots and the pager logic
 * use it to tell the page apart from the face and Settings. */
lv_obj_t *muse_dadchat_page_tile(void);

/* Restyles the room buttons, the replay button and the diagnostic
 * line from the current room state; logs the gate values whenever
 * they change. Called from the UI tick. */
void muse_dadchat_page_tick(void);

#ifdef __cplusplus
}
#endif
