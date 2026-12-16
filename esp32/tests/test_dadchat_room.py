# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License, distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Dad Chat room selection (Family Radio Phase 2): the kid picks who to
talk to on the standby face before speaking. The room rules are pure C
and checked byte for byte here; the RAM-only selection lives in
muse_dadchat_room.c and the voice task snapshots it when a note starts."""

import os
import shlex
import subprocess
import tempfile
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # its helpers, also when run from esp32/ as tests.<module>
from host_sanitizers import sanitizer_flags  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
MUSE = ROOT / "components/muse"


class DadchatRoom(unittest.TestCase):
    def test_room_core(self):
        # The core compiles standalone (no IDF) and its harness
        # checks the tokens, pill labels, colours, selectability
        # and the BLE-tail identity rule.
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "dadchat_room"
            env = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0:abort_on_error=1",
                   "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1"}
            built = subprocess.run(
                [*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-g",
                 *sanitizer_flags(),
                 "-I", str(MUSE),
                 str(ROOT / "tests/dadchat_room_harness.c"),
                 str(MUSE / "muse_dadchat_room_core.c"), "-o", str(binary)],
                capture_output=True, text=True, env=env)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            ran = subprocess.run([str(binary)], capture_output=True, text=True, env=env)
            self.assertEqual(ran.returncode, 0, ran.stdout + ran.stderr)
            self.assertEqual(ran.stdout.strip(), "ok")

    def test_room_is_wired_into_the_voice_path(self):
        # The voice task snapshots the picked room when a note starts
        # (a hands-free turn is always a private Yo-yo turn), the live
        # turn only goes up in Yo-yo mode, and every wake resets the
        # pick to the group. A gadget that isn't one of the kids' has
        # no face to pick from, so it always talks to Yo-yo — the
        # pre-room behaviour is kept for every other board.
        voice = (MUSE / "muse_voice.c").read_text()
        self.assertIn("dadchat_room_get()", voice)
        self.assertIn("DADCHAT_ROOM_YOYO", voice)
        self.assertIn("dadchat_room_self(ble.name)", voice)
        self.assertIn("self == DADCHAT_ROOM_NONE ? DADCHAT_ROOM_YOYO : dadchat_room_get()", voice)
        room_h = (MUSE / "muse_dadchat_room.h").read_text()
        self.assertIn("dadchat_room_t dadchat_room_get(void);", room_h)
        self.assertIn("bool dadchat_room_select(dadchat_room_t room, dadchat_room_t self);", room_h)
        self.assertIn("void dadchat_room_reset(void);", room_h)
        wake = (MUSE / "muse_input.c").read_text()
        self.assertIn("dadchat_room_reset();", wake)
        # The room module is a real firmware source, not just a test
        # fixture: the Muse component builds it.
        cmake = (ROOT / "components/muse/CMakeLists.txt").read_text()
        self.assertIn('"muse_dadchat_room.c"', cmake)
        self.assertIn('"muse_dadchat_room_core.c"', cmake)

    def test_self_comes_from_the_node_id(self):
        # 1.3.3: the kid comes from the node id first (the identity the
        # backend already knows), the BLE tail only as a fallback — the
        # 1.3.2 BLE-only rule never mapped on either shipped gadget.
        # The standby name (home) and the chatroom page (1.3.4) must use
        # the one helper, and main must feed it the node id once identity
        # is known (and again if a setup commit changes it).
        core_h = (MUSE / "muse_dadchat_room_core.h").read_text()
        self.assertIn("dadchat_room_t dadchat_room_self_from_node_id(const char *node_id);", core_h)
        self.assertIn("void dadchat_room_set_self_node_id(const char *node_id);", core_h)
        self.assertIn("const char *dadchat_room_self_node_id(void);", core_h)
        self.assertIn("bool dadchat_room_page_visible(dadchat_room_t room, dadchat_room_t self);", core_h)
        self.assertIn("dadchat_room_t dadchat_room_self(const char *ble_name);", core_h)
        self.assertIn("const char *dadchat_room_person_name(dadchat_room_t room);", core_h)
        home = (MUSE / "muse_home.c").read_text()
        self.assertIn("dadchat_room_self(st->name)", home)
        self.assertIn("dadchat_room_person_name(dadchat_room_self(st->name))", home)
        self.assertNotIn("dadchat_room_self_from_ble_tail", home)
        self.assertNotIn("dadchat_display_name", home)
        # 1.3.4: the picker left the home — the pills, the shrink and
        # the home's replay button are gone, and the page module owns
        # the identity call now.
        self.assertNotIn("s_pills", home)
        self.assertNotIn("s_replay", home)
        self.assertNotIn("muse_home_geom_dadchat", home)
        page = (MUSE / "muse_dadchat_page.c").read_text()
        self.assertIn("dadchat_room_self(bs.name)", page)
        self.assertIn("dadchat_room_page_visible(room, self)", page)
        self.assertIn("dadchat_room_self_node_id()", page)
        ui = (MUSE / "muse_ui.c").read_text()
        self.assertNotIn("dadchat_room_self(bs.name)", ui)
        self.assertNotIn("muse_home_geom_dadchat", ui)
        glue = (ROOT / "main/muse_glue.c").read_text()
        self.assertIn("dadchat_room_set_self_node_id(identity_node_id());", glue)
        self.assertIn('"link.dadchat", "room core: node_id=%s ble=%s self=%s"', glue)
        app = (ROOT / "main/app.c").read_text()
        self.assertEqual(app.count("dadchat_room_set_self_node_id(identity_node_id());"), 2)

    def test_dadchat_page_135(self):
        # 1.3.5: the room picker lives on its own swipe page between the
        # face and Settings — not on the Main screen — and the page is
        # registered UNCONDITIONALLY: 1.3.4 built it only inside
        # `if (s_home)`, and s_home is false on the s3 Wi-Fi profile, so
        # the page never existed there. One layout owner (muse_ui_pages)
        # and one pager (build_pager) replace the hardcoded columns; the
        # page shows all five rooms when the kid is unknown (fail open),
        # hides only the kid's own room, gates replay on a stored note,
        # and prints the resolved identity on a diagnostic line plus the
        # gate values to the serial log on change. The behaviour is
        # pinned by tests/test_dadchat_page_device.py, which runs the
        # pager with the device profile (MUSE_HOME_UI=0).
        cmake = (ROOT / "components/muse/CMakeLists.txt").read_text()
        self.assertIn('"muse_dadchat_page.c"', cmake)
        ui = (MUSE / "muse_ui.c").read_text()
        self.assertIn("muse_dadchat_page_build(s_tv, pg.dadchat);", ui)
        self.assertEqual(ui.count("muse_dadchat_page_build("), 1)  # one call, every profile
        self.assertNotIn("muse_dadchat_page_build(s_tv, 3);", ui)  # 1.3.4's hardcoded columns
        self.assertNotIn("muse_dadchat_page_build(s_tv, 2);", ui)
        self.assertIn("muse_ui_pages(&pg);", ui)
        self.assertIn("latest + (s_home ? 5 : 4)", ui)  # dots: latest + home's 5 / face path's 4 (Pomodoro page added 1.3.6)
        self.assertIn("muse_dadchat_page_tick();", ui)
        self.assertIn("muse_dadchat_page_tile()", ui)
        page = (MUSE / "muse_dadchat_page.c").read_text()
        self.assertIn("dadchat_room_pill_label(room)", page)
        self.assertIn("dadchat_replay_count()", page)
        self.assertIn("dadchat_replay_request_latest()", page)
        self.assertIn("dadchat_replay_request_older()", page)
        self.assertIn("未認出", page)
        self.assertIn('"dadchat", "page: self=%s node=%s ble=%s token=%d locked=%d room=%s replay=%d"', page)
        home_h = (MUSE / "muse_home.h").read_text()
        self.assertNotIn("muse_home_geom_dadchat", home_h)

    def test_upload_carries_the_room(self):
        # The upload filename carries the room tag, so the relay can
        # label the note instead of defaulting everything to the group.
        core = (ROOT / "main/dadchat_upload_core.h").read_text()
        self.assertIn("dadchat_room_t room", core)
        upload = (ROOT / "main/dadchat_upload.c").read_text()
        self.assertIn("dadchat_upload_submit", upload)
        voice_h = (MUSE / "muse_voice.h").read_text()
        self.assertIn("void dadchat_upload_submit(int16_t *pcm, size_t frames, dadchat_room_t room);", voice_h)


if __name__ == "__main__":
    unittest.main()
