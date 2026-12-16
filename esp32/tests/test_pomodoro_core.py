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

"""Pomodoro homework timer (1.3.6): the growth/basket rules are pure C
and checked here; the page itself is registered on every profile,
which tests/test_dadchat_page_device.py pins with the device profile
(MUSE_HOME_UI=0) — the 1.3.5 lesson, applied to the new page."""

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


class PomodoroCore(unittest.TestCase):
    def test_pomodoro_core(self):
        # The core compiles standalone (no IDF) and its harness checks
        # the stage thresholds, early-end ripeness, the basket cap
        # and order, NVS packing, and day rollover (including the
        # clock-not-set-yet case).
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "pomodoro_core"
            env = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0:abort_on_error=1",
                   "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1"}
            built = subprocess.run(
                [*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-g",
                 *sanitizer_flags(),
                 "-I", str(MUSE),
                 str(ROOT / "tests/pomodoro_core_harness.c"),
                 str(MUSE / "muse_pomodoro_core.c"), "-o", str(binary)],
                capture_output=True, text=True, env=env)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            ran = subprocess.run([str(binary)], capture_output=True, text=True, env=env)
            self.assertEqual(ran.returncode, 0, ran.stdout + ran.stderr)
            self.assertEqual(ran.stdout.strip(), "ok")

    def test_pomodoro_page_is_wired_unconditionally(self):
        # One build call, at the layout's column, on every profile —
        # never inside `if (s_home)`. The tick runs from the UI tick,
        # and a running session is exempt from the 30 s idle close.
        cmake = (ROOT / "components/muse/CMakeLists.txt").read_text()
        self.assertIn('"muse_pomodoro_core.c"', cmake)
        self.assertIn('"muse_pomodoro_page.c"', cmake)
        ui = (MUSE / "muse_ui.c").read_text()
        self.assertIn("muse_pomodoro_page_build(s_tv, pg.pomodoro);", ui)
        self.assertEqual(ui.count("muse_pomodoro_page_build("), 1)
        self.assertIn("muse_pomodoro_page_tick();", ui)
        self.assertIn("muse_pomodoro_page_active()", ui)
        page = (MUSE / "muse_pomodoro_page.c").read_text()
        self.assertIn('"pomodoro", "start min=%d"', page)
        self.assertIn('"pomodoro", "done basket=%d"', page)
        self.assertIn('"pomodoro", "early frac=%.2f basket=%d"', page)
