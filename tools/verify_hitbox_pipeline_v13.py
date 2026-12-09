#!/usr/bin/env python3
import subprocess
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
LIB=ROOT/'lib'/'libil2cpp.so'

def disasm(a,b):
    return subprocess.check_output(['objdump','-d',f'--start-address={a:#x}',f'--stop-address={b:#x}',str(LIB)],text=True).lower()

def need(text, needle, label):
    assert needle.lower() in text, f'{label}: missing {needle}'
    print(f'pipeline-ok {label}: {needle}')

# Ray path: iterates actor hitboxes, calls Geometry ray function, and only after true
# constructs the downstream hit record through 0x199FF28.
ray=disasm(0x1A53F3D,0x1A54095)
need(ray,'0x130(%rsi)','ray loads RuntimeActor hitbox array')
need(ray,'0x28(%rbp),%rdi','ray loads Geometry from hitbox entry')
need(ray,'call   1a285db','ray calls native Geometry ray test')
need(ray,'call   199ff28','ray true path constructs downstream hit record')
assert ray.index('call   1a285db') < ray.index('call   199ff28')
print('pipeline-ok ray result gates hit-record construction')

# Threshold path is embedded in a broader candidate-selection flow. The immediate
# parent returns the actor pointer selected when 0x19F7BC0 accepts a candidate.
select=disasm(0x19F7A1B,0x19F7BC0)
need(select,'call   19f7bc0','candidate selector calls threshold wrapper')
need(select,'mov    %rbx,%rax','candidate selector returns candidate actor')

# Higher parent obtains ActorValues, current team and then calls the selector,
# stores returned actor into the caller-provided out pointer and converts non-null
# to bool. This demonstrates threshold is not confined to the shot-record builder.
parent=disasm(0x19FA620,0x19FA7C7)
need(parent,'call   1a4739b','higher flow obtains ActorValues roster')
need(parent,'call   1b723fc','higher flow resolves current player state')
need(parent,'call   1dcb02f','higher flow resolves team value')
need(parent,'call   19f7a1b','higher flow invokes candidate selector')
need(parent,'mov    %rax,(%rbx)','higher flow stores selected actor')
need(parent,'setne  %r15b','higher flow returns selected/non-null boolean')

# Immediate threshold wrapper must still reach the native Geometry threshold.
thr=disasm(0x19F7BC0,0x19F7D50)
need(thr,'call   1a289c0','threshold wrapper calls native Geometry threshold')

print('HITBOX_PIPELINE_V13_RE=PASS')
