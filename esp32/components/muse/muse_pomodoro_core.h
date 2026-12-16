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
 * Pomodoro homework timer (1.3.6): the pure logic — growth stages
 * from the elapsed fraction, and today's basket of harvested
 * tomatoes. No LVGL, no NVS, no clock: the page (muse_pomodoro_page.c)
 * feeds it fractions and day keys, so the host tests can pin the
 * rules without hardware.
 *
 * The design (approved mock, 2026-12-15): no numeric countdown. The
 * tomato grows seed -> sprout -> leaves -> green -> ripening -> red
 * as focus time passes; finishing harvests a red tomato into today's
 * basket. Ending early is not punished: the tomato still goes in the
 * basket, half-red or green by how far it got. The basket resets on
 * a new day.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    POMODORO_STAGE_SEED = 0,   /* just planted */
    POMODORO_STAGE_SPROUT,     /* sprouted */
    POMODORO_STAGE_LEAVES,     /* leaves out */
    POMODORO_STAGE_GREEN,      /* a green tomato */
    POMODORO_STAGE_RIPENING,   /* turning red, almost there */
    POMODORO_STAGE_RED,        /* ripe: harvest */
    POMODORO_STAGE_COUNT,
} pomodoro_stage_t;

/* The stage at an elapsed fraction (0..1, clamped). Thresholds are
 * the mock's: sprout at 20%, leaves 45%, green tomato 70%, ripening
 * 92%, red only at the full session. */
pomodoro_stage_t pomodoro_stage_for(float frac);

/* How a harvested tomato looks in the basket. A finished session is
 * red; an early end is half-red once the fruit had formed (70%+),
 * green before that. */
typedef enum {
    POMODORO_RIPE_GREEN = 0,
    POMODORO_RIPE_HALF,
    POMODORO_RIPE_RED,
} pomodoro_ripeness_t;

pomodoro_ripeness_t pomodoro_ripeness_for(float frac, bool finished);

/* Elapsed fraction of a session, clamped to 0..1. A non-positive
 * total reads as complete (never divide by zero on a kid's screen). */
float pomodoro_fraction(int64_t elapsed_ms, int64_t total_ms);

/* Today's basket, in harvest order. The row on screen shows at most
 * POMODORO_BASKET_MAX tomatoes; a day with more harvests than that
 * keeps counting in `total` even though the row is full. */
#define POMODORO_BASKET_MAX 16

typedef struct {
    int32_t day;                                  /* pomodoro_day_key, 0 = never dated */
    uint8_t count;                                /* entries[] in use, <= POMODORO_BASKET_MAX */
    uint16_t total;                               /* every harvest today, row or not */
    uint8_t entries[POMODORO_BASKET_MAX];         /* pomodoro_ripeness_t, harvest order */
} pomodoro_basket_t;

/* A comparable day key from a broken-down local date (year is the
 * full year, yday 0..365). 0 is reserved for "clock unknown". */
int32_t pomodoro_day_key(int year, int yday);

/* A new day empties the basket. `today` 0 (clock not set yet) never
 * clears anything: the basket keeps its tomatoes until the gadget
 * knows what day it is. Returns true when the basket changed (the
 * caller persists then). */
bool pomodoro_basket_rollover(pomodoro_basket_t *basket, int32_t today);

/* One harvest into the basket. */
void pomodoro_basket_add(pomodoro_basket_t *basket, pomodoro_ripeness_t ripeness);

/* The basket packed for NVS: 2 bits per entry. Unpack trusts the
 * count it is handed (clamped to the row), never the bits. */
uint32_t pomodoro_basket_pack(const pomodoro_basket_t *basket);
void pomodoro_basket_unpack(pomodoro_basket_t *basket, uint32_t packed, int count);

#ifdef __cplusplus
}
#endif
