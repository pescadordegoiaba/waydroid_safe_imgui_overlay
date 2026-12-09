#!/usr/bin/env python3
from pathlib import Path
s=Path(__file__).resolve().parents[1].joinpath('android_runtime/v25_runtime.cpp').read_text()
assert 'RVA_APPLICATION_SET_TARGET_FRAMERATE = 0x2A5FAF4' in s
assert 'RVA_QUALITY_SET_VSYNC_COUNT = 0x2A7849E' in s
assert 'kForcedRenderTargetFps = 90' in s
assert 'set_vsync(0);' in s
assert 'set_target(kForcedRenderTargetFps);' in s
assert 'now-last_apply_ms<1000u' in s
# Enforce after the original Unity LateUpdate so game-side changes in the frame
# are overwritten by our requested target.
assert s.index('orig_late_update(self,mi);') < s.index('enforce_render_target_90fps();', s.index('void hook_late_update'))
assert 'v23-fmt-fps90' in s
print('FPS90_SOURCE_GUARD_V23=PASS')
