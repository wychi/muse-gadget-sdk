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
 * Pomodoro homework timer (1.3.6): the page. Drawn with plain LVGL
 * shapes (circles and a ring), no bitmap assets. The rules are in
 * muse_pomodoro_core.c; this file owns the session clock, the NVS
 * basket and the drawing. LVGL-task-only.
 *
 * The session clock is esp_timer time, so a tomato keeps growing
 * while the screen sleeps; waking the gadget shows where it got to,
 * and a session that finished asleep harvests on the next tick.
 * There is no tone or motor on this board, so finishing is a visual
 * flash (red tomato, green background) — v1 on purpose.
 */

#include "muse_pomodoro_page.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <math.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "sdkconfig.h"

#include "muse_board.h"
#include "muse_clock.h"
#include "muse_lang.h"
#include "muse_pomodoro_core.h"
#include "muse_theme_lvgl.h"
#include "muse_type.h"

#define COLOR_RING_BG 0x22301a
#define COLOR_RING 0xa3c14a
#define COLOR_RING_BREAK 0x5aa7d6
#define COLOR_SEED 0x9a7b4f
#define COLOR_LEAF 0x5da244
#define COLOR_STEM 0x4a7c3a
#define COLOR_GREEN 0x7cb342
#define COLOR_HALF 0xe07b39
#define COLOR_RED 0xd63a2f
#define COLOR_TEXT 0xffffff
#define COLOR_DIM 0x9db38a
#define COLOR_BTN 0x2e4a1e
#define COLOR_END_BG 0x3a2020
#define COLOR_HARVEST_BG 0x1d3312

#define BREAK_MS (5 * 60 * 1000)
#define HARVEST_MS 3500
#define BASKET_SHOWN 8   /* circles in the row; the label counts the rest */

typedef enum {
    POMO_IDLE = 0,
    POMO_RUNNING,
    POMO_PAUSED,
    POMO_HARVEST,
    POMO_BREAK,
} pomo_state_t;

static const int CHOICE_MIN[] = {10, 15, 25};
#define CHOICE_COUNT (sizeof(CHOICE_MIN) / sizeof(CHOICE_MIN[0]))

static lv_obj_t *s_tile;
static lv_obj_t *s_ring;
static lv_obj_t *s_fruit;
static lv_obj_t *s_stem;
static lv_obj_t *s_leaf_l;
static lv_obj_t *s_leaf_r;
static lv_obj_t *s_label;
static lv_obj_t *s_choice[CHOICE_COUNT];
static lv_obj_t *s_end;
static lv_obj_t *s_basket_label;
static lv_obj_t *s_basket_dot[BASKET_SHOWN];

static float s_k = 1.0f;      /* 466-based scale, like the chatroom page */
static int s_cx;              /* tomato centre */
static int s_cy;

static pomo_state_t s_state = POMO_IDLE;
static int64_t s_total_ms;    /* this session (or break) */
static int64_t s_accum_ms;    /* elapsed before the current segment */
static int64_t s_seg_start_us;
static int64_t s_harvest_until_us;
static char s_idle_label[64] = "選一顆蕃茄，開始專心";

static pomodoro_basket_t s_basket;
static bool s_basket_loaded;
static int64_t s_last_day_check_us;

/* What the screen last showed, so the tick restyles on change only. */
static pomo_state_t s_shown_state = (pomo_state_t)-1;
static pomodoro_stage_t s_shown_stage = POMODORO_STAGE_COUNT;
static int s_shown_pct = -1;
static int s_shown_fruit = -1;
static uint16_t s_shown_total = UINT16_MAX;
static char s_shown_label[64];

static int64_t now_us(void)
{
    return esp_timer_get_time();
}

static int64_t elapsed_ms(void)
{
    int64_t ms = s_accum_ms;
    if (s_state == POMO_RUNNING || s_state == POMO_BREAK) {
        ms += (now_us() - s_seg_start_us) / 1000;
    }
    return ms;
}

/* --- the basket in NVS ------------------------------------------- */

