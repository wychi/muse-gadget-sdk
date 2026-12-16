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

"""Dad Chat 1.3.5 regression: the chatroom page on the DEVICE profile.

1.3.4 registered the chatroom page inside `if (s_home)` in muse_ui.c.
The v1.0 home only exists when CONFIG_MUSE_GADGET_BLE_AUDIO is set
(MUSE_HOME_UI=1); our board's s3 Wi-Fi profile does not set it, so on
the device s_home is compile-time false and the page was never built
- the user saw exactly 3 swipe pages (Latest reply / face / Settings)
while the whole host suite passed, because on non-ESP_PLATFORM
MUSE_HOME_UI is 1 and every Dad Chat test ran with the home present.

This test compiles the production pager with the DEVICE profile
(-DESP_PLATFORM=1, CONFIG_MUSE_GADGET_BLE_AUDIO=0) and asserts the
chatroom page tile IS registered in the tileview, at the column the
layout says, and that the face shows the kid's name when s_home is
false. It also runs the home profile (BLE_AUDIO=1) and the device
profile without the latest-reply tile, so the layout stays right in
every config this build can produce. On the 1.3.4 tree the test
cannot even stage: muse_ui.c has no muse_ui_pages / build_pager /
muse_ui_face_name seam to extract, which is the failure the
regression exists to catch.

1.3.6 extends the same harness to the Pomodoro page: registered
unconditionally beside the chatroom page, at the column the layout
says, on the device profile first of all. On a pre-1.3.6 tree the
harness does not compile (no pg.pomodoro, no muse_pomodoro_page.h),
which is that regression failing.
"""
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))   # its helpers, also when run from esp32/ as tests.<module>
from host_sanitizers import sanitizer_flags  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
MUSE = ROOT / 'components/muse'
FAKE_HEADERS = [
    'esp_attr.h', 'esp_err.h', 'esp_heap_caps.h', 'esp_log.h', 'esp_system.h', 'esp_timer.h',
    'esp_codec_dev.h', 'lvgl.h', 'nvs.h', 'driver/gpio.h',
    'freertos/FreeRTOS.h', 'freertos/task.h', 'freertos/queue.h',
    'freertos/idf_additions.h', 'freertos/semphr.h',
]

# GNU ld options; Apple's linker has its own spellings (and no -no-pie).
DARWIN = sys.platform == 'darwin'
LINK_GC = ['-Wl,-dead_strip'] if DARWIN else ['-Wl,--gc-sections']
NO_PIE = [] if DARWIN else ['-no-pie']

# (variant, CONFIG_MUSE_GADGET_BLE_AUDIO, CONFIG_MUSE_LATEST_REPLY)
VARIANTS = (
    ('device', 0, 1),          # the s3 Wi-Fi profile the gadgets ship: no home
    ('home', 1, 1),            # a BLE-audio build, where the v1.0 home exists
    ('device-nolatest', 0, 0), # the device profile without the latest-reply tile
)


