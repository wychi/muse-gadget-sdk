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
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dadchat_page_device_fakes.h"
#include "muse_home_ui.h"   /* MUSE_HOME_UI: the staged sdkconfig's BLE_AUDIO */
#include "muse_board.h"
#include "muse_dadchat_page.h"
#include "muse_pomodoro_page.h"
#include "muse_clock.h"
#include "muse_dadchat_room.h"
#include "muse_dadchat_room_core.h"
#include "muse_lang.h"
#include "muse_latest_reply.h"
#include "muse_ble.h"
#include "muse_link.h"
#include "muse_theme_lvgl.h" /* the .inc's build_pager uses the theme macros */
#include "muse_type.h"
#include "muse_voice.h"

/* s_home exactly as muse_ui.c declares it: a real bool on a home
 * build, compile-time false without BLE gadget audio. */
#if MUSE_HOME_UI
static bool s_home;
#else
static const bool s_home = false;
#endif
static lv_obj_t *s_tv, *s_face, *s_status, *s_settings;

/* The board under test: the Waveshare 1.75C round panel. */
static esp_err_t test_audio_init(esp_codec_dev_handle_t *spk, esp_codec_dev_handle_t *mic)
{
    (void)spk;
    (void)mic;
    return ESP_OK;
}
static const muse_board_t test_board = {
    .name = "Waveshare ESP32-S3-Touch-AMOLED-1.75C",
    .width = 466,
    .height = 466,
    .round = true,
    .touch = true,
    .audio_init = test_audio_init,
};
const muse_board_t *muse_board = &test_board;

/* Fake LVGL: distinct object pointers, and a record of every tile
 * the pager registers (tile + column), so the test reads the layout
 * back instead of trusting the helper's arithmetic alone. */
