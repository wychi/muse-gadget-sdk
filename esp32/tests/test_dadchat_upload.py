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
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAIN = ROOT / "main"
MUSE = ROOT / "components/muse"


class DadchatUpload(unittest.TestCase):
    def test_wire_format(self):
        # The core compiles standalone (no IDF) and its harness
        # checks the WAV header, path, preamble and emitted body.
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "dadchat_upload"
            env = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0:abort_on_error=1",
                   "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1"}
            built = subprocess.run(
                [*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-g",
                 "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                 "-I", str(MAIN),
                 str(ROOT / "tests/dadchat_upload_harness.c"),
                 str(MAIN / "dadchat_upload_core.c"), "-o", str(binary)],
                capture_output=True, text=True, env=env)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            ran = subprocess.run([str(binary)], capture_output=True, text=True, env=env)
            self.assertEqual(ran.returncode, 0, ran.stdout + ran.stderr)
            self.assertEqual(ran.stdout.strip(), "ok")

    def test_upload_is_wired_on_delivery(self):
        # A delivered note files its voice; a held note does when it
        # later delivers. The submitter takes the recording's buffer,
        # so the drop after it is a no-op for the buffer.
        voice = (MUSE / "muse_voice.c").read_text()
        self.assertIn("dadchat_upload_submit(s_rec, s_rec_n);", voice)
        self.assertEqual(voice.count("dadchat_upload_submit(h->pcm, h->frames);"), 2)
        header = (MUSE / "muse_voice.h").read_text()
        self.assertIn("void dadchat_upload_submit(int16_t *pcm, size_t frames);", header)
        # The firmware build compiles the uploader with the Muse UI,
        # and the PTT host harness stubs it so muse_voice.c links.
        cmake = (ROOT / "main/CMakeLists.txt").read_text()
        self.assertIn('"dadchat_upload.c" "dadchat_upload_core.c"', cmake)
        harness = (ROOT / "tests/muse_ptt_voice_harness.c").read_text()
        self.assertIn("void dadchat_upload_submit(int16_t *pcm, size_t frames)", harness)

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
