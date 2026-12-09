#!/usr/bin/env python3
from pathlib import Path
import argparse, hashlib

ORIG_SHA='f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30'
PATCHED_SHA='3a3faea66fce72840d4e5a02036a926108b9c169259802c6b584c72d0c7415ea'
PATCHES=[
    (0x16e65da, bytes.fromhex('75 58'), bytes.fromhex('eb 58'),
     'Error 8720 fatal branch -> epilogue (V19 retained)'),
    (0x1605a2d, bytes.fromhex('0f 84 a7 01 00 00'), bytes.fromhex('66 0f 1f 44 00 00'),
     'Failed-to-build-header NULL branch suppressed before exception creation'),
]

def sha_bytes(b): return hashlib.sha256(b).hexdigest()

def main():
    ap=argparse.ArgumentParser(description='Critical Ops 1.80.0.f3358 x86_64 - IL2CPP logic stability patch V21')
    ap.add_argument('input'); ap.add_argument('output')
    a=ap.parse_args()
    b=bytearray(Path(a.input).read_bytes())
    if sha_bytes(b)!=ORIG_SHA:
        raise SystemExit('hash de entrada inesperado; patch recusado')
    for off,old,new,desc in PATCHES:
        got=bytes(b[off:off+len(old)])
        if got!=old:
            raise SystemExit(f'bytes inesperados em {off:#x}: {got.hex()} esperado={old.hex()}')
        b[off:off+len(new)]=new
        print(f'PATCH {off:#x}: {old.hex(" ")} -> {new.hex(" ")} | {desc}')
    Path(a.output).write_bytes(b)
    got=sha_bytes(b)
    if got!=PATCHED_SHA:
        raise SystemExit(f'hash patched inesperado: {got}')
    print(f'PASS sha256={got}')
if __name__=='__main__': main()
