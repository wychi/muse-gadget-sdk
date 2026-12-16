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

"""Dad Chat replay (Family Radio Phase 2, design §08): received family
voice notes are stored on-device (last 20) and replayed from one big
button — no re-send, no heard-status change, no connection needed.
The index rules are pure C and checked byte for byte here; the
LittleFS I/O and the playback task live in main/dadchat_replay.c."""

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
MAIN = ROOT / "main"
MUSE = ROOT / "components/muse"


class DadchatReplay(unittest.TestCase):
    def test_replay_core(self):
        # The core compiles standalone (no IDF) and its harness
        # checks the family-voice path rule, the basename split,
        # the 20-entry / 2 MB rotation and the index round-trip.
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "dadchat_replay"
            env = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0:abort_on_error=1",
                   "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1"}
            built = subprocess.run(
                [*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-g",
                 *sanitizer_flags(),
                 "-I", str(MAIN),
                 str(ROOT / "tests/dadchat_replay_harness.c"),
                 str(MAIN / "dadchat_replay_core.c"), "-o", str(binary)],
                capture_output=True, text=True, env=env)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            ran = subprocess.run([str(binary)], capture_output=True, text=True, env=env)
            self.assertEqual(ran.returncode, 0, ran.stdout + ran.stderr)
            self.assertEqual(ran.stdout.strip(), "ok")

    def test_replay_is_wired_into_playback(self):
        # A pushed family voice note is stored before it plays (the
        # store call sits in audio.play_file's fetched callback, ahead
        # of the decode), and the chatroom page (1.3.4, not the standby
        # face — the pills left it) offers one replay button whose tap
        # replays the newest and whose long press steps to an older
        # one.
        app = (MAIN / "app.c").read_text()
        self.assertIn("dadchat_replay_store(", app)
        page = (MUSE / "muse_dadchat_page.c").read_text()
        self.assertIn("dadchat_replay_request_latest()", page)
        self.assertIn("dadchat_replay_request_older()", page)
        self.assertIn("dadchat_replay_count()", page)
        home = (MUSE / "muse_home.c").read_text()
        self.assertNotIn("dadchat_replay_request_latest()", home)
        self.assertNotIn("dadchat_replay_request_older()", home)
        voice_h = (MUSE / "muse_voice.h").read_text()
        self.assertIn("void dadchat_replay_request_latest(void);", voice_h)
        self.assertIn("void dadchat_replay_request_older(void);", voice_h)
        self.assertIn("int dadchat_replay_count(void);", voice_h)
        replay = (MAIN / "dadchat_replay.c").read_text()
        self.assertIn("muse_voice_request_mp3_play", replay)
        self.assertIn("muse_hatch_mp3_decode", replay)
        # The replay module is a real firmware source, gated on the
        # MUSE_DADCHAT_REPLAY config (default off) so a board that
        # doesn't want the store doesn't pay for it.
        cmake = (ROOT / "main/CMakeLists.txt").read_text()
        self.assertIn('"dadchat_replay.c" "dadchat_replay_core.c"', cmake)
        self.assertIn("CONFIG_MUSE_DADCHAT_REPLAY", cmake)
        # Its store lives on the "files" LittleFS partition, whose mount
        # (avatar_files.c) the s3 profile otherwise never builds, and
        # whose component the main target links (same pattern as the
        # avatar-sync block).
        self.assertIn('"avatar_files.c"', cmake)
        self.assertIn("joltwallet__littlefs", cmake)
        # The config itself: a user-settable bool (a promptless
        # derived value cannot be set from a defaults override — the
        # AVATAR_DEPS trap) that also pulls in the littlefs component.
        kconfig = (MUSE / "Kconfig").read_text()
        self.assertIn("config MUSE_DADCHAT_REPLAY", kconfig)
        self.assertIn('"Dad Chat replay store (LittleFS)"', kconfig)
        self.assertIn("config MUSE_DADCHAT_REPLAY_DEPS", kconfig)
        yml = (MUSE / "idf_component.yml").read_text()
        # `matches` is OR (a second `rules` entry would be AND and
        # would need the avatar sync on too).
        littlefs = yml.split("joltwallet/littlefs:")[1].split("  espressif/")[0]
        self.assertIn("matches:", littlefs)
        self.assertIn('$CONFIG{MUSE_DADCHAT_REPLAY_DEPS} == "y"', littlefs)
        # The call sites are gated on the same config, so a build
        # with the replay off still links. (1.3.4: the replay button
        # lives on the chatroom page, not the home — its gate moved
        # with it.)
        self.assertIn("#if CONFIG_MUSE_DADCHAT_REPLAY", app)
        self.assertIn("#if CONFIG_MUSE_DADCHAT_REPLAY", page)
        self.assertNotIn("#if CONFIG_MUSE_DADCHAT_REPLAY", home)


if __name__ == "__main__":
    unittest.main()
