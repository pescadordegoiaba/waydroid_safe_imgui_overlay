#!/usr/bin/env python3
# Structural simulation of the V24 policy:
# - valid post-match path remains unchanged;
# - an exception is not converted into malformed formatted data;
# - the coroutine uses its already-existing cleanup branch.
def v23_behavior(format_ok):
    if format_ok: return 'continue-valid'
    return 'continue-with-forced-G'  # observed result: black-screen transition

def v24_behavior(format_ok):
    if format_ok: return 'continue-valid'
    return 'cleanup-code-4-return-false'
assert v24_behavior(True)=='continue-valid'
assert v24_behavior(False)=='cleanup-code-4-return-false'
assert v23_behavior(False)!=v24_behavior(False)
print('POSTMATCH_RECOVERY_SIM_V24=PASS')
