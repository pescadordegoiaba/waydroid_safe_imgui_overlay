#!/usr/bin/env python3
"""Fingerprints of the installed Critical Ops x86_64 lib, Unity 6000.3.29f1."""
import hashlib, struct, sys
from pathlib import Path

IL2 = Path("/home/gullin/.local/share/waydroid/data/app/~~obpvqATvXIclsPypRkeivA==/com.criticalforceentertainment.criticalops-JltsbKZZpVNqoe8edu1t7g==/lib/x86_64/libil2cpp.so")
UNITY = IL2.with_name("libunity.so")
META = Path("/home/gullin/.hermes/cache/scratch/cops-6000.3.29f1/global-metadata.dat")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from re_x86_il2cpp import ELF64, Meta30

EXPECT_IL2 = "ac4084e4d44338733ea75c83852224811d06be2f8b83b8b171810743a2b310ab"
il2_bytes = IL2.read_bytes()
got = hashlib.sha256(il2_bytes).hexdigest()
assert got == EXPECT_IL2, got
assert il2_bytes[:5] == b"\x7fELF\x02" and il2_bytes[18:20] == struct.pack("<H", 62)
unity = UNITY.read_bytes()
assert b"6000.3.29f1 (96d2fe17529c)" in unity

elf = ELF64(IL2)

def va_off(va):
    return elf.va_to_file(va)

def read(va, n):
    o = va_off(va)
    return elf.b[o:o + n]

def check(va, pat, label):
    want = bytes.fromhex(pat)
    gotb = read(va, len(want))
    assert gotb == want, (label, hex(va), gotb.hex(), pat)
    print(f"OK {label}: {va:#x} {pat}")

def contains(va, n, pat, label):
    want = bytes.fromhex(pat)
    blob = read(va, n)
    assert want in blob, (label, hex(va), pat)
    print(f"OK {label}: {va:#x} +{blob.find(want):#x} {pat}")

def call_target(va):
    b = read(va, 5)
    assert b[0] == 0xE8, b.hex()
    disp = struct.unpack_from("<i", b, 1)[0]
    return va + 5 + disp

check(0x2B81880, "BE 02 00 00 00 E9", "W2S wrapper eye=2")
check(0x2B822F1, "50 80 3D", "Camera.main lazy getter")
check(0x2B7A2DB, "53 89 FB 48 8B 05", "set_targetFrameRate")
check(0x2B92E53, "53 89 FB 48 8B 05", "set_vSyncCount")
check(0x1AB06AC, "41 56 53 48 83 EC 18 48 89 FB 48 8B 7F 40", "LateUpdate this+0x40")
check(0x1B870A7, "48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 C8 00 00 00 C3", "team state+0xA8 reactive+0xC8")
check(0x1ECDE25, "55 48 89 E5 41 57 41 56 41 55 41 54 53 48 83 EC 28 49 89 D7", "reactive MethodInfo in RDX")
contains(0x1A5D102, 0x40, "4C 8D AC 24 00 01 00 00", "raycast Ray stack +0x100")
contains(0x1A5D102, 0x20, "48 8B 77 38", "raycast Geometry+0x38")
contains(0x1A5D102, 0x280, "F2 41 0F 10 57 20", "raycast Geometry center +0x20")
contains(0x1A5CDC3, 0x40, "4C 8D A4 24 00 01 00 00", "threshold Ray stack +0x100")
assert call_target(0x2B82302) == 0x13F3983
print("OK metadata init from Camera.main: 0x13f3983")
audio = read(0x1721FBB, 0x80)
calls = []
for i in range(len(audio) - 5):
    if audio[i] == 0xE8:
        disp = struct.unpack_from("<i", audio, i + 1)[0]
        calls.append(0x1721FBB + i + 5 + disp)
assert 0x2BC30E8 in calls, [hex(c) for c in calls]
print("OK audio calls GameObject.get_transform 0x2bc30e8")

# roster / ator / posicao / player id / hitbox (6000.3.29f1)
check(0x1B44E30, "48 8B 7F 70 48 85 FF 74 07 31 F6 E9", "get_actors thunk manager+0x70")
check(0x1B56016, "41 56 53 50 48 89 FB 80 3D", "get_current")
check(0x1B5313E, "41 56 53 48 83 EC 18 49 89 FE", "get_current_player_data")
check(0x1B506E5, "53 48 89 FB 80 3D", "get_current_player_id state+0x88")
check(0x1B80044, "F2 0F 10 87 B8 02 00 00 F3 0F 10 8F C0 02 00 00 C3", "actor position +0x2B8/+0x2C0")
check(0x1B870A7, "48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 C8 00 00 00 C3", "team state+0xA8 reactive+0xC8")
check(0x1B77C21, "53 48 8B 87 38 01 00 00 48 85 C0 74 1A 48 8B 7F 60", "actor PlayerData +0x138 / manager +0x60")
contains(0x1B55B08, 0x120, "4C 8B BA 10 01 00 00", "hitbox owner array +0x110")
contains(0x1B55B08, 0x200, "49 8B 7C 24 28", "hitbox entry geometry +0x28")
contains(0x1B55B08, 0x200, "41 8B 6C 24 20", "hitbox entry bodypart +0x20")
slot_bytes = read(0x319F888, 8)
assert any(slot_bytes), "provider slot vazio em 0x319f888"
print(f"OK manager provider slot 0x319f888 = {slot_bytes.hex()}")

