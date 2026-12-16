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
 * Pomodoro homework timer (1.3.6): the pure logic. See
 * muse_pomodoro_core.h for the design; the page that draws it is
 * muse_pomodoro_page.c.
 */

#include "muse_pomodoro_core.h"

#include <string.h>

pomodoro_stage_t pomodoro_stage_for(float frac)
{
    if (frac >= 1.0f) return POMODORO_STAGE_RED;
    if (frac >= 0.92f) return POMODORO_STAGE_RIPENING;
    if (frac >= 0.70f) return POMODORO_STAGE_GREEN;
    if (frac >= 0.45f) return POMODORO_STAGE_LEAVES;
    if (frac >= 0.20f) return POMODORO_STAGE_SPROUT;
    return POMODORO_STAGE_SEED;
}

pomodoro_ripeness_t pomodoro_ripeness_for(float frac, bool finished)
{
    if (finished || frac >= 1.0f) return POMODORO_RIPE_RED;
    if (frac >= 0.70f) return POMODORO_RIPE_HALF;
    return POMODORO_RIPE_GREEN;
}

float pomodoro_fraction(int64_t elapsed_ms, int64_t total_ms)
{
    if (total_ms <= 0) return 1.0f;
    if (elapsed_ms <= 0) return 0.0f;
    if (elapsed_ms >= total_ms) return 1.0f;
    return (float)elapsed_ms / (float)total_ms;
}

int32_t pomodoro_day_key(int year, int yday)
{
    if (year <= 0 || yday < 0 || yday > 365) return 0;
    return (int32_t)year * 1000 + yday;
}

bool pomodoro_basket_rollover(pomodoro_basket_t *basket, int32_t today)
{
    if (!basket || today <= 0 || basket->day == today) return false;
    /* A basket that was never dated (day 0) adopts today and keeps
     * its tomatoes: they were harvested before the clock arrived,
     * which is not a reason to throw them away. A dated basket from
     * another day starts empty. */
    bool keep = basket->day == 0;
    basket->day = today;
    if (keep) return true;
    basket->count = 0;
    basket->total = 0;
    memset(basket->entries, 0, sizeof(basket->entries));
    return true;
}

void pomodoro_basket_add(pomodoro_basket_t *basket, pomodoro_ripeness_t ripeness)
{
    if (!basket) return;
    if (basket->total < UINT16_MAX) basket->total++;
    if (basket->count < POMODORO_BASKET_MAX) {
        basket->entries[basket->count++] = (uint8_t)ripeness;
    }
}

uint32_t pomodoro_basket_pack(const pomodoro_basket_t *basket)
{
    uint32_t packed = 0;
    if (!basket) return 0;
    int n = basket->count < POMODORO_BASKET_MAX ? basket->count : POMODORO_BASKET_MAX;
    for (int i = 0; i < n; i++) {
        packed |= (uint32_t)(basket->entries[i] & 3u) << (2 * i);
    }
    return packed;
}

void pomodoro_basket_unpack(pomodoro_basket_t *basket, uint32_t packed, int count)
{
    if (!basket) return;
    if (count < 0) count = 0;
    if (count > POMODORO_BASKET_MAX) count = POMODORO_BASKET_MAX;
    basket->count = (uint8_t)count;
    if (basket->total < count) basket->total = (uint16_t)count;
    for (int i = 0; i < POMODORO_BASKET_MAX; i++) {
        uint8_t v = (uint8_t)((packed >> (2 * i)) & 3u);
        basket->entries[i] = v > POMODORO_RIPE_RED ? POMODORO_RIPE_GREEN : v;
    }
}
