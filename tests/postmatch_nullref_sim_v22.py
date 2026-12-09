#!/usr/bin/env python3
# Logical simulation of the two lifecycle branches confirmed by x86_64 disassembly.
def original(dep70, dep78, lookup):
    if dep70 is None:
        raise RuntimeError('NullReferenceException in O983EA8FC7')
    key=dep70
    if dep78 is None:
        raise RuntimeError('NullReferenceException in O8D9D24927')
    return lookup(key)

def v22(dep70, dep78, lookup):
    # O983EA8FC7 NULL dependency becomes C#/IL2CPP-style default scalar 0.
    key=0 if dep70 is None else dep70
    # O8D9D24927 NULL collection becomes normal null result.
    if dep78 is None:
        return None
    return lookup(key)

lookup=lambda key: {7:'expected', 0:None}.get(key)
# normal lifecycle unchanged
assert original(7,object(),lookup)==v22(7,object(),lookup)=='expected'
# teardown cases no longer raise
cases=[(None,object()),(None,None),(7,None)]
for d70,d78 in cases:
    try:
        original(d70,d78,lookup)
    except RuntimeError:
        pass
    else:
        raise AssertionError('original should fault in teardown case')
    v22(d70,d78,lookup)  # must not raise
print('POSTMATCH_NULLREF_SIM_V22=PASS')