# nome / vida / morte / transforms (6000.3.29f1)
check(0x1B9A6B2, "48 8B 87 A8 00 00 00 48 85 C0 74 05 48 8B 40 30 C3", "nickname state+0x30")
check(0x1B9AB37, "48 8B 87 A8 00 00 00 48 85 C0 74 05 48 8B 40 68 C3", "health state+0x68")
check(0x1B9ADD5, "48 8B 87 A8 00 00 00 48 85 C0 74 08 48 8B 80 E8 00 00 00 C3", "isDead state+0xE8")
check(0x1B7CAF5, "49 8B BF E0 00 00 00", "actor root Transform +0xE0")
check(0x1B7CAD3, "49 8B BE 70 01 00 00", "actor head Transform +0x170")
check(0x2BD059A, "41 56 53 48 83 EC 18 49 89 FE 80 3D", "Transform.get_position")
check(0x17E8445, "55 41 56 53 48 83 EC 10 48 89 FB", "MatchManager..ctor")
check(0x17E4425, "55 53 50 89 F5 48 89 FB", "MatchManager.StartMatchmaking")
check(0x1B53B52, "55 41 57 41 56 41 55 41 54 53 48 81 EC C8 00 00 00", "register actor (map Add caller)")
check(0x1B4DB0C, "55 48 89 E5 41 57 41 56 41 55 41 54 53 48 81 EC C8 01 00 00", "spread apply")
check(0x1B4DE32, "F3 41 0F 10 44 24 7C", "spread semi-angle load (patch site)")
for slot, want in ((0x31CB830, 0xC0010D7F), (0x31CB870, 0xC0010D8F), (0x31CB7F8, 0xC0010D71)):
    q = struct.unpack_from("<Q", read(slot, 8))[0]
    assert q == want, (hex(slot), hex(q), hex(want))
    print(f"OK slot {slot:#x} = {q:#x}")

class Meta40(Meta30):
    def __init__(self, path):
        self.path = Path(path)
        self.b = self.path.read_bytes()
        self.version = struct.unpack_from("<i", self.b, 4)[0]
        self.tbl = [struct.unpack_from("<III", self.b, 8 + i * 12) for i in range(31)]
        self.str_off, self.str_size, _ = self.tbl[2]
        self.image_off, self.image_size, _ = self.tbl[14]
        self.image_rows = self.image_size // 36
        self.field_off, self.field_size, _ = self.tbl[28]
        self.field_rows = self.field_size // 10
        self.method_off, self.method_size, _ = self.tbl[29]
        self.method_rows = self.method_size // 30
        self.type_off, self.type_size, _ = self.tbl[27]
        self.type_rows = self.type_size // 76

meta = Meta40(META)
assert meta.version == -40
expected = {
    ("UnityEngine", "Camera", "get_main"): 0x2B822F1,
    ("UnityEngine", "Camera", "get_pixelWidth"): 0x2B80250,
    ("UnityEngine", "Camera", "get_pixelHeight"): 0x2B802E4,
    ("UnityEngine", "Transform", "get_position"): 0x2BD059A,
    ("UnityEngine", "Transform", "get_worldToLocalMatrix"): 0x2BD102F,
    ("UnityEngine", "Transform", "TransformPoint"): 0x2BD1B67,
    ("UnityEngine", "GameObject", "get_transform"): 0x2BC30E8,
    ("UnityEngine", "Application", "set_targetFrameRate"): 0x2B7A2DB,
    ("UnityEngine", "QualitySettings", "set_vSyncCount"): 0x2B92E53,
}
for (ns, typ, meth), rva in expected.items():
    found = meta.find_method(ns, typ, meth)
    assert len(found) == 1, (ns, typ, meth, len(found))
    t, m, im = found[0]
    got_rva, _, _ = elf.method_rva(im["name"], m["token"])
    assert got_rva == rva, (meth, hex(got_rva), hex(rva))
    print(f"OK codegen {ns}.{typ}.{meth}: {rva:#x}")
w2s = meta.find_method("UnityEngine", "Camera", "WorldToScreenPoint")
one = [m for t, m, im in w2s if m["parameter_count"] == 1]
assert len(one) == 1
rva, _, _ = elf.method_rva("UnityEngine.CoreModule.dll", one[0]["token"])
assert rva == 0x2B81880
print("OK codegen Camera.WorldToScreenPoint(Vector3): 0x2b81880")
print("OFFSETS_6000_3_29=PASS")
