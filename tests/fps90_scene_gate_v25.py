#!/usr/bin/env python3
from pathlib import Path
r=Path('android_runtime/v25_runtime.cpp').read_text()
assert 'kForcedRenderTargetFps = 90' in r
assert 'void* camera=fn<CameraMainFn>(RVA_CAMERA_MAIN)(nullptr);' in r
assert 'FPS90 deferred: Camera.main unavailable during scene transition' in r
assert 'if(!plausible_ptr(camera))' in r
assert 'set_vsync(0);' in r
assert 'set_target(kForcedRenderTargetFps);' in r
assert r.index('if(!plausible_ptr(camera))') < r.index('set_vsync(0);')
print('FPS90_SCENE_GATE_V25=PASS')
