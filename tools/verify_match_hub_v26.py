#!/usr/bin/env python3
from pathlib import Path
import struct, sys

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from re_x86_il2cpp import Meta30, ELF64

META=ROOT/'lib/global-metadata.dat'
IL2CPP=ROOT/'lib/libil2cpp.so'
meta=Meta30(META); elf=ELF64(IL2CPP)

checks=[]
def ok(name, cond, detail=''):
    checks.append((name,bool(cond),detail))
    if not cond:
        print(f'{name}=FAIL {detail}')
        raise SystemExit(1)
    print(f'{name}=PASS {detail}'.rstrip())

def one_type(ns,name):
    xs=meta.find_types(ns,name)
    ok(f'TYPE_{name}',len(xs)==1,f'count={len(xs)}')
    return xs[0]

def field_names(t): return [f['name'] for f in meta.fields_of(t)]
def method_map(t): return {m['name']:m for m in meta.methods_of(t)}
def resolved(t,mname):
    im=meta.image_for_type(t['index']); m=method_map(t)[mname]
    rva,slot,_=elf.method_rva(im['name'],m['token'])
    return m,rva,slot,im

def read(va,n):
    o=elf.va_to_file(va); return elf.b[o:o+n]
def call_target(va):
    b=read(va,5); assert b[0]==0xE8
    d=struct.unpack_from('<i',b,1)[0]
    return va+5+d
def rip_target(va, disp_off, instr_len):
    b=read(va,instr_len)
    d=struct.unpack_from('<i',b,disp_off)[0]
    return va+instr_len+d

# Enums recovered directly from global-metadata.dat.
gm=one_type('O66F63483E','O800DF5EE1')
ok('GAME_MODE_TOKEN',gm['token']==0x02000135,hex(gm['token']))
ok('GAME_MODE_IMAGE',meta.image_for_type(gm['index'])['name']=='O5C3E83097.dll',meta.image_for_type(gm['index'])['name'])
expected_modes=['value__','Defuse','TeamDeathMatch','GunGame','DynamicGame','Sharpshooter','Infection','Defend','FreeForAll','Survival','Elimination','Event','PVETDM']
ok('GAME_MODE_FIELDS',field_names(gm)==expected_modes,','.join(field_names(gm)))

qt=one_type('O66F63483E','O263783564')
ok('QUEUE_TOKEN',qt['token']==0x020002BB,hex(qt['token']))
expected_queue=['value__','Custom','Ranked','Casual','Practice','Training','Tutorial']
ok('QUEUE_FIELDS',field_names(qt)==expected_queue,','.join(field_names(qt)))

js=one_type('','OD655964FA')
ok('JOIN_SOURCE_TOKEN',js['token']==0x02000BBE,hex(js['token']))
expected_join=['value__','Offline','Host','QuickPlay','PlayAgain','ProfileJoin','RoomCode','Browse','Reconnect','Matchmaking']
ok('JOIN_SOURCE_FIELDS',field_names(js)==expected_join,','.join(field_names(js)))

resp=one_type('O66F63483E','O27FD9C672')
ok('RESPONSE_TOKEN',resp['token']==0x0200016C,hex(resp['token']))
expected_resp=['value__','Ok','OperationDenied','OperationInvalid','InternalServerError','InvalidSessionToken','ChangeServer','Banned','Maintenance','RoomIsFull','PlayerLevelTooLow','PasswordRequired','PasswordIncorrect','BannedFromRoom','AlreadyInRoom','RoomNotFound','AccountNotLinked','InvalidGameMode','PartyBannedFromRoom','NotEnoughKills','PingTooHigh','AFKPenalty','DeclinePenalty','PartyNotAllowed','MatchmakingDisabled','MatchmakingInProgress','MatchmakingNotInProgress','StopMatchmakingFailed','InactiveRankedSeason','UserNotFound','PartyNotFound','NotAContact','AlreadyAContact','NotInvited','AlreadyInvited','NotInParty','AlreadyInParty','PendingInvite','PartyFull','PartyEmpty','OfflineMemberFound','NotPartyLeader','AlreadyInMatchmaking','YouAreMuted','TooManyMessages']
ok('RESPONSE_FIELDS',field_names(resp)==expected_resp,f'count={len(field_names(resp))-1} last={field_names(resp)[-1]}')

