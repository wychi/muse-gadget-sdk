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
#ifndef DADCHAT_PAGE_DEVICE_FAKES_H
#define DADCHAT_PAGE_DEVICE_FAKES_H
/* Dad Chat 1.3.5 regression test (test_dadchat_page_device.py): the
 * hardware-free stand-ins for the ESP-IDF / LVGL surface the pager
 * test compiles against. The fake headers in the stage (lvgl.h,
 * esp_log.h, the freertos headers, driver/gpio.h, ...) all include
 * this file, as muse_ptt_ui_fakes.h does for the PTT harness. LVGL
 * objects are opaque pointers; the harness hands out distinct ones
 * so it can tell the pager tiles apart. (A plain include guard, not
 * #pragma once: the stage holds a copy of this file, and a copy is a
 * different inode, so #pragma once would let it in twice.) */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sdkconfig.h"

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERROR_CHECK(x) do { if ((x) != ESP_OK) abort(); } while (0)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define IRAM_ATTR

typedef int BaseType_t;
typedef uint32_t TickType_t;
typedef void *TaskHandle_t;
typedef void *SemaphoreHandle_t;
typedef void *QueueHandle_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define portMAX_DELAY UINT32_MAX
#ifndef portTICK_PERIOD_MS
#define portTICK_PERIOD_MS 1
#endif

typedef int gpio_num_t;
typedef void *esp_codec_dev_handle_t;

typedef struct lv_obj lv_obj_t;
typedef struct lv_event lv_event_t;
typedef struct lv_display lv_display_t;
typedef struct lv_indev lv_indev_t;
typedef struct lv_font lv_font_t;
typedef uint32_t lv_color_t;
typedef uint32_t lv_style_selector_t;
typedef int lv_align_t;
typedef int lv_dir_t;
typedef int lv_event_code_t;
typedef void (*lv_event_cb_t)(lv_event_t *e);

#define LV_DIR_HOR 1
#define LV_DIR_LEFT 2
#define LV_DIR_RIGHT 4
#define LV_DIR_VER 8
#define LV_ALIGN_TOP_MID 1
#define LV_ALIGN_CENTER 2
#define LV_ALIGN_BOTTOM_MID 3
#define LV_OBJ_FLAG_SCROLLABLE (1u << 0)
#define LV_OBJ_FLAG_CLICKABLE (1u << 1)
#define LV_OBJ_FLAG_HIDDEN (1u << 2)
#define LV_EVENT_SHORT_CLICKED 1
#define LV_EVENT_LONG_PRESSED 2
#define LV_EVENT_VALUE_CHANGED 3
#define LV_EVENT_ALL 0
#define LV_OPA_COVER 255
#define LV_OPA_TRANSP 0
#define LV_OPA_70 178
#define LV_RADIUS_CIRCLE 0x7fff
#define LV_LABEL_LONG_MODE_DOTS 1
#define LV_LABEL_LONG_MODE_WRAP 2
#define LV_TEXT_ALIGN_CENTER 1
#define LV_TEXT_ALIGN_LEFT 0
#define LV_ANIM_OFF 0
#define LV_SCROLLBAR_MODE_OFF 0
#define LV_SIZE_CONTENT (-1)
#define LV_PCT(x) (x)
#define lv_pct(x) (x)

#define LV_PART_MAIN 0
#define LV_PART_INDICATOR 1
#define LV_PART_KNOB 2

static inline lv_color_t lv_color_hex(uint32_t c) { return (lv_color_t)c; }
static inline lv_color_t lv_color_black(void) { return 0; }
static inline lv_color_t lv_color_white(void) { return 0xffffff; }

/* The pager test's fake LVGL: implemented in the harness, which
 * records every tileview_add_tile call (tile + column) so the test
 * can read the pager's layout back. */
