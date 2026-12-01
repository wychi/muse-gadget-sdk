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
import unittest
from pathlib import Path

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
                 "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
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
        self.assertIn("dadchat_room_self_from_ble_tail(ble.name)", voice)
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