# MatchManager exact metadata + CodeGenModule resolutions.
mm=one_type('','O679B111CF')
ok('MATCH_MANAGER_TYPE_TOKEN',mm['token']==0x02000C4E,hex(mm['token']))
ok('MATCH_MANAGER_IMAGE',meta.image_for_type(mm['index'])['name']=='O498BADD9E.dll',meta.image_for_type(mm['index'])['name'])
expected_methods={
    'O95151E6A4':(0x060050F2,0x16EE3CD,0),
    'O249278038':(0x06005103,0x16F7207,1),
    'O4DF85C72A':(0x0600512D,0x16FBF92,1),
    '.ctor':(0x0600513C,0x16FD3E4,0),
    'O44223F6A1':(0x06005144,0x16FEAFA,2),
}
for name,(tok,rva,pc) in expected_methods.items():
    m,rr,slot,im=resolved(mm,name)
    ok(f'MM_{name}_TOKEN',m['token']==tok,hex(m['token']))
    ok(f'MM_{name}_RVA',rr==rva,hex(rr))
    ok(f'MM_{name}_PARAMS',m['parameter_count']==pc,str(m['parameter_count']))

# Unique StartMatchmaking string-literal usage slot xref confirmed in code.
usage_va=0x30D6EB8
b=read(0x16FBFA3,7)
ok('STARTMM_LITERAL_LEA_OPCODE',b[:3]==bytes.fromhex('48 8d 3d'),b.hex())
ok('STARTMM_LITERAL_USAGE_XREF',rip_target(0x16FBFA3,3,7)==usage_va,hex(rip_target(0x16FBFA3,3,7)))
b2=read(0x16FBFCE,7)
ok('STARTMM_LITERAL_SECOND_XREF',b2[:3]==bytes.fromhex('48 8d 0d') and rip_target(0x16FBFCE,3,7)==usage_va,hex(rip_target(0x16FBFCE,3,7)))
# The relocation-backed usage slot contains the encoded metadata usage 0xA0004B2D in this build.
slot_file=elf.va_to_file(usage_va)
slot_q=struct.unpack_from('<Q',elf.b,slot_file)[0]
ok('STARTMM_USAGE_ENCODED',slot_q==0xA0004B2D,f'file_q={slot_q:#x}')

# Fresh-start semantics: continue=false branch -> timestamp/new start -> matchmaking=true -> coroutine.
ok('STARTMM_BOOL_BRANCH',read(0x16FBFEC,5)==bytes.fromhex('40 84 ed 74 13'),read(0x16FBFEC,5).hex())
ok('STARTMM_FRESH_TIMESTAMP',call_target(0x16FC006)==0x1B7B52E,hex(call_target(0x16FC006)))
ok('STARTMM_STORE_TIME',read(0x16FC00B,6)==bytes.fromhex('48 98 48 89 43 40'),read(0x16FC00B,6).hex())
ok('STARTMM_SET_MATCHMAKING',call_target(0x16FC019)==0x16F7207,hex(call_target(0x16FC019)))
ok('STARTMM_COROUTINE_FACTORY',call_target(0x16FC021)==0x16F9595,hex(call_target(0x16FC021)))
ok('STARTMM_START_COROUTINE',call_target(0x16FC02B)==0x1A18EDC,hex(call_target(0x16FC02B)))

# Getter and ctor fingerprints used by runtime capture/fallback.
ok('MM_GETTER_PROLOGUE',read(0x16EE3CD,1) in (b'\x50',b'\x48',b'\x55'),read(0x16EE3CD,12).hex())
ok('MM_CTOR_PROLOGUE',read(0x16FD3E4,1) in (b'\x55',b'\x41',b'\x53',b'\x50'),read(0x16FD3E4,12).hex())

print('MATCH_HUB_RE_V26=PASS')
