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

#include "muse_dadchat_room.h"

static dadchat_room_t s_room = DADCHAT_ROOM_DEFAULT;

dadchat_room_t dadchat_room_get(void)
{
    return s_room;
}

bool dadchat_room_select(dadchat_room_t room, dadchat_room_t self)
{
    if (!dadchat_room_selectable(room, self)) {
        s_room = DADCHAT_ROOM_DEFAULT;
        return false;
    }
    s_room = room;
    return true;
}

void dadchat_room_reset(void)
{
    s_room = DADCHAT_ROOM_DEFAULT;
}
