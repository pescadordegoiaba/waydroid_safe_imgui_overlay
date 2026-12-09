#!/usr/bin/env python3
from pathlib import Path
import argparse, hashlib

ORIG_SHA='f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30'
PATCHES=[
    (0x16e65da, bytes.fromhex('75 58'), bytes.fromhex('eb 58'),
     'Error 8720 fatal branch -> epilogue (V19 retained)'),
    (0x1605a2d, bytes.fromhex('0f 84 a7 01 00 00'), bytes.fromhex('66 0f 1f 44 00 00'),
     'Failed-to-build-header NULL branch suppressed before exception creation (V21 retained)'),
    (0x1a4237b, bytes.fromhex('e8 df c6 92 ff'), bytes.fromhex('31 c0 5b c3 90'),
     'O983EA8FC7: this+0x70 NULL -> return default key 0 instead of NullReferenceException (V22 retained)'),
    (0x1a42bae, bytes.fromhex('e8 ac be 92 ff'), bytes.fromhex('eb f1 90 90 90'),
     'O8D9D24927: this+0x78 NULL -> existing null-return epilogue instead of NullReferenceException (V22 retained)'),
    (0x208eca7, bytes.fromhex('48 8d 3d 9a 89 fd 00'), bytes.fromhex('e9 4f fc ff ff 90 90'),
     'System.Number.NumberToString invalid format path -> General/G formatter instead of FormatException (V23)'),
]

def sha_bytes(b): return hashlib.sha256(b).hexdigest()

def main():
    ap=argparse.ArgumentParser(description='Critical Ops 1.80.0.f3358 x86_64 - IL2CPP stability/format fallback patch V23')
    ap.add_argument('input'); ap.add_argument('output')
    a=ap.parse_args()
    b=bytearray(Path(a.input).read_bytes())
    if sha_bytes(b)!=ORIG_SHA:
        raise SystemExit('hash de entrada inesperado; patch recusado')
    for off,old,new,desc in PATCHES:
        got=bytes(b[off:off+len(old)])
        if got!=old:
            raise SystemExit(f'bytes inesperados em {off:#x}: {got.hex()} esperado={old.hex()}')
        if len(new)!=len(old):
            raise SystemExit('patch deve preservar tamanho')
        b[off:off+len(new)]=new
        print(f'PATCH {off:#x}: {old.hex(" ")} -> {new.hex(" ")} | {desc}')
    Path(a.output).write_bytes(b)
    print(f'PASS sha256={sha_bytes(b)}')
if __name__=='__main__': main()
