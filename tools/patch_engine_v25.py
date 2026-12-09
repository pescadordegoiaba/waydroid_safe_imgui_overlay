#!/usr/bin/env python3
from pathlib import Path
import argparse, hashlib

ORIG_SHA='f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30'

# V25 principle:
# - Preserve V21/V22 localized teardown guards.
# - Replace the old V19 "skip throw but leave error latched" patch with a consume/clear block:
#   source(static_fields[0]) = nullptr; central_error_setter(nullptr); return from Update.
# - Replace V24 failure-handler redirect with neutral coroutine cancellation:
#   parent->busy=false; MoveNext=false; no O8D3D4E21E(parent,4,0).
PATCHES=[
    (0x1605a2d, bytes.fromhex('0f 84 a7 01 00 00'), bytes.fromhex('66 0f 1f 44 00 00'),
     'Failed-to-build-header NULL prethrow guard retained (V21)'),
    (0x1a4237b, bytes.fromhex('e8 df c6 92 ff'), bytes.fromhex('31 c0 5b c3 90'),
     'O983EA8FC7 teardown NULL -> default key 0 (V22 retained)'),
    (0x1a42bae, bytes.fromhex('e8 ac be 92 ff'), bytes.fromhex('eb f1 90 90 90'),
     'O8D9D24927 teardown NULL -> existing null-return path (V22 retained)'),
]

# RVA 0x16EA5DC..0x16EA622, file offset is RVA-0x4000 in this ELF.
ERROR_BLOCK_OFF=0x16e65dc
ERROR_BLOCK_END=0x16e6623
# 36-byte implementation, padded to the original 0x47-byte throw block.
ERROR_CONSUME_IMPL=bytes.fromhex(
    '48 8d 05 7d e2 97 01 '  # lea rax,[rip+0x197e27d] -> 0x3068860 source TypeInfo slot
    '48 8b 00 '              # mov rax,[rax]             -> Il2CppClass*
    '48 85 c0 '              # test rax,rax
    '74 13 '                 # je clear_central          -> tolerate uninitialized TypeInfo slot
    '48 8b 80 b8 00 00 00 ' # mov rax,[rax+0xb8]        -> static_fields
    '48 85 c0 '              # test rax,rax
    '74 07 '                 # je clear_central
    '48 c7 00 00 00 00 00 ' # mov qword [rax],0         -> source=null
    '31 ff '                 # clear_central: xor edi,edi -> central setter argument null
    'e8 d3 7f f7 ff '        # call 0x16625D8             -> central=null + normal logger path
    'e9 2a 00 00 00'         # jmp 0x16EA634              -> Update epilogue
)

# Original catch body at RVA 0x16EB97B, 19 bytes. V25 converts the caught post-match
# exception to a neutral coroutine finish, instead of V24's handler(code=4).
POSTMATCH_CATCH_OFF=0x16e797b
POSTMATCH_CATCH_OLD=bytes.fromhex('48 85 db 0f 84 c0 fb ff ff 48 8d 7c 24 18 e8 e4 a0 b6 ff')
POSTMATCH_CATCH_NEW=bytes.fromhex(
    '48 8b 04 24 '          # mov rax,[rsp]       coroutine self
    '48 8b 58 20 '          # mov rbx,[rax+0x20] parent O2E0509941
    'c6 43 20 00 '          # mov byte [rbx+0x20],0 (busy=false)
    '31 c0 '                # xor eax,eax         (MoveNext=false)
    'e9 c1 fe ff ff'        # jmp 0x16EB84F       epilogue, skipping handler(code=4)
)

def sha_bytes(b): return hashlib.sha256(b).hexdigest()

def main():
    ap=argparse.ArgumentParser(description='Critical Ops 1.80.0.f3358 x86_64 - lobby visual recovery patch V25')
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

    # Keep the state test at RVA 0x16EA5DA original (75 58). Unlike V19, state==2 now
    # enters our error-consume block instead of bypassing it.
    branch_off=0x16e65da
    if bytes(b[branch_off:branch_off+2]) != bytes.fromhex('75 58'):
        raise SystemExit('branch 0x16EA5DA não está original; patch recusado')

    old_error=bytes(b[ERROR_BLOCK_OFF:ERROR_BLOCK_END])
    if not old_error.startswith(bytes.fromhex('48 8d 3d b5 0a 98 01')):
        raise SystemExit('bloco Error8720 original inesperado')
    new_error=ERROR_CONSUME_IMPL + b'\x90'*(ERROR_BLOCK_END-ERROR_BLOCK_OFF-len(ERROR_CONSUME_IMPL))
    if len(new_error) != len(old_error): raise SystemExit('erro de tamanho no bloco Error8720')
    b[ERROR_BLOCK_OFF:ERROR_BLOCK_END]=new_error
    print(f'PATCH {ERROR_BLOCK_OFF:#x}..{ERROR_BLOCK_END-1:#x}: Error8720 state==2 -> clear source+central and return (V25)')

    got=bytes(b[POSTMATCH_CATCH_OFF:POSTMATCH_CATCH_OFF+len(POSTMATCH_CATCH_OLD)])
    if got!=POSTMATCH_CATCH_OLD:
        raise SystemExit(f'catch original inesperado em {POSTMATCH_CATCH_OFF:#x}: {got.hex()}')
    b[POSTMATCH_CATCH_OFF:POSTMATCH_CATCH_OFF+len(POSTMATCH_CATCH_NEW)]=POSTMATCH_CATCH_NEW
    print(f'PATCH {POSTMATCH_CATCH_OFF:#x}: post-match catch -> busy=false + MoveNext=false, sem handler code=4 (V25)')

    Path(a.output).write_bytes(b)
    print(f'PASS sha256={sha_bytes(b)}')

if __name__=='__main__': main()