static lv_obj_t *tile_records[16];
static int tile_cols[16];
static int tile_count;
static uintptr_t obj_bump = 0x1000;
static lv_obj_t *new_obj(void)
{
    obj_bump += 16;
    return (lv_obj_t *)obj_bump;
}
lv_obj_t *lv_tileview_create(lv_obj_t *parent)
{
    (void)parent;
    return new_obj();
}
lv_obj_t *lv_tileview_add_tile(lv_obj_t *tv, int col, int row, lv_dir_t dir)
{
    (void)tv;
    (void)row;
    (void)dir;
    lv_obj_t *t = new_obj();
    assert(tile_count < (int)(sizeof(tile_records) / sizeof(tile_records[0])));
    tile_records[tile_count] = t;
    tile_cols[tile_count] = col;
    tile_count++;
    return t;
}
void lv_tileview_set_tile(lv_obj_t *tv, lv_obj_t *tile, int anim)
{
    (void)tv;
    (void)tile;
    (void)anim;
}
lv_obj_t *lv_obj_create(lv_obj_t *parent)
{
    (void)parent;
    return new_obj();
}
lv_obj_t *lv_label_create(lv_obj_t *parent)
{
    (void)parent;
    return new_obj();
}
void lv_obj_set_style_bg_color(lv_obj_t *o, lv_color_t c, lv_style_selector_t s)
{
    (void)o;
    (void)c;
    (void)s;
}
void lv_obj_set_style_bg_opa(lv_obj_t *o, unsigned opa, lv_style_selector_t s)
{
    (void)o;
    (void)opa;
    (void)s;
}
void lv_obj_set_style_text_color(lv_obj_t *o, lv_color_t c, lv_style_selector_t s)
{
    (void)o;
    (void)c;
    (void)s;
}
void lv_obj_set_style_text_font(lv_obj_t *o, const lv_font_t *f, lv_style_selector_t s)
{
    (void)o;
    (void)f;
    (void)s;
}
void lv_obj_set_style_text_align(lv_obj_t *o, int a, lv_style_selector_t s)
{
    (void)o;
    (void)a;
    (void)s;
}
void lv_obj_set_style_radius(lv_obj_t *o, int r, lv_style_selector_t s)
{
    (void)o;
    (void)r;
    (void)s;
}
void lv_obj_set_style_border_width(lv_obj_t *o, int w, lv_style_selector_t s)
{
    (void)o;
    (void)w;
    (void)s;
}
void lv_obj_set_style_border_color(lv_obj_t *o, lv_color_t c, lv_style_selector_t s)
{
    (void)o;
    (void)c;
    (void)s;
}
void lv_obj_set_size(lv_obj_t *o, int w, int h)
{
    (void)o;
    (void)w;
    (void)h;
}
void lv_obj_set_width(lv_obj_t *o, int w)
{
    (void)o;
    (void)w;
}
void lv_obj_align(lv_obj_t *o, lv_align_t a, int x, int y)
{
    (void)o;
    (void)a;
    (void)x;
    (void)y;
}
void lv_obj_set_scrollbar_mode(lv_obj_t *o, int m)
{
    (void)o;
    (void)m;
}
void lv_obj_remove_flag(lv_obj_t *o, unsigned f)
{
    (void)o;
    (void)f;
}
void lv_obj_add_flag(lv_obj_t *o, unsigned f)
{
    (void)o;
    (void)f;
}
void lv_obj_set_flag(lv_obj_t *o, unsigned f, bool v)
{
    (void)o;
    (void)f;
    (void)v;
}
void lv_obj_remove_style_all(lv_obj_t *o)
{
    (void)o;
}
void lv_obj_add_event_cb(lv_obj_t *o, lv_event_cb_t cb, lv_event_code_t c, void *u)
{
    (void)o;
    (void)cb;
    (void)c;
    (void)u;
}
void lv_obj_update_layout(lv_obj_t *o)
{
    (void)o;
}
void lv_label_set_text(lv_obj_t *l, const char *t)
{
    (void)l;
    (void)t;
}
void lv_label_set_long_mode(lv_obj_t *l, int m)
{
    (void)l;
    (void)m;
}
lv_event_code_t lv_event_get_code(lv_event_t *e)
{
    (void)e;
    return 0;
}
void *lv_event_get_user_data(lv_event_t *e)
{
    (void)e;
    return NULL;
}

/* The Pomodoro page's surface (1.3.6): arc, placement, clock, NVS.
 * NVS reads fail (empty basket), writes succeed and vanish. */
