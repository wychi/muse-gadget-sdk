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
 * Dad Chat / Family Radio: the chatroom picker on its own swipe page
 * (1.3.4 — moved off the Main screen, where the pills never showed).
 * Five big room buttons, the replay button below, and a diagnostic
 * line at the bottom that names the resolved identity, so a future
 * hide is visible instead of silent. LVGL-task-only.
 */

#include "muse_dadchat_page.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <math.h>

#include "esp_log.h"
#include "sdkconfig.h"

#include "muse_ble.h"
#include "muse_board.h"
#include "muse_dadchat_room.h"
#include "muse_dadchat_room_core.h"
#include "muse_lang.h"
#include "muse_link.h"
#include "muse_passcode_ui.h"
#include "muse_theme_lvgl.h"
#include "muse_type.h"
#include "muse_voice.h"

#define COLOR_ROOM_IDLE 0x2a2440   /* an unpicked room's fill (was the home pills') */
#define COLOR_ROOM_TEXT_DARK 0x1a1530   /* text on the group's light fill */
#define COLOR_REPLAY 0xe8590c   /* the replay button (design §08's orange) */
#define COLOR_TEXT 0xffffff
#define COLOR_DIM 0x8b84a8

static lv_obj_t *s_tile;
static lv_obj_t *s_room[DADCHAT_ROOM_COUNT];
static lv_obj_t *s_room_label[DADCHAT_ROOM_COUNT];
#if CONFIG_MUSE_DADCHAT_REPLAY
static lv_obj_t *s_replay;
static lv_obj_t *s_replay_label;
static bool s_replay_shown;
#endif
static lv_obj_t *s_diag;
static dadchat_room_t s_self = DADCHAT_ROOM_NONE;   /* this gadget's kid, from the last tick */
static dadchat_room_t s_shown_self = DADCHAT_ROOM_COUNT;   /* what the buttons last restyled for */
static dadchat_room_t s_shown_selected = DADCHAT_ROOM_COUNT;

/* What the diagnostic log last reported (change-only logging). */
static dadchat_room_t s_log_self = DADCHAT_ROOM_COUNT;
static bool s_log_token;
static bool s_log_locked;
static dadchat_room_t s_log_selected = DADCHAT_ROOM_COUNT;
static int s_log_replay = -1;
static char s_log_node[32];
static char s_log_ble[32];

/* The last six characters of an identifier (a node id or a BLE name),
 * or "" when it is too short to name a kid. */
static void last6(const char *s, char *out)
{
    size_t n = s ? strlen(s) : 0;
    if (n < 6) {
        out[0] = '\0';
        return;
    }
    memcpy(out, s + n - 6, 6);
    out[6] = '\0';
}

/* A room button's look. The picked room is filled with its colour
 * (the group's light fill takes dark text); an unpicked one is dark
 * with its colour as text and border. (Same as the 1.3.2 home pills.) */
static void style_room(dadchat_room_t room, bool selected)
{
    lv_obj_t *btn = s_room[room];
    lv_obj_t *label = s_room_label[room];
    if (!btn || !label) return;
    uint32_t color = dadchat_room_color(room);
    if (selected) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(color), 0);
        lv_obj_set_style_border_width(btn, 0, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(room == DADCHAT_ROOM_GROUP ? COLOR_ROOM_TEXT_DARK : COLOR_TEXT), 0);
    } else {
        lv_obj_set_style_bg_color(btn, lv_color_hex(COLOR_ROOM_IDLE), 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(color), 0);
        lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    }
}

static void on_room(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_SHORT_CLICKED) return;
    dadchat_room_t room = (dadchat_room_t)(intptr_t)lv_event_get_user_data(e);
    /* The tick restyles from dadchat_room_get(); a pick on a gadget
     * whose kid is unknown falls back to the group in select(). */
    bool ok = dadchat_room_select(room, s_self);
    ESP_LOGI("dadchat", "page: pick %s (self=%s) -> %s", dadchat_room_token(room),
             dadchat_room_person_name(s_self), ok ? "kept" : "fell back to group");
}

