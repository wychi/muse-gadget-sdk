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

"""Dad Chat delivery contract (source-level, no board needed).

After a voice note goes out, the gadget must stay reachable for the reply:
the Wi-Fi nap waits out a 30-minute reply window, and the window starts
whenever a note is actually fed -- the live path (finish_note) and the
saved-note path (send_held). The walkie-talkie probe stays bench-only: the
s3 release profile must not enable it, so a release image can never carry
the probe's continuous BLE scan or its caption.
"""

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MUSE = ROOT / "components" / "muse"
VOICE_C = MUSE / "muse_voice.c"
INPUT_C = MUSE / "muse_input.c"
PROBE_C = MUSE / "walkie_probe.c"
# Release profile overlays for the s3 board (board.sh build s3).
PROFILE_DEFAULTS = [
    ROOT / "sdkconfig.defaults",
    ROOT / "devices" / "sdkconfig.muse",
    ROOT / "devices" / "sdkconfig.muse-waveshare-s3-175c",
]


class DadchatWindowTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.voice = VOICE_C.read_text(encoding="utf-8")
        cls.input = INPUT_C.read_text(encoding="utf-8")

    def test_reply_window_is_30_minutes(self):
        m = re.search(r"#define REPLY_WINDOW_US \(30LL \* 60 \* 1000000\)", self.voice)
        self.assertIsNotNone(m, "the reply window must be 30 minutes")

    def test_window_starts_when_a_live_note_is_fed(self):
        # finish_note(): the fed branch hands the reply wait to hatch_reply.
        m = re.search(
            r"if \(fed\) \{\n\s*muse_voice_note_sent\(\);.*?\n\s*interrupted = hatch_reply",
            self.voice, re.DOTALL)
        self.assertIsNotNone(m, "finish_note must open the window when the note is fed")

    def test_window_starts_when_a_saved_note_is_sent(self):
        # send_held(): the delivered branch drops the note after it went out.
        m = re.search(
            r"if \(delivered \|\| interrupted\) \{\n\s*muse_voice_note_sent\(\);.*?\n\s*drop_oldest",
            self.voice, re.DOTALL)
        self.assertIsNotNone(m, "send_held must open the window when the note is sent")

    def test_wifi_nap_waits_out_the_window(self):
        m = re.search(
            r"bool nap = paused && !muse_voice_notes_waiting\(\)\n\s*&& !muse_voice_reply_window_open\(\)",
            self.input)
        self.assertIsNotNone(m, "update_wifi_nap must not nap while the reply window is open")

    def test_window_is_a_timestamp_not_a_latch(self):
        self.assertIn("s_reply_window_until_us = esp_timer_get_time() + REPLY_WINDOW_US",
                      self.voice, "the window must self-expire so it can only delay the nap")
        self.assertIn("return esp_timer_get_time() < s_reply_window_until_us",
                      self.voice)


class WalkieProbeOffInReleaseTests(unittest.TestCase):
    def test_release_profile_never_enables_the_probe(self):
        for path in PROFILE_DEFAULTS:
            src = path.read_text(encoding="utf-8")
            self.assertNotRegex(
                src, r"^CONFIG_MUSE_WALKIE_PROBE=y",
                f"{path.name} must not enable the walkie probe in the release profile")

    def test_probe_source_stays_behind_its_gate(self):
        src = PROBE_C.read_text(encoding="utf-8")
        self.assertRegex(src, r"#if CONFIG_MUSE_WALKIE_PROBE",
                         "walkie_probe.c must compile to nothing unless the probe is on")


if __name__ == "__main__":
    unittest.main()
