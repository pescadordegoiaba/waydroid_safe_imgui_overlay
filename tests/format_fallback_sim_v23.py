#!/usr/bin/env python3
# Logic-level simulation of the V23 policy: valid Number format specifiers retain
# their native path; only the shared invalid-format sink degrades to General/G.
VALID=set('CcDdEeFfGgNnPp')
# The current NumberToString implementation also routes unsupported/other chars
# to the shared invalid sink. V23 redirects that sink to the native G handler.
def v23_dispatch(ch):
    return ch if ch in VALID else 'G'
for ch in VALID:
    assert v23_dispatch(ch)==ch
for ch in ['?', 'Z', 'H', 'i', 'k', 'm', 'o', '\\0']:
    assert v23_dispatch(ch)=='G'
print('FORMAT_FALLBACK_SIM_V23=PASS')
print('invalid-specifier -> native General/G handler; valid specifiers unchanged')