#if CONFIG_MUSE_DADCHAT_REPLAY
static void on_replay(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SHORT_CLICKED) {
        dadchat_replay_request_latest();
    } else if (code == LV_EVENT_LONG_PRESSED) {
        dadchat_replay_request_older();
    }
}
#endif

/* The diagnostic line: the resolved identity, or the raw values when
 * the kid is unknown. One line; the label truncates with dots. */
static void build_diag(char *out, size_t cap, dadchat_room_t self, const char *node, const char *ble)
{
    if (self != DADCHAT_ROOM_NONE) {
        char tail[7];
        last6(node[0] ? node : ble, tail);
        snprintf(out, cap, "%s - %s", dadchat_room_person_name(self), tail);
    } else if (node[0]) {
        snprintf(out, cap, "未認出 - node=%s", node);
    } else {
        snprintf(out, cap, "未認出 - node=（空） ble=%s", ble);
    }
}

void muse_dadchat_page_build(lv_obj_t *tileview, int col)
{
    int w = muse_board->width;
    int h = muse_board->height;
    int s = w < h ? w : h;
    float k = s / 466.0f;
    const muse_type_t *type = muse_type(s);

    s_tile = lv_tileview_add_tile(tileview, col, 0, LV_DIR_HOR);
    muse_theme_set_style_bg_color(s_tile, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_tile, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(s_tile, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *title = lv_label_create(s_tile);
    lv_label_set_text(title, "聊天室");
    lv_obj_set_style_text_font(title, muse_lang_label_font("聊天室", type->title), 0);
    muse_theme_set_style_text_color(title, lv_color_hex(COLOR_DIM), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, (int)lroundf(34 * k));

    /* Five big room buttons in one column; the kid's own is hidden by
     * the tick, and the column is centered so a hidden button never
     * leaves a gap. The whole page is built always — a gadget whose
     * kid is unknown shows all five (fail open). */
    int btn_w = (int)lroundf(320 * k);
    int btn_h = (int)lroundf(46 * k);
    int gap = (int)lroundf(8 * k);
    int rooms_top = (int)lroundf(80 * k);
    for (int r = 0; r < DADCHAT_ROOM_COUNT; r++) {
        dadchat_room_t room = (dadchat_room_t)r;
        lv_obj_t *btn = lv_obj_create(s_tile);
        lv_obj_remove_style_all(btn);
        lv_obj_set_size(btn, btn_w, btn_h);
        lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COLOR_ROOM_IDLE), 0);
        lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, rooms_top + r * (btn_h + gap));
        lv_obj_add_event_cb(btn, on_room, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)room);
        s_room_label[r] = lv_label_create(btn);
        lv_obj_set_style_text_font(s_room_label[r], muse_lang_label_font(dadchat_room_pill_label(room), type->date), 0);
        lv_label_set_text(s_room_label[r], dadchat_room_pill_label(room));
        lv_obj_align(s_room_label[r], LV_ALIGN_CENTER, 0, 0);
        s_room[r] = btn;
    }