#define POMO_NVS_NS "pomodoro"

static void basket_load(void)
{
    if (s_basket_loaded) return;
    s_basket_loaded = true;
    memset(&s_basket, 0, sizeof(s_basket));
    nvs_handle_t nvs;
    if (nvs_open(POMO_NVS_NS, NVS_READONLY, &nvs) != ESP_OK) return;
    int32_t day = 0;
    uint16_t total = 0;
    uint8_t count = 0;
    uint32_t packed = 0;
    nvs_get_i32(nvs, "day", &day);
    nvs_get_u16(nvs, "total", &total);
    nvs_get_u8(nvs, "count", &count);
    nvs_get_u32(nvs, "packed", &packed);
    nvs_close(nvs);
    s_basket.day = day;
    s_basket.total = total;
    pomodoro_basket_unpack(&s_basket, packed, count);
    ESP_LOGI("pomodoro", "basket loaded day=%ld total=%d", (long)s_basket.day, s_basket.total);
}

static void basket_save(void)
{
    nvs_handle_t nvs;
    if (nvs_open(POMO_NVS_NS, NVS_READWRITE, &nvs) != ESP_OK) {
        ESP_LOGW("pomodoro", "basket save: nvs_open failed");
        return;
    }
    nvs_set_i32(nvs, "day", s_basket.day);
    nvs_set_u16(nvs, "total", s_basket.total);
    nvs_set_u8(nvs, "count", s_basket.count);
    nvs_set_u32(nvs, "packed", pomodoro_basket_pack(&s_basket));
    nvs_commit(nvs);
    nvs_close(nvs);
}

static int32_t today_key(void)
{
    struct tm tm;
    if (!muse_clock_local(&tm)) return 0;
    return pomodoro_day_key(tm.tm_year + 1900, tm.tm_yday);
}

/* --- session transitions ----------------------------------------- */

static void start_session(int minutes)
{
    s_state = POMO_RUNNING;
    s_total_ms = (int64_t)minutes * 60 * 1000;
    s_accum_ms = 0;
    s_seg_start_us = now_us();
    ESP_LOGI("pomodoro", "start min=%d", minutes);
}

static void harvest(bool finished, float frac)
{
    pomodoro_ripeness_t ripe = pomodoro_ripeness_for(frac, finished);
    pomodoro_basket_add(&s_basket, ripe);
    basket_save();
    if (finished) {
        ESP_LOGI("pomodoro", "done basket=%d", s_basket.total);
        s_state = POMO_HARVEST;
        s_harvest_until_us = now_us() + (int64_t)HARVEST_MS * 1000;
    } else {
        ESP_LOGI("pomodoro", "early frac=%.2f basket=%d", (double)frac, s_basket.total);
        s_state = POMO_IDLE;
        snprintf(s_idle_label, sizeof(s_idle_label), "半熟的也收好了，再種一顆？");
    }
}

static void end_early(void)
{
    if (s_state != POMO_RUNNING && s_state != POMO_PAUSED) return;
    harvest(false, pomodoro_fraction(elapsed_ms(), s_total_ms));
}

static void on_choice(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_SHORT_CLICKED) return;
    if (s_state != POMO_IDLE) return;
    int minutes = (int)(intptr_t)lv_event_get_user_data(e);
    start_session(minutes);
}

static void on_end(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_SHORT_CLICKED) return;
    end_early();
}

static void on_tile(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_LONG_PRESSED) {
        end_early();
        return;
    }
    if (code != LV_EVENT_SHORT_CLICKED) return;
    if (s_state == POMO_RUNNING) {
        s_accum_ms = elapsed_ms();
        s_state = POMO_PAUSED;
        ESP_LOGI("pomodoro", "pause frac=%.2f",
                 (double)pomodoro_fraction(s_accum_ms, s_total_ms));
    } else if (s_state == POMO_PAUSED) {
        s_seg_start_us = now_us();
        s_state = POMO_RUNNING;
        ESP_LOGI("pomodoro", "resume");
    } else if (s_state == POMO_BREAK) {
        s_state = POMO_IDLE;   /* tap skips the rest of the break */
        snprintf(s_idle_label, sizeof(s_idle_label), "選一顆蕃茄，開始專心");
        ESP_LOGI("pomodoro", "break skipped");
    }
}