class DadChatPageDevice(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.binaries = {}
        ui = (MUSE / 'muse_ui.c').read_text()

        def extract(name, signature):
            # The 1.3.5 seam: these live in muse_ui.c so the pager can be
            # tested with the device profile. On a pre-1.3.5 tree they do
            # not exist, and that is the regression failing.
            if signature not in ui:
                raise AssertionError(
                    f'muse_ui.c has no {name} seam (pre-1.3.5 tree): the pager '
                    'cannot be tested with the device profile')
            start = ui.index(signature)
            end = ui.index('{', start) + 1
            depth = 1
            while depth:
                depth += (ui[end] == '{') - (ui[end] == '}')
                end += 1
            return ui[start:end] + '\n'

        def extract_typedef():
            end_marker = '} muse_ui_pages_t;'
            if end_marker not in ui:
                raise AssertionError(
                    'muse_ui.c has no muse_ui_pages_t seam (pre-1.3.5 tree): the pager '
                    'cannot be tested with the device profile')
            end = ui.index(end_marker) + len(end_marker)
            start = ui.rindex('typedef struct {', 0, end)
            return ui[start:end] + '\n'

        inc = extract_typedef()
        inc += extract('muse_ui_pages', 'static void muse_ui_pages(muse_ui_pages_t *out)')
        inc += extract('muse_ui_face_name', 'static void muse_ui_face_name(')
        inc += extract('build_pager', 'static void build_pager(lv_obj_t *scr, lv_obj_t **face_out)')

        for variant, ble, latest in VARIANTS:
            stage = Path(cls.tmp.name) / variant
            stage.mkdir()
            # Byte-identical production headers. No function extraction
            # beyond the pager seam: the same control flow as firmware runs.
            for source in MUSE.glob('*.h'):
                shutil.copyfile(source, stage / source.name)
            shutil.copyfile(ROOT / 'tests/dadchat_page_device_fakes.h',
                            stage / 'dadchat_page_device_fakes.h')
            for name in FAKE_HEADERS:
                path = stage / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text('#include "dadchat_page_device_fakes.h"\n')
            (stage / 'dadchat_page_device.inc').write_text(inc)
            # The device profile, as the real build ships it: no BLE
            # gadget audio (so MUSE_HOME_UI=0), latest reply on, replay on.
            (stage / 'sdkconfig.h').write_text(
                '#pragma once\n'
                f'#define CONFIG_MUSE_GADGET_BLE_AUDIO {ble}\n'
                f'#define CONFIG_MUSE_LATEST_REPLY {latest}\n'
                '#define CONFIG_MUSE_DADCHAT_REPLAY 1\n'
                '#define CONFIG_MUSE_UI_THEME 0\n'
                '#define CONFIG_MUSE_CJK_FONT 1\n'
                '#define CONFIG_MUSE_LATIN_FONT 0\n'
                '#define CONFIG_MUSE_WAKEWORD_ENABLE 0\n'
                '#define CONFIG_MUSE_GADGET_BLE_LIVE_CALL 0\n'
                '#define CONFIG_MUSE_GADGET_BLE_STANDALONE 0\n'
                '#define CONFIG_SPIRAM 1\n'
                '#define CONFIG_MUSE_HATCH 1\n'
                '#define CONFIG_MUSE_BOARD_WAVESHARE_S3_175C 1\n'
                '#define CONFIG_MUSE_UI_FREEINK 0\n'
                '#define CONFIG_MUSE_MOTION_GESTURES 0\n'
                '#define CONFIG_MUSE_BOARD_SENSECAP_WATCHER 0\n'
                '#define CONFIG_LV_USE_SNAPSHOT 0\n'
                '#define CONFIG_MUSE_PERF 0\n'
                '#define CONFIG_MUSE_APP_VIEW 0\n'
                '#define CONFIG_MUSE_REPLY_NOTIFY 0\n'
                '#define CONFIG_MUSE_WATCHER_CAMERA 0\n'
                '#define CONFIG_MUSE_BOARD_SPOTPEAR_ESP32_AI_128 0\n'
                '#define CONFIG_MUSE_SMALL_FULL_REPLY 0\n'
                '#define CONFIG_MUSE_EMOJI 0\n'
                '#define CONFIG_MUSE_VIDEO 0\n'
                '#define CONFIG_MUSE_REALTIME_VOICE 0\n'
                '#define CONFIG_MUSE_DEFAULT_VOLUME 20\n')
            out = stage / 'dadchat-page-device'
            command = [*shlex.split(os.environ.get('CC', 'cc')), '-std=gnu11',
                       '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
                       '-Wno-unused-variable', '-Wno-unused-function',
                       '-ffunction-sections', '-fdata-sections', *LINK_GC,
                       '-g', '-O1', *sanitizer_flags(),
                       *NO_PIE, '-DESP_PLATFORM=1',
                       '-include', str(ROOT / 'tests/host_compat.h'),
                       '-I', str(stage),
                       str(ROOT / 'tests/dadchat_page_device_harness.c'),
                       str(MUSE / 'muse_dadchat_page.c'),
                       str(MUSE / 'muse_pomodoro_page.c'),
                       str(MUSE / 'muse_pomodoro_core.c'),
                       str(MUSE / 'muse_dadchat_room.c'),
                       str(MUSE / 'muse_dadchat_room_core.c'),
                       '-lm', '-o', str(out)]
            result = subprocess.run(command, capture_output=True, text=True)
            if result.returncode:
                raise AssertionError(result.stdout + result.stderr)
            cls.binaries[variant] = out

    def run_case(self, variant):
        result = subprocess.run([str(self.binaries[variant])],
                                capture_output=True, text=True, timeout=10,
                                env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0:abort_on_error=1',
                                     'UBSAN_OPTIONS': 'halt_on_error=1:print_stacktrace=1'})
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('dadchat-page-device: ok', result.stdout)

    def test_device_profile_registers_the_chatroom_page(self):
        # The regression itself: on the s3 profile (no home) the pager
        # has 5 pages - latest 0, face 1, chatroom 2, Pomodoro 3,
        # Settings 4 - and the face shows the kid's name.
        self.run_case('device')

    def test_home_profile_registers_the_chatroom_page(self):
        # The same pages, with the home present: latest 0, Status 1,
        # face 2, chatroom 3, Pomodoro 4, Settings 5.
        self.run_case('home')

    def test_device_profile_without_latest_reply(self):
        # No latest-reply tile: face 0, chatroom 1, Pomodoro 2,
        # Settings 3.
        self.run_case('device-nolatest')
