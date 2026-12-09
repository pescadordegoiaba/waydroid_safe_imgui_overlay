#!/usr/bin/env python3
import base64

def old_builder(parts, session_component):
    if session_component is None:
        raise RuntimeError('Failed to build header')
    vals=list(parts)+[session_component]
    return base64.b64encode(''.join('' if x is None else x for x in vals).encode()).decode()

def v21_builder(parts, session_component):
    vals=list(parts)+[session_component]
    # Model of the V21 control-flow: NULL reaches the normal string-concat path.
    return base64.b64encode(''.join('' if x is None else x for x in vals).encode()).decode()

parts=['a','|','b','|','c','|','d','|']
try:
    old_builder(parts,None)
    raise AssertionError('old path should throw')
except RuntimeError as e:
    assert str(e)=='Failed to build header'
assert v21_builder(parts,None)==base64.b64encode('a|b|c|d|'.encode()).decode()
assert v21_builder(parts,'token')==old_builder(parts,'token')
print('HEADER_PRETHROW_SIM_V21=PASS')
print('null_component=no_exception; normal_component=byte-equivalent model')