#if CONFIG_MUSE_DADCHAT_REPLAY
    /* The replay button (§08): one wide orange button under the rooms.
     * A tap replays the newest stored note; a long press steps the
     * selection one older. Hidden until a note is stored. */
    int replay_top = rooms_top + DADCHAT_ROOM_COUNT * (btn_h + gap) + (int)lroundf(6 * k);
    s_replay = lv_obj_create(s_tile);
    lv_obj_remove_style_all(s_replay);
    lv_obj_set_size(s_replay, btn_w, (int)lroundf(44 * k));
    lv_obj_set_style_radius(s_replay, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_replay, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_replay, lv_color_hex(COLOR_REPLAY), 0);
    lv_obj_remove_flag(s_replay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_replay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(s_replay, LV_ALIGN_TOP_MID, 0, replay_top);
    lv_obj_add_event_cb(s_replay, on_replay, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(s_replay, on_replay, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_add_flag(s_replay, LV_OBJ_FLAG_HIDDEN);
    s_replay_label = lv_label_create(s_replay);
    lv_obj_set_style_text_font(s_replay_label, muse_lang_label_font("重播上一則", type->date), 0);
    lv_obj_set_style_text_color(s_replay_label, lv_color_hex(COLOR_TEXT), 0);
    lv_label_set_text(s_replay_label, "重播上一則");   /* no ↻: the device font has no U+21BB */
    lv_obj_align(s_replay_label, LV_ALIGN_CENTER, 0, 0);
#endif

    s_diag = lv_label_create(s_tile);
    lv_obj_set_style_text_font(s_diag, muse_lang_label_font("未認出", type->small), 0);
    muse_theme_set_style_text_color(s_diag, lv_color_hex(COLOR_DIM), 0);
    lv_obj_set_style_text_align(s_diag, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_diag, (int)lroundf(340 * k));
    lv_label_set_long_mode(s_diag, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text(s_diag, "");
    lv_obj_align(s_diag, LV_ALIGN_TOP_MID, 0, (int)lroundf(404 * k));
}

lv_obj_t *muse_dadchat_page_tile(void)
{
    return s_tile;
}

void muse_dadchat_page_tick(void)
{
    if (!s_tile) return;
    muse_ble_status_t bs;
    muse_ble_status(&bs);
    dadchat_room_t self = dadchat_room_self(bs.name);
    bool token = muse_link_token_stored();
    bool locked = muse_passcode_ui_locked_face();
    dadchat_room_t selected = dadchat_room_get();
#if CONFIG_MUSE_DADCHAT_REPLAY
    int replay_n = dadchat_replay_count();
#else
    int replay_n = 0;
#endif
    const char *node = dadchat_room_self_node_id();
    s_self = self;

    if (self != s_shown_self || selected != s_shown_selected) {
        s_shown_self = self;
        s_shown_selected = selected;
        for (int r = 0; r < DADCHAT_ROOM_COUNT; r++) {
            dadchat_room_t room = (dadchat_room_t)r;
            if (s_room[r]) lv_obj_set_flag(s_room[r], LV_OBJ_FLAG_HIDDEN, !dadchat_room_page_visible(room, self));
            style_room(room, room == selected);
        }
    }

#if CONFIG_MUSE_DADCHAT_REPLAY
    bool show_replay = replay_n > 0;
    if (show_replay != s_replay_shown) {
        s_replay_shown = show_replay;
        if (s_replay) lv_obj_set_flag(s_replay, LV_OBJ_FLAG_HIDDEN, !show_replay);
    }
#endif

    char diag[96];
    build_diag(diag, sizeof(diag), self, node, bs.name);
    lv_label_set_text(s_diag, diag);

    /* The gate values, on change only: this is the line that settles
     * the 1.3.2/1.3.3 mystery (which input is wrong when the page
     * disagrees with the boot log). */
    if (self != s_log_self || token != s_log_token || locked != s_log_locked ||
        selected != s_log_selected || replay_n != s_log_replay ||
        strcmp(node, s_log_node) != 0 || strcmp(bs.name, s_log_ble) != 0) {
        s_log_self = self;
        s_log_token = token;
        s_log_locked = locked;
        s_log_selected = selected;
        s_log_replay = replay_n;
        snprintf(s_log_node, sizeof(s_log_node), "%s", node);
        snprintf(s_log_ble, sizeof(s_log_ble), "%s", bs.name);
        const char *self_name = dadchat_room_person_name(self);
        ESP_LOGI("dadchat", "page: self=%s node=%s ble=%s token=%d locked=%d room=%s replay=%d",
                 self_name[0] ? self_name : "NONE", node, bs.name, (int)token, (int)locked,
                 dadchat_room_token(selected), replay_n);
    }
}
