# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Dad Chat screen differentiation: the standby screen shows the
kid's name as text on the date line (B98 -> Youbang, 424280 ->
Youshi), so the two gadgets tell apart at a glance. The name comes
from the node id first (the BLE name's tail is only a fallback), so
it needs no per-device build, no NVS setting, and survives
reboots and OTA. Text, not a drawn image, so it never touches the
DMA allocation the draw path trips on."""

import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HOME = ROOT / "components/muse/muse_home.c"


class DadchatName(unittest.TestCase):
    def test_name_comes_from_the_device_identity(self):
        home = HOME.read_text()
        # The name comes from dadchat_room_self() (node id first, BLE
        # tail fallback) — one .bin for both gadgets — via the core's
        # person-name helper, not a second tail matcher in the home.
        self.assertIn("const char *kid = dadchat_room_person_name(dadchat_room_self(st->name));", home)
        self.assertNotIn("dadchat_display_name", home)
        core = (ROOT / "components/muse/muse_dadchat_room_core.c").read_text()
        self.assertIn('if (room == DADCHAT_ROOM_YOUBANG) return "Youbang";', core)
        self.assertIn('if (room == DADCHAT_ROOM_YOUSHI) return "Youshi";', core)

    def test_name_shows_on_the_date_line_when_set_up(self):
        home = HOME.read_text()
        tick = home[home.index("void muse_home_tick("):]
        # The name is prefixed to the date line (not a second label,
        # which would overlap the date), and shows alone until the
        # clock is set.
        self.assertIn('snprintf(named, sizeof(named), "%s%s%s", kid, date[0] ? " - " : "", date);', tick)
        self.assertIn("const char *kid = dadchat_room_person_name(dadchat_room_self(st->name));", tick)
        # The separator is ASCII (a hyphen): the date font's glyphs
        # are the safe set, not the middle dot.
        self.assertNotIn('" · "', tick)

    def test_unmapped_devices_keep_the_plain_date(self):
        # An unmapped device gets "" for a name, so the date line
        # stays plain (the "" now lives in the core's person-name
        # helper, not in a matcher in the home).
        core = (ROOT / "components/muse/muse_dadchat_room_core.c").read_text()
        self.assertIn('return "";', core)
        home = HOME.read_text()
        tick = home[home.index("void muse_home_tick("):]
        self.assertIn("if (kid[0]) {", tick)


if __name__ == "__main__":
    unittest.main()