lv_obj_t *lv_tileview_create(lv_obj_t *parent);
lv_obj_t *lv_tileview_add_tile(lv_obj_t *tv, int col, int row, lv_dir_t dir);
void lv_tileview_set_tile(lv_obj_t *tv, lv_obj_t *tile, int anim);
lv_obj_t *lv_obj_create(lv_obj_t *parent);
lv_obj_t *lv_label_create(lv_obj_t *parent);
void lv_obj_set_style_bg_color(lv_obj_t *obj, lv_color_t color, lv_style_selector_t sel);
void lv_obj_set_style_bg_opa(lv_obj_t *obj, unsigned opa, lv_style_selector_t sel);
void lv_obj_set_style_text_color(lv_obj_t *obj, lv_color_t color, lv_style_selector_t sel);
void lv_obj_set_style_text_font(lv_obj_t *obj, const lv_font_t *font, lv_style_selector_t sel);
void lv_obj_set_style_text_align(lv_obj_t *obj, int align, lv_style_selector_t sel);
void lv_obj_set_style_radius(lv_obj_t *obj, int r, lv_style_selector_t sel);
void lv_obj_set_style_border_width(lv_obj_t *obj, int w, lv_style_selector_t sel);
void lv_obj_set_style_border_color(lv_obj_t *obj, lv_color_t color, lv_style_selector_t sel);
void lv_obj_set_size(lv_obj_t *obj, int w, int h);
void lv_obj_set_width(lv_obj_t *obj, int w);
void lv_obj_align(lv_obj_t *obj, lv_align_t align, int x, int y);
void lv_obj_set_scrollbar_mode(lv_obj_t *obj, int mode);
void lv_obj_remove_flag(lv_obj_t *obj, unsigned flag);
void lv_obj_add_flag(lv_obj_t *obj, unsigned flag);
void lv_obj_set_flag(lv_obj_t *obj, unsigned flag, bool value);
void lv_obj_remove_style_all(lv_obj_t *obj);
void lv_obj_add_event_cb(lv_obj_t *obj, lv_event_cb_t cb, lv_event_code_t code, void *user);
void lv_obj_update_layout(lv_obj_t *obj);
void lv_label_set_text(lv_obj_t *label, const char *text);
void lv_label_set_long_mode(lv_obj_t *label, int mode);
lv_event_code_t lv_event_get_code(lv_event_t *e);
void *lv_event_get_user_data(lv_event_t *e);

/* The Pomodoro page (1.3.6) rides the same harness: its arc, its
 * placement calls, its session clock and its NVS basket. */
lv_obj_t *lv_arc_create(lv_obj_t *parent);
void lv_arc_set_bg_angles(lv_obj_t *obj, int start, int end);
void lv_arc_set_rotation(lv_obj_t *obj, int rotation);
void lv_arc_set_range(lv_obj_t *obj, int min, int max);
void lv_arc_set_value(lv_obj_t *obj, int value);
void lv_obj_remove_style(lv_obj_t *obj, void *style, lv_style_selector_t sel);
void lv_obj_set_pos(lv_obj_t *obj, int x, int y);
void lv_obj_set_style_arc_width(lv_obj_t *obj, int width, lv_style_selector_t sel);
void lv_obj_set_style_arc_color(lv_obj_t *obj, lv_color_t color, lv_style_selector_t sel);
void lv_obj_set_style_arc_rounded(lv_obj_t *obj, bool rounded, lv_style_selector_t sel);
int64_t esp_timer_get_time(void);

typedef void *nvs_handle_t;
typedef enum { NVS_READONLY, NVS_READWRITE } nvs_open_mode_t;
esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *out);
esp_err_t nvs_get_i32(nvs_handle_t nvs, const char *key, int32_t *out);
esp_err_t nvs_get_u16(nvs_handle_t nvs, const char *key, uint16_t *out);
esp_err_t nvs_get_u8(nvs_handle_t nvs, const char *key, uint8_t *out);
esp_err_t nvs_get_u32(nvs_handle_t nvs, const char *key, uint32_t *out);
esp_err_t nvs_set_i32(nvs_handle_t nvs, const char *key, int32_t value);
esp_err_t nvs_set_u16(nvs_handle_t nvs, const char *key, uint16_t value);
esp_err_t nvs_set_u8(nvs_handle_t nvs, const char *key, uint8_t value);
esp_err_t nvs_set_u32(nvs_handle_t nvs, const char *key, uint32_t value);
esp_err_t nvs_commit(nvs_handle_t nvs);
void nvs_close(nvs_handle_t nvs);

#endif /* DADCHAT_PAGE_DEVICE_FAKES_H */