/* --- drawing ------------------------------------------------------ */

static lv_obj_t *make_circle(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void place(lv_obj_t *o, int cx, int cy, int w, int h)
{
    lv_obj_set_size(o, w, h);
    lv_obj_set_pos(o, cx - w / 2, cy - h / 2);
}

/* The tomato at a stage: fruit size grows with the fraction, the
 * stem and leaves carry the early stages. */
static void draw_tomato(pomodoro_stage_t stage, float frac)
{
    int fruit = 0;
    uint32_t fruit_color = COLOR_GREEN;
    bool stem = true;
    int leaf_w = (int)lroundf(64 * s_k);
    int leaf_h = (int)lroundf(30 * s_k);
    switch (stage) {
    case POMODORO_STAGE_SEED:
        fruit = (int)lroundf(44 * s_k);
        fruit_color = COLOR_SEED;
        stem = false;
        leaf_w = 0;
        break;
    case POMODORO_STAGE_SPROUT:
        leaf_w = (int)lroundf(46 * s_k);
        leaf_h = (int)lroundf(22 * s_k);
        break;
    case POMODORO_STAGE_LEAVES:
        leaf_w = (int)lroundf(82 * s_k);
        leaf_h = (int)lroundf(38 * s_k);
        break;
    case POMODORO_STAGE_GREEN:
        fruit = (int)lroundf((46 + 150 * frac) * s_k);
        fruit_color = COLOR_GREEN;
        break;
    case POMODORO_STAGE_RIPENING:
        fruit = (int)lroundf((46 + 150 * frac) * s_k);
        fruit_color = COLOR_HALF;
        break;
    case POMODORO_STAGE_RED:
    default:
        fruit = (int)lroundf(196 * s_k);
        fruit_color = COLOR_RED;
        break;
    }

    if (fruit > 0) {
        lv_obj_remove_flag(s_fruit, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(s_fruit, lv_color_hex(fruit_color), 0);
        place(s_fruit, s_cx, s_cy, fruit, fruit);
    } else {
        lv_obj_add_flag(s_fruit, LV_OBJ_FLAG_HIDDEN);
    }

    int top = fruit > 0 ? s_cy - fruit / 2 : s_cy;
    if (stem) {
        int stem_h = (int)lroundf(36 * s_k);
        lv_obj_remove_flag(s_stem, LV_OBJ_FLAG_HIDDEN);
        place(s_stem, s_cx, top - stem_h / 2 + (int)lroundf(6 * s_k),
              (int)lroundf(14 * s_k), stem_h);
    } else {
        lv_obj_add_flag(s_stem, LV_OBJ_FLAG_HIDDEN);
    }
    if (leaf_w > 0) {
        int leaf_y = top - (int)lroundf(30 * s_k);
        lv_obj_remove_flag(s_leaf_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_leaf_r, LV_OBJ_FLAG_HIDDEN);
        place(s_leaf_l, s_cx - leaf_w / 2, leaf_y, leaf_w, leaf_h);
        place(s_leaf_r, s_cx + leaf_w / 2, leaf_y, leaf_w, leaf_h);
    } else {
        lv_obj_add_flag(s_leaf_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_leaf_r, LV_OBJ_FLAG_HIDDEN);
    }
}

static const char *stage_label(pomodoro_stage_t stage)
{
    switch (stage) {
    case POMODORO_STAGE_SEED: return "種子種下了";
    case POMODORO_STAGE_SPROUT: return "發芽了";
    case POMODORO_STAGE_LEAVES: return "長葉子了";
    case POMODORO_STAGE_GREEN: return "結綠蕃茄了";
    case POMODORO_STAGE_RIPENING: return "快熟了…";
    case POMODORO_STAGE_RED: return "熟了！收進籃子";
    default: return "";
    }
}

static void draw_basket(void)
{
    int shown = s_basket.count < BASKET_SHOWN ? s_basket.count : BASKET_SHOWN;
    int d = (int)lroundf(26 * s_k);
    int pitch = (int)lroundf(32 * s_k);
    int cy = (int)lroundf(420 * s_k);
    for (int i = 0; i < BASKET_SHOWN; i++) {
        if (i >= shown) {
            lv_obj_add_flag(s_basket_dot[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        uint32_t color = s_basket.entries[i] == POMODORO_RIPE_RED ? COLOR_RED
                         : s_basket.entries[i] == POMODORO_RIPE_HALF ? COLOR_HALF
                                                                     : COLOR_GREEN;
        lv_obj_remove_flag(s_basket_dot[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(s_basket_dot[i], lv_color_hex(color), 0);
        int cx = s_cx + (int)lroundf((i - (shown - 1) / 2.0f) * pitch);
        place(s_basket_dot[i], cx, cy, d, d);
    }
    char text[48];
    if (s_basket.total > shown) {
        snprintf(text, sizeof(text), "今天 %d 顆", s_basket.total);
    } else if (s_basket.total > 0) {
        snprintf(text, sizeof(text), "今天的籃子");
    } else {
        snprintf(text, sizeof(text), "籃子還是空的");
    }
    lv_label_set_text(s_basket_label, text);
}

void muse_pomodoro_page_build(lv_obj_t *tileview, int col)
{
    int w = muse_board->width;
    int h = muse_board->height;
    int s = w < h ? w : h;
    s_k = s / 466.0f;
    s_cx = w / 2;
    s_cy = (int)lroundf(208 * s_k);
    const muse_type_t *type = muse_type(s);

    basket_load();

    s_tile = lv_tileview_add_tile(tileview, col, 0, LV_DIR_HOR);
    muse_theme_set_style_bg_color(s_tile, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_tile, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(s_tile, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(s_tile, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_tile, on_tile, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(s_tile, on_tile, LV_EVENT_LONG_PRESSED, NULL);

    lv_obj_t *title = lv_label_create(s_tile);
    lv_label_set_text(title, "蕃茄鐘");
    lv_obj_set_style_text_font(title, muse_lang_label_font("蕃茄鐘", type->title), 0);
    muse_theme_set_style_text_color(title, lv_color_hex(COLOR_DIM), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, (int)lroundf(30 * s_k));

    /* The progress ring: time passing, without numbers. */
    int ring_d = (int)lroundf(424 * s_k);
    s_ring = lv_arc_create(s_tile);
    lv_obj_set_size(s_ring, ring_d, ring_d);
    lv_obj_set_pos(s_ring, s_cx - ring_d / 2, s_cy - ring_d / 2);
    lv_arc_set_bg_angles(s_ring, 0, 360);
    lv_arc_set_rotation(s_ring, 270);
    lv_arc_set_range(s_ring, 0, 100);
    lv_arc_set_value(s_ring, 0);
    lv_obj_remove_style(s_ring, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_arc_width(s_ring, (int)lroundf(10 * s_k), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_ring, lv_color_hex(COLOR_RING_BG), LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_ring, (int)lroundf(10 * s_k), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ring, lv_color_hex(COLOR_RING), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_ring, true, LV_PART_INDICATOR);

    s_leaf_l = make_circle(s_tile, COLOR_LEAF);
    s_leaf_r = make_circle(s_tile, COLOR_LEAF);
    s_stem = make_circle(s_tile, COLOR_STEM);
    lv_obj_set_style_radius(s_stem, (int)lroundf(7 * s_k), 0);
    s_fruit = make_circle(s_tile, COLOR_SEED);

    s_label = lv_label_create(s_tile);
    lv_obj_set_style_text_font(s_label, muse_lang_label_font("種子種下了", type->date), 0);
    lv_obj_set_style_text_color(s_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_align(s_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_label, (int)lroundf(360 * s_k));
    lv_label_set_text(s_label, "");
    lv_obj_align(s_label, LV_ALIGN_TOP_MID, 0, (int)lroundf(322 * s_k));

    /* The length choices: big pills, one tap starts. */
    int btn_w = (int)lroundf(108 * s_k);
    int btn_h = (int)lroundf(54 * s_k);
    int gap = (int)lroundf(12 * s_k);
    int row_w = (int)CHOICE_COUNT * btn_w + ((int)CHOICE_COUNT - 1) * gap;
    for (size_t i = 0; i < CHOICE_COUNT; i++) {
        lv_obj_t *btn = lv_obj_create(s_tile);
        lv_obj_remove_style_all(btn);
        lv_obj_set_size(btn, btn_w, btn_h);
        lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COLOR_BTN), 0);
        lv_obj_set_style_border_width(btn, 2, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(COLOR_RING), 0);
        lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(btn, s_cx - row_w / 2 + (int)i * (btn_w + gap),
                       (int)lroundf(356 * s_k));
        lv_obj_add_event_cb(btn, on_choice, LV_EVENT_SHORT_CLICKED,
                            (void *)(intptr_t)CHOICE_MIN[i]);
        char text[24];
        snprintf(text, sizeof(text), "%d 分鐘", CHOICE_MIN[i]);
        lv_obj_t *label = lv_label_create(btn);
        lv_obj_set_style_text_font(label, muse_lang_label_font(text, type->date), 0);
        lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
        lv_label_set_text(label, text);
        lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
        s_choice[i] = btn;
    }

    /* Ending early: a quiet pill in the choices' place. Long-press
     * anywhere on the page does the same. */
    s_end = lv_obj_create(s_tile);
    lv_obj_remove_style_all(s_end);
    lv_obj_set_size(s_end, (int)lroundf(132 * s_k), (int)lroundf(46 * s_k));
    lv_obj_set_style_radius(s_end, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_end, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_end, lv_color_hex(COLOR_END_BG), 0);
    lv_obj_set_style_border_width(s_end, 1, 0);
    lv_obj_set_style_border_color(s_end, lv_color_hex(COLOR_RED), 0);
    lv_obj_remove_flag(s_end, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_end, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(s_end, LV_ALIGN_TOP_MID, 0, (int)lroundf(360 * s_k));
    lv_obj_add_event_cb(s_end, on_end, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t *end_label = lv_label_create(s_end);
    lv_obj_set_style_text_font(end_label, muse_lang_label_font("提早結束", type->date), 0);
    lv_obj_set_style_text_color(end_label, lv_color_hex(COLOR_TEXT), 0);
    lv_label_set_text(end_label, "提早結束");
    lv_obj_align(end_label, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(s_end, LV_OBJ_FLAG_HIDDEN);

    for (int i = 0; i < BASKET_SHOWN; i++) {
        s_basket_dot[i] = make_circle(s_tile, COLOR_RED);
        lv_obj_add_flag(s_basket_dot[i], LV_OBJ_FLAG_HIDDEN);
    }
    s_basket_label = lv_label_create(s_tile);
    lv_obj_set_style_text_font(s_basket_label, muse_lang_label_font("今天的籃子", type->small), 0);
    muse_theme_set_style_text_color(s_basket_label, lv_color_hex(COLOR_DIM), 0);
    lv_obj_set_style_text_align(s_basket_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(s_basket_label, (int)lroundf(300 * s_k));
    lv_label_set_text(s_basket_label, "");
    lv_obj_align(s_basket_label, LV_ALIGN_TOP_MID, 0, (int)lroundf(438 * s_k));

    draw_tomato(POMODORO_STAGE_SEED, 0.0f);
    draw_basket();
}

lv_obj_t *muse_pomodoro_page_tile(void)
{
    return s_tile;
}

bool muse_pomodoro_page_active(void)
{
    return s_state != POMO_IDLE;
}

void muse_pomodoro_page_tick(void)
{
    if (!s_tile) return;
    int64_t now = now_us();

    /* A new day empties the basket (checked once a second; the clock
     * may arrive late, rollover handles that). */
    if (now - s_last_day_check_us > 1000000) {
        s_last_day_check_us = now;
        if (pomodoro_basket_rollover(&s_basket, today_key())) {
            basket_save();
            ESP_LOGI("pomodoro", "basket rollover day=%ld total=%d",
                     (long)s_basket.day, s_basket.total);
        }
    }

    /* Session transitions. */
    if (s_state == POMO_RUNNING && elapsed_ms() >= s_total_ms) {
        harvest(true, 1.0f);
    } else if (s_state == POMO_HARVEST && now >= s_harvest_until_us) {
        s_state = POMO_BREAK;
        s_total_ms = BREAK_MS;
        s_accum_ms = 0;
        s_seg_start_us = now;
        ESP_LOGI("pomodoro", "break start");
    } else if (s_state == POMO_BREAK && elapsed_ms() >= s_total_ms) {
        s_state = POMO_IDLE;
        snprintf(s_idle_label, sizeof(s_idle_label), "休息好了，再種一顆？");
        ESP_LOGI("pomodoro", "break done");
    }

    float frac = (s_state == POMO_RUNNING || s_state == POMO_PAUSED || s_state == POMO_BREAK)
                     ? pomodoro_fraction(elapsed_ms(), s_total_ms)
                     : 0.0f;
    pomodoro_stage_t stage = s_state == POMO_HARVEST ? POMODORO_STAGE_RED
                             : s_state == POMO_BREAK ? POMODORO_STAGE_LEAVES
                             : s_state == POMO_IDLE  ? POMODORO_STAGE_SEED
                                                     : pomodoro_stage_for(frac);
    int pct = (int)lroundf(frac * 100.0f);
    int fruit_bucket = (int)lroundf(frac * 50.0f);   /* redraw growth in 2% steps */

    const char *label = s_state == POMO_IDLE     ? s_idle_label
                        : s_state == POMO_PAUSED ? "暫停中，點一下繼續"
                        : s_state == POMO_BREAK  ? "休一下，站起來走走"
                                                 : stage_label(stage);

    if (s_state != s_shown_state) {
        s_shown_state = s_state;
        bool idle = s_state == POMO_IDLE;
        bool in_session = s_state == POMO_RUNNING || s_state == POMO_PAUSED;
        for (size_t i = 0; i < CHOICE_COUNT; i++) {
            lv_obj_set_flag(s_choice[i], LV_OBJ_FLAG_HIDDEN, !idle);
        }
        lv_obj_set_flag(s_end, LV_OBJ_FLAG_HIDDEN, !in_session);
        muse_theme_set_style_bg_color(
            s_tile, lv_color_hex(s_state == POMO_HARVEST ? COLOR_HARVEST_BG : 0x000000), 0);
        lv_obj_set_style_arc_color(
            s_ring, lv_color_hex(s_state == POMO_BREAK ? COLOR_RING_BREAK : COLOR_RING),
            LV_PART_INDICATOR);
        s_shown_stage = POMODORO_STAGE_COUNT;   /* force the tomato redraw */
        s_shown_pct = -1;
    }
    if (stage != s_shown_stage || fruit_bucket != s_shown_fruit) {
        s_shown_stage = stage;
        s_shown_fruit = fruit_bucket;
        draw_tomato(stage, s_state == POMO_HARVEST ? 1.0f : frac);
    }
    if (pct != s_shown_pct) {
        s_shown_pct = pct;
        lv_arc_set_value(s_ring, pct);
    }
    if (strcmp(label, s_shown_label) != 0) {
        snprintf(s_shown_label, sizeof(s_shown_label), "%s", label);
        lv_label_set_text(s_label, label);
    }
    if (s_basket.total != s_shown_total) {
        s_shown_total = s_basket.total;
        draw_basket();
    }
}
