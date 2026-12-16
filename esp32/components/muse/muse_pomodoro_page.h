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
 * Pomodoro homework timer (1.3.6): a swipe page like the chatroom
 * page, registered on EVERY profile by muse_ui_pages/build_pager in
 * muse_ui.c (the 1.3.5 lesson: a page built only inside `if (s_home)`
 * does not exist on the s3 Wi-Fi profile).
 *
 * v1, deliberately simple — the kids try it first, then we iterate:
 * pick 10/15/25 minutes, the tomato grows seed -> sprout -> leaves
 * -> green -> ripening -> red with no numeric countdown, tap pauses,
 * ending early still baskets a half-ripe tomato, finishing baskets
 * a red one and starts a 5-minute break. Today's basket persists in
 * NVS across reboots and empties on a new day. The pure rules live
 * in muse_pomodoro_core.c. LVGL-task-only, like the rest of the UI.
 */

#pragma once

#include <stdbool.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Builds the page's tile at column `col` of the pager. */
void muse_pomodoro_page_build(lv_obj_t *tileview, int col);

/* The page's tile (NULL until built): the dots and the pager logic
 * use it to tell the page apart from the others. */
lv_obj_t *muse_pomodoro_page_tile(void);

/* True while a session is running, paused, harvesting or on break:
 * the pager must not idle-close back to the face mid-tomato. */
bool muse_pomodoro_page_active(void);

/* Advances the session clock, restyles on change, logs transitions.
 * Called from the UI tick. */
void muse_pomodoro_page_tick(void);

#ifdef __cplusplus
}
#endif
