#!/usr/bin/env python3
from pathlib import Path
import argparse, hashlib

ORIG_SHA='f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30'
PATCHED_SHA='b020ab727a7971662f1896761160251aabb6cf0e2b5450291ccbf6029ea294ab'
PATCHES=[
    (0x16e65da, bytes.fromhex('75 58'), bytes.fromhex('eb 58'), 'Error8720 fatal branch -> epilogue'),
    (0x1b8789e, bytes.fromhex('48 8b 7c 24 68'), bytes.fromhex('e9 7b 00 00 00'), 'post-match request failure -> coroutine cleanup'),
]

def sha_bytes(b): return hashlib.sha256(b).hexdigest()
def main():
    ap=argparse.ArgumentParser(description='Critical Ops 1.80.0.f3358 x86_64 - engine logic stability patch v20')
    ap.add_argument('input'); ap.add_argument('output')
    a=ap.parse_args()
    src=Path(a.input); out=Path(a.output); b=bytearray(src.read_bytes())
    if sha_bytes(b)!=ORIG_SHA: raise SystemExit('hash de entrada inesperado; patch recusado')
    for off,old,new,desc in PATCHES:
        got=bytes(b[off:off+len(old)])
        if got!=old: raise SystemExit(f'bytes inesperados em {off:#x}: {got.hex()} esperado={old.hex()}')
        b[off:off+len(new)]=new
        print(f'PATCH {off:#x}: {old.hex(" ")} -> {new.hex(" ")} | {desc}')
    out.write_bytes(b)
    got=sha_bytes(b)
    if got!=PATCHED_SHA: raise SystemExit(f'hash patched inesperado: {got}')
    print(f'PASS sha256={got}')
if __name__=='__main__': main()