lv_obj_t *lv_arc_create(lv_obj_t *parent)
{
    (void)parent;
    return new_obj();
}
void lv_arc_set_bg_angles(lv_obj_t *o, int a, int b) { (void)o; (void)a; (void)b; }
void lv_arc_set_rotation(lv_obj_t *o, int r) { (void)o; (void)r; }
void lv_arc_set_range(lv_obj_t *o, int a, int b) { (void)o; (void)a; (void)b; }
void lv_arc_set_value(lv_obj_t *o, int v) { (void)o; (void)v; }
void lv_obj_remove_style(lv_obj_t *o, void *s, lv_style_selector_t sel)
{
    (void)o;
    (void)s;
    (void)sel;
}
void lv_obj_set_pos(lv_obj_t *o, int x, int y) { (void)o; (void)x; (void)y; }
void lv_obj_set_style_arc_width(lv_obj_t *o, int w, lv_style_selector_t sel)
{
    (void)o;
    (void)w;
    (void)sel;
}
void lv_obj_set_style_arc_color(lv_obj_t *o, lv_color_t c, lv_style_selector_t sel)
{
    (void)o;
    (void)c;
    (void)sel;
}
void lv_obj_set_style_arc_rounded(lv_obj_t *o, bool r, lv_style_selector_t sel)
{
    (void)o;
    (void)r;
    (void)sel;
}
int64_t esp_timer_get_time(void)
{
    return 0;
}
esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *out)
{
    (void)name;
    (void)mode;
    *out = NULL;
    return ESP_OK;
}
esp_err_t nvs_get_i32(nvs_handle_t n, const char *k, int32_t *out)
{
    (void)n; (void)k; (void)out;
    return ESP_FAIL;
}
esp_err_t nvs_get_u16(nvs_handle_t n, const char *k, uint16_t *out)
{
    (void)n; (void)k; (void)out;
    return ESP_FAIL;
}
esp_err_t nvs_get_u8(nvs_handle_t n, const char *k, uint8_t *out)
{
    (void)n; (void)k; (void)out;
    return ESP_FAIL;
}
esp_err_t nvs_get_u32(nvs_handle_t n, const char *k, uint32_t *out)
{
    (void)n; (void)k; (void)out;
    return ESP_FAIL;
}
esp_err_t nvs_set_i32(nvs_handle_t n, const char *k, int32_t v)
{
    (void)n; (void)k; (void)v;
    return ESP_OK;
}
esp_err_t nvs_set_u16(nvs_handle_t n, const char *k, uint16_t v)
{
    (void)n; (void)k; (void)v;
    return ESP_OK;
}
esp_err_t nvs_set_u8(nvs_handle_t n, const char *k, uint8_t v)
{
    (void)n; (void)k; (void)v;
    return ESP_OK;
}
esp_err_t nvs_set_u32(nvs_handle_t n, const char *k, uint32_t v)
{
    (void)n; (void)k; (void)v;
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t n)
{
    (void)n;
    return ESP_OK;
}
void nvs_close(nvs_handle_t n)
{
    (void)n;
}
bool muse_clock_local(struct tm *out)
{
    (void)out;
    return false;   /* clock never set: the basket must not roll over */
}

/* The latest reply's tile, as the real build registers it: column 0. */
void muse_latest_reply_build(lv_obj_t *tv, muse_latest_reply_font_t font_for)
{
    (void)font_for;
    lv_tileview_add_tile(tv, 0, 0, LV_DIR_RIGHT);
}
static const lv_font_t *caption_font_for(const char *text)
{
    (void)text;
    return NULL;
}
static void tile_changed_cb(lv_event_t *e)
{
    (void)e;
}
static void on_volume_swipe(lv_event_t *e)
{
    (void)e;
}

/* Link-time stand-ins for what the page's tick calls (the tick never
 * runs here; the build only needs the symbols to exist). */
void muse_ble_status(muse_ble_status_t *out)
{
    memset(out, 0, sizeof(*out));
}
bool muse_link_token_stored(void)
{
    return true;
}
bool muse_passcode_ui_locked_face(void)
{
    return false;
}
int dadchat_replay_count(void)
{
    return 0;
}
void dadchat_replay_request_latest(void)
{
}
void dadchat_replay_request_older(void)
{
}
const lv_font_t *muse_lang_label_font(const char *text, const lv_font_t *plain)
{
    (void)text;
    return plain;
}
const muse_type_t *muse_type(int s)
{
    (void)s;
    static muse_type_t t;
    return &t;
}

/* The production pager + face-name code, extracted verbatim from
 * muse_ui.c by the test (muse_ui_pages_t, muse_ui_pages,
 * muse_ui_face_name, build_pager). */
#include "dadchat_page_device.inc"

