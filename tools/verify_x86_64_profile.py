#!/usr/bin/env python3
import hashlib,struct,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
il2=ROOT/'lib/libil2cpp.so'; unity=ROOT/'lib/libunity.so'; meta=ROOT/'lib/global-metadata.dat'
EXPECT={il2:'f7ce9e54602d131d177b5e6dacc7ad8b8cdc261259572af0d4d9142acf56ef30',unity:'54a51bced343b5b39d5f2698d2eb3ffb327fe74068a8f1fecdcb0693818d574d',meta:'213564d904565aac5e0bd0c27330a54243c3c9a5281eed10224b499427b4ac1d'}
for p,h in EXPECT.items():
    got=hashlib.sha256(p.read_bytes()).hexdigest(); assert got==h,(p,got)
b=il2.read_bytes(); assert b[:5]==b'\x7fELF\x02' and b[18:20]==struct.pack('<H',62)
# ELF VA -> file offset through PT_LOAD
def vaoff(va):
    phoff=struct.unpack_from('<Q',b,0x20)[0]; ents=struct.unpack_from('<H',b,0x36)[0]; n=struct.unpack_from('<H',b,0x38)[0]
    for i in range(n):
        o=phoff+i*ents; typ,flags,fo,addr,_,fs,ms,al=struct.unpack_from('<IIQQQQQQ',b,o)
        if typ==1 and addr<=va<addr+fs:return fo+(va-addr)
    raise KeyError(hex(va))
def check(va,pat,label):
    p=bytes.fromhex(pat); got=b[vaoff(va):vaoff(va)+len(p)]; assert got==p,(label,got.hex(),p.hex()); print(f'OK {label}: {va:#x}')
check(0x1A4739B,'48 8B 7F 78','GetActorValues manager+0x78')
check(0x1A46B40,'4C 8B 73 78','GetCurrentActor manager+0x78')
check(0x1A4EB18,'49 8B 9E F0 00 00 00','GetCurrentPlayerData manager+0xF0')
check(0x1A52026,'89 D3 49 89 F6 49 89 FF','RegisterActor ABI manager=RDI actor=RSI flag=EDX')
check(0x1A5211F,'49 8B 7F 78','RegisterActor touches roster manager+0x78')
check(0x1601A46,'48 8D 3D DB 9E A6 01','manager provider metadata slot 0x306B928')
check(0x1601A63,'48 8B 80 B8 00 00 00','Il2CppClass static_fields +0xB8')
check(0x1601A76,'4C 8B 78 30','provider manager +0x30')
check(0x1A4630B,'48 8B 5B 70','current-player state manager+0x70')
check(0x19F8D4D,'8B 87 D0 00 00 00 C3','RuntimeActor player id +0xD0')
check(0x19EE25B,'48 8B 87 08 01 00 00','RuntimeActor presentation state +0x108')
check(0x19F9AC3,'48 8B 83 10 01 00 00','RuntimeActor health wire +0x110')
check(0x1B723FC,'48 8B 87 D0 00 00 00','PlayerData state +0xD0')
check(0x1B72408,'48 8B 80 C8 00 00 00 C3','team reactive state+0xC8')
check(0x1601ACE,'48 8D 0D 6B 4A A9 01','team MethodInfo slot 0x3096540 callsite')
check(0x1601AE3,'E8 47 95 7C 00','team helper 0x1DCB02F callsite')
check(0x19B7D7B,'8B 47 20 C3','hitbox BodyPart +0x20')
check(0x19B7D84,'48 8B 47 28 C3','hitbox Geometry +0x28')
check(0x1A28D7C,'4C 8B 73 30','Geometry definition +0x30')
check(0x1A285EE,'48 8B 77 38','Geometry Transform +0x38 raycast')
check(0x1A28601,'4C 8D AC 24 00 01 00 00','Hitbox Ray stack ABI @ +0x100')
check(0x1A28841,'F2 41 0F 10 57 20','Geometry center +0x20')
check(0x1A289DF,'89 D5 48 89 F3','Threshold ABI: bool=EDX closest=RSI')
check(0x1A289E4,'4C 8D A4 24 00 01 00 00','Threshold Ray stack ABI @ +0x100')
check(0x2A66F43,'BE 02 00 00 00 E9','Camera W2S wrapper eye=2')
check(0x1A0BFC3,'41 56 53 48 83 EC 18','LateUpdate frame hook')
assert struct.unpack_from('<I',meta.read_bytes(),0)[0]==0xFAB11BAF
assert struct.unpack_from('<i',meta.read_bytes(),4)[0]==-30
assert b'6000.3.13f1 (8c4f11e4fb20)' in unity.read_bytes()
print('profile-static-re-ok')
