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

/* Pomodoro core (1.3.6): growth stages, ripeness, the basket and its
 * day rollover, packed for NVS. Pure C, no hardware. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "muse_pomodoro_core.h"

int main(void)
{
    /* Stages: the mock's thresholds, red only at the full session. */
    assert(pomodoro_stage_for(0.0f) == POMODORO_STAGE_SEED);
    assert(pomodoro_stage_for(0.19f) == POMODORO_STAGE_SEED);
    assert(pomodoro_stage_for(0.20f) == POMODORO_STAGE_SPROUT);
    assert(pomodoro_stage_for(0.44f) == POMODORO_STAGE_SPROUT);
    assert(pomodoro_stage_for(0.45f) == POMODORO_STAGE_LEAVES);
    assert(pomodoro_stage_for(0.69f) == POMODORO_STAGE_LEAVES);
    assert(pomodoro_stage_for(0.70f) == POMODORO_STAGE_GREEN);
    assert(pomodoro_stage_for(0.91f) == POMODORO_STAGE_GREEN);
    assert(pomodoro_stage_for(0.92f) == POMODORO_STAGE_RIPENING);
    assert(pomodoro_stage_for(0.99f) == POMODORO_STAGE_RIPENING);
    assert(pomodoro_stage_for(1.0f) == POMODORO_STAGE_RED);
    assert(pomodoro_stage_for(-1.0f) == POMODORO_STAGE_SEED);
    assert(pomodoro_stage_for(2.0f) == POMODORO_STAGE_RED);

    /* Ripeness: finished is red; early is half-red once the fruit
     * formed, green before — never nothing. */
    assert(pomodoro_ripeness_for(1.0f, true) == POMODORO_RIPE_RED);
    assert(pomodoro_ripeness_for(0.5f, true) == POMODORO_RIPE_RED);
    assert(pomodoro_ripeness_for(0.85f, false) == POMODORO_RIPE_HALF);
    assert(pomodoro_ripeness_for(0.70f, false) == POMODORO_RIPE_HALF);
    assert(pomodoro_ripeness_for(0.69f, false) == POMODORO_RIPE_GREEN);
    assert(pomodoro_ripeness_for(0.0f, false) == POMODORO_RIPE_GREEN);

    /* Fractions clamp; a broken total reads complete, never NaN. */
    assert(pomodoro_fraction(0, 1000) == 0.0f);
    assert(pomodoro_fraction(500, 1000) == 0.5f);
    assert(pomodoro_fraction(1500, 1000) == 1.0f);
    assert(pomodoro_fraction(-5, 1000) == 0.0f);
    assert(pomodoro_fraction(5, 0) == 1.0f);

    /* Day keys compare; 0 means the clock is unknown. */
    assert(pomodoro_day_key(2026, 349) == 2026349);
    assert(pomodoro_day_key(2026, 349) < pomodoro_day_key(2026, 350));
    assert(pomodoro_day_key(2026, 364) < pomodoro_day_key(2027, 0));
    assert(pomodoro_day_key(0, 10) == 0);
    assert(pomodoro_day_key(2026, -1) == 0);
    assert(pomodoro_day_key(2026, 366) == 0);

    /* The basket: harvest order kept, row capped, total honest. */
    pomodoro_basket_t b;
    memset(&b, 0, sizeof(b));
    pomodoro_basket_add(&b, POMODORO_RIPE_RED);
    pomodoro_basket_add(&b, POMODORO_RIPE_HALF);
    pomodoro_basket_add(&b, POMODORO_RIPE_GREEN);
    assert(b.count == 3 && b.total == 3);
    assert(b.entries[0] == POMODORO_RIPE_RED);
    assert(b.entries[1] == POMODORO_RIPE_HALF);
    assert(b.entries[2] == POMODORO_RIPE_GREEN);
    for (int i = 0; i < 20; i++) {
        pomodoro_basket_add(&b, POMODORO_RIPE_RED);
    }
    assert(b.count == POMODORO_BASKET_MAX);
    assert(b.total == 23);

    /* Pack/unpack round-trips the row; a bogus count clamps. */
    pomodoro_basket_t c;
    memset(&c, 0, sizeof(c));
    pomodoro_basket_add(&c, POMODORO_RIPE_GREEN);
    pomodoro_basket_add(&c, POMODORO_RIPE_RED);
    pomodoro_basket_add(&c, POMODORO_RIPE_HALF);
    uint32_t packed = pomodoro_basket_pack(&c);
    pomodoro_basket_t d;
    memset(&d, 0, sizeof(d));
    pomodoro_basket_unpack(&d, packed, c.count);
    assert(d.count == 3 && d.total == 3);
    assert(memcmp(c.entries, d.entries, 3) == 0);
    pomodoro_basket_unpack(&d, packed, 99);
    assert(d.count == POMODORO_BASKET_MAX);
    pomodoro_basket_unpack(&d, packed, -3);
    assert(d.count == 0);

    /* Rollover: same day keeps, unknown clock keeps, a dated basket
     * from another day empties, an undated basket adopts today and
     * keeps its tomatoes. */
    pomodoro_basket_t e;
    memset(&e, 0, sizeof(e));
    e.day = pomodoro_day_key(2026, 349);
    pomodoro_basket_add(&e, POMODORO_RIPE_RED);
    assert(!pomodoro_basket_rollover(&e, pomodoro_day_key(2026, 349)));
    assert(e.total == 1);
    assert(!pomodoro_basket_rollover(&e, 0));
    assert(e.total == 1 && e.day == pomodoro_day_key(2026, 349));
    assert(pomodoro_basket_rollover(&e, pomodoro_day_key(2026, 350)));
    assert(e.total == 0 && e.count == 0 && e.day == pomodoro_day_key(2026, 350));

    pomodoro_basket_t f;
    memset(&f, 0, sizeof(f));
    pomodoro_basket_add(&f, POMODORO_RIPE_HALF);   /* harvested before the clock arrived */
    assert(pomodoro_basket_rollover(&f, pomodoro_day_key(2026, 350)));
    assert(f.total == 1 && f.count == 1 && f.day == pomodoro_day_key(2026, 350));
    assert(!pomodoro_basket_rollover(&f, pomodoro_day_key(2026, 350)));

    printf("ok\n");
    return 0;
}