int main(void)
{
#if MUSE_HOME_UI
    /* A home build's init sets s_home for a full-layout touch panel. */
    s_home = true;
#endif
    muse_ui_pages_t pg;
    muse_ui_pages(&pg);

    /* The layout this profile builds: the Dad Chat page and the
     * Pomodoro page (1.3.6) exist on every profile, and the dots
     * count them. */
#if CONFIG_MUSE_LATEST_REPLY
#if MUSE_HOME_UI
    assert(pg.status == 1 && pg.face == 2 && pg.dadchat == 3 && pg.pomodoro == 4 && pg.settings == 5 && pg.ndots == 6);
#else
    assert(pg.status == -1 && pg.face == 1 && pg.dadchat == 2 && pg.pomodoro == 3 && pg.settings == 4 && pg.ndots == 5);
#endif
#else
#if MUSE_HOME_UI
    assert(pg.status == 0 && pg.face == 1 && pg.dadchat == 2 && pg.pomodoro == 3 && pg.settings == 4 && pg.ndots == 5);
#else
    assert(pg.status == -1 && pg.face == 0 && pg.dadchat == 1 && pg.pomodoro == 2 && pg.settings == 3 && pg.ndots == 4);
#endif
#endif
    assert(pg.dadchat >= 0);
    assert(pg.pomodoro == pg.dadchat + 1);

    /* The real pager, run: the page tile must be registered, at the
     * column the layout says, and the recorded columns in build
     * order must be exactly the layout. */
    lv_obj_t *scr = (lv_obj_t *)(uintptr_t)0x100;
    lv_obj_t *face = NULL;
    build_pager(scr, &face);
    assert(face != NULL && face == s_face);
    lv_obj_t *page = muse_dadchat_page_tile();
    assert(page != NULL);
    int page_col = -1;
    for (int i = 0; i < tile_count; i++) {
        if (tile_records[i] == page) {
            page_col = tile_cols[i];
        }
    }
    assert(page_col == pg.dadchat);
    /* The Pomodoro page (1.3.6): registered likewise, one column
     * right of the chatroom, idle until a kid picks a length, and
     * its tick runs clean on the device profile. */
    lv_obj_t *pomo = muse_pomodoro_page_tile();
    assert(pomo != NULL);
    int pomo_col = -1;
    for (int i = 0; i < tile_count; i++) {
        if (tile_records[i] == pomo) {
            pomo_col = tile_cols[i];
        }
    }
    assert(pomo_col == pg.pomodoro);
    assert(!muse_pomodoro_page_active());
    muse_pomodoro_page_tick();
    assert(tile_count == pg.ndots);
    int expect[6];
    int n = 0;
    if (pg.latest >= 0) {
        expect[n++] = pg.latest;
    }
    if (pg.status >= 0) {
        expect[n++] = pg.status;
    }
    expect[n++] = pg.face;
    expect[n++] = pg.dadchat;
    expect[n++] = pg.pomodoro;
    expect[n++] = pg.settings;
    assert(n == pg.ndots);
    for (int i = 0; i < n; i++) {
        assert(tile_cols[i] == expect[i]);
    }

    /* The face name line: the kid's name and the date, the name
     * alone until the clock is set, the diagnostic state when the
     * kid is unknown. */
    char name[48];
    muse_ui_face_name(name, sizeof(name), DADCHAT_ROOM_YOUBANG, "homelink-424b98", true, "Fri Dec 4");
    assert(strcmp(name, "Youbang - Fri Dec 4") == 0);
    muse_ui_face_name(name, sizeof(name), DADCHAT_ROOM_YOUBANG, "homelink-424b98", false, "");
    assert(strcmp(name, "Youbang") == 0);
    muse_ui_face_name(name, sizeof(name), DADCHAT_ROOM_YOUSHI, "homelink-424280", true, "Fri Dec 4");
    assert(strcmp(name, "Youshi - Fri Dec 4") == 0);
    muse_ui_face_name(name, sizeof(name), DADCHAT_ROOM_NONE, "homelink-424b98", true, "Fri Dec 4");
    assert(strcmp(name, "未認出 - 424b98") == 0);
    muse_ui_face_name(name, sizeof(name), DADCHAT_ROOM_NONE, "", false, "");
    assert(strcmp(name, "未認出") == 0);

    printf("dadchat-page-device: ok home=%d latest=%d ndots=%d dadchat_col=%d pomodoro_col=%d\n",
           MUSE_HOME_UI, CONFIG_MUSE_LATEST_REPLY, pg.ndots, page_col, pomo_col);
    return 0;
}
