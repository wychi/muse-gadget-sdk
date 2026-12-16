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

"""Dad Chat voice-note upload: a delivered PTT note's raw voice is
filed on the VM (POST /fs/upload) so the backend can forward the
kid's actual voice to the right Dad Chat side chat. The wire format
(multipart body around a WAV) is pure C and checked byte for byte
here; the FreeRTOS/Noise wrapper follows audio_fetch's idiom."""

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


class DadchatUpload(unittest.TestCase):
    def test_wire_format(self):
        # The core compiles standalone (no IDF) and its harness
        # checks the WAV header, path, preamble and emitted body.
        # The path builder needs the room core (components/muse) for
        # the filename's room tag.
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "dadchat_upload"
            env = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0:abort_on_error=1",
                   "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1"}
            built = subprocess.run(
                [*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-g",
                 *sanitizer_flags(),
                 "-I", str(MAIN), "-I", str(MUSE),
                 str(ROOT / "tests/dadchat_upload_harness.c"),
                 str(MAIN / "dadchat_upload_core.c"),
                 str(MUSE / "muse_dadchat_room_core.c"), "-o", str(binary)],
                capture_output=True, text=True, env=env)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            ran = subprocess.run([str(binary)], capture_output=True, text=True, env=env)
            self.assertEqual(ran.returncode, 0, ran.stdout + ran.stderr)
            self.assertEqual(ran.stdout.strip(), "ok")

    def test_upload_is_wired_on_delivery(self):
        # A delivered family note files its voice, tagged with the
        # room picked on the standby face; a held family note does
        # when it later delivers. A 悠悠 note is a private live turn
        # and uploads nothing. The submitter takes the recording's
        # buffer, so the drop after it is a no-op for the buffer.
        voice = (MUSE / "muse_voice.c").read_text()
        self.assertIn("dadchat_upload_submit(s_rec, s_rec_n, s_room);", voice)
        self.assertEqual(voice.count("dadchat_upload_submit(h->pcm, h->frames, h->room);"), 2)
        header = (MUSE / "muse_voice.h").read_text()
        self.assertIn("void dadchat_upload_submit(int16_t *pcm, size_t frames, dadchat_room_t room);", header)
        # The firmware build compiles the uploader with the Muse UI,
        # and the PTT host harness stubs it so muse_voice.c links.
        cmake = (ROOT / "main/CMakeLists.txt").read_text()
        self.assertIn('"dadchat_upload.c" "dadchat_upload_core.c"', cmake)
        harness = (ROOT / "tests/muse_ptt_voice_harness.c").read_text()
        self.assertIn("void dadchat_upload_submit(int16_t *pcm, size_t frames, dadchat_room_t room)", harness)
        # The room the face picked travels with the note: the voice
        # task snapshots it when the note starts, and a held note
        # carries its room with it. A gadget that isn't one of the
        # kids' has no face to pick from, so it always talks to Yo-yo.
        self.assertIn("dadchat_room_self(ble.name)", voice)
        self.assertIn("self == DADCHAT_ROOM_NONE ? DADCHAT_ROOM_YOYO : dadchat_room_get()", voice)
        self.assertIn("held_note_t", voice)
        self.assertIn("dadchat_room_t room;", voice)

    def test_upload_routes_by_device(self):
        # The file's path carries the node id, so the backend routes
        # by folder (424280 -> Youshi, 424b98 -> Youbang) and never
        # guesses. The uploader reads the same id the chat turns use.
        core = (MAIN / "dadchat_upload_core.h").read_text()
        self.assertIn('#define DADCHAT_UPLOAD_DIR "workspace/gadget-audio/dad-chat-uploads"', core)
        self.assertIn("#define DADCHAT_UPLOAD_MAX_PIECE 8192", core)
        upload = (MAIN / "dadchat_upload.c").read_text()
        self.assertIn("identity_node_id()", upload)
        self.assertIn('noise_ctrl_req_open("POST", "/fs/upload"', upload)


if __name__ == "__main__":
    unittest.main()
