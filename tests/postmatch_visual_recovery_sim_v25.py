#!/usr/bin/env python3
"""Structural simulation of V25 lobby visual recovery policy.

The real IL2CPP patch is verified separately by disassembly. This test models only
state transitions that motivate the patch:
- state 2 + latched source/global error -> consume both errors, no throw;
- caught post-match exception -> clear busy and stop iterator without handler(4);
- FPS90 waits for a valid Camera.main during scene transition.
"""

class Parent:
    def __init__(self):
        self.busy = True
        self.handler_calls = []

def v24_catch(parent: Parent):
    parent.busy = False
    parent.handler_calls.append((4, 0))
    return False

def v25_catch(parent: Parent):
    parent.busy = False
    return False

def v25_update_error(state, source, central):
    if central is not None and state == 2:
        source = None
        central = None
        return source, central, False  # false = no throw
    return source, central, False

def fps90(camera, last_apply_ms, now_ms):
    if camera is None:
        return last_apply_ms, False
    if last_apply_ms and now_ms-last_apply_ms < 1000:
        return last_apply_ms, False
    return now_ms, True

# V24 explicitly generated failure code 4. V25 must not.
p=Parent(); assert v24_catch(p) is False and p.handler_calls == [(4,0)]
p=Parent(); assert v25_catch(p) is False and p.busy is False and p.handler_calls == []

# Fatal error state gets consumed instead of remaining latched across lobby frames.
s,g,t=v25_update_error(2,'E[100]_format','E[100]_format')
assert s is None and g is None and t is False
# Non-state-2 does not arbitrarily clear the error.
s,g,t=v25_update_error(4,'x','x')
assert s == 'x' and g == 'x'

# Do not manipulate presentation while the visual stack has no camera.
last,applied=fps90(None,0,1000); assert last == 0 and not applied
last,applied=fps90(object(),0,1100); assert last == 1100 and applied
last2,applied=fps90(object(),last,1500); assert last2 == 1100 and not applied
last2,applied=fps90(object(),last,2201); assert last2 == 2201 and applied

print('POSTMATCH_VISUAL_RECOVERY_SIM_V25=PASS')
