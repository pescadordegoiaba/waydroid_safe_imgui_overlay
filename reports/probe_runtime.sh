#!/usr/bin/env bash
# reports/probe_runtime.sh — coleta READ-ONLY do runtime V26 (x86_64, Unity 6000.3.29f1)
#
# Roda como root (host com sudo, ou `waydroid shell` como root). Nao escreve no
# processo do jogo, nao altera /proc, nao toca em APK/binary/overlay. A unica
# escrita e o diretorio de saida em reports/ (ou $PROBE_OUT).
#
# Uso:
#   sudo reports/probe_runtime.sh                  # auto-detecta PID
#   sudo reports/probe_runtime.sh --pid 89375
#   sudo PROBE_OUT=/tmp/probe reports/probe_runtime.sh --samples 3
#
# Coleta: maps, logcat V25_X86_RUNTIME, crash buffer/tombstones, bloco
# compartilhado (contadores, control, snapshot, status), e duas amostras do
# snapshot para provar se a posicao publicada anda ou congela.
set -uo pipefail

PKG="${PROBE_PKG:-com.criticalforceentertainment.criticalops}"
SAMPLES=2
PID=""
OUT="${PROBE_OUT:-$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/probe_runtime_$(date +%Y%m%d-%H%M%S)}"

while [ $# -gt 0 ]; do
  case "$1" in
    --pid) PID="$2"; shift 2 ;;
    --samples) SAMPLES="$2"; shift 2 ;;
    --out) OUT="$2"; shift 2 ;;
    -h|--help) sed -n '2,16p' "$0"; exit 0 ;;
    *) echo "arguimento desconhecido: $1" >&2; exit 2 ;;
  esac
done

say(){ printf '%s\n' "$*"; }
die(){ printf 'ERRO: %s\n' "$*" >&2; exit 1; }

[ "$(id -u)" = "0" ] || {
  say "Este probe precisa de root para ler /proc/<pid>/mem e o logcat do device."
  say "Sem root, rode apenas a parte estatica: tools/run_runtime_publish_sim_v26.sh"
  die "root ausente (sudo pede senha neste ambiente)"
}

mkdir -p "$OUT" || die "nao consegui criar $OUT"
LOG="$OUT/probe.log"
exec > >(tee -a "$LOG") 2>&1

say "== probe_runtime V26 =="
say "data=$(date -Is) host=$(uname -srm) uid=$(id -u)"
say "pkg=$PKG out=$OUT"

# ---------------------------------------------------------------- PID
if [ -z "$PID" ]; then
  PID="$(pidof "$PKG" 2>/dev/null | awk '{print $1}')"
fi
if [ -z "$PID" ]; then
  for d in /proc/[0-9]*; do
    [ -r "$d/cmdline" ] || continue
    if tr '\0' ' ' < "$d/cmdline" 2>/dev/null | grep -q "$PKG"; then PID="${d#/proc/}"; break; fi
  done
fi
[ -n "$PID" ] && [ -d "/proc/$PID" ] || die "processo de $PKG nao encontrado (jogo aberto? root no mesmo namespace?)"
say "pid=$PID uid_proc=$(awk '/^Uid:/{print $2}' /proc/$PID/status 2>/dev/null)"

# ---------------------------------------------------------------- maps
MAPS="$OUT/maps.txt"
cp "/proc/$PID/maps" "$MAPS" 2>/dev/null || die "/proc/$PID/maps inacessivel"
say ""
say "-- maps relevantes --"
grep -E 'libil2cpp\.so|libunity\.so|libwaydroid_v25_runtime\.so' "$MAPS" | sed -n '1,40p'
LIBIL2CPP="$(awk '/libil2cpp\.so/{print $6; exit}' "$MAPS")"
RUNTIME_SO="$(awk '/libwaydroid_v25_runtime\.so/{print $6; exit}' "$MAPS")"
say "libil2cpp=$LIBIL2CPP"
say "runtime_so=$RUNTIME_SO"
if [ -n "$LIBIL2CPP" ] && [ -r "$LIBIL2CPP" ]; then sha256sum "$LIBIL2CPP"; fi
if [ -n "$RUNTIME_SO" ] && [ -r "$RUNTIME_SO" ]; then sha256sum "$RUNTIME_SO"; fi

# ---------------------------------------------------------------- logcat
say ""
say "-- logcat V25_X86_RUNTIME (ultimas 400 linhas) --"
if command -v logcat >/dev/null 2>&1; then
  logcat -d -v threadtime -s V25_X86_RUNTIME:V 2>/dev/null | tail -400 > "$OUT/logcat_runtime.txt"
  wc -l < "$OUT/logcat_runtime.txt" | sed 's/^/linhas: /'
  grep -E 'HOOK|INSTALL|TELEMETRY|REBUILD|LIFECYCLE|ANOMALY|CONTROL|POLICY|MATCH' "$OUT/logcat_runtime.txt" | tail -40
  say ""
  say "-- crash buffer --"
  logcat -d -b crash -v threadtime 2>/dev/null | tail -120 > "$OUT/logcat_crash.txt"
  tail -30 "$OUT/logcat_crash.txt"
  say ""
  say "-- tombstones recentes --"
  ls -t /data/tombstones 2>/dev/null | head -3
  T="$(ls -t /data/tombstones/tombstone_* 2>/dev/null | head -1)"
  if [ -n "$T" ] && [ -r "$T" ]; then
    cp "$T" "$OUT/" 2>/dev/null
    grep -E 'signal|pid:|uid:|Cmdline|backtrace|#0[0-9]' "$T" | head -40
  fi
else
  say "logcat ausente neste namespace (rode dentro do device: waydroid shell)"
fi

# ---------------------------------------------------------------- shared block
say ""
say "-- bloco compartilhado: contadores + 2 amostras --"
python3 - "$PID" "$SAMPLES" "$OUT" <<'PY'
import os,sys,struct,time,json
pid=int(sys.argv[1]); samples=int(sys.argv[2]); out=sys.argv[3]
MEM=f"/proc/{pid}/mem"
try: fd=os.open(MEM,os.O_RDONLY)
except OSError as e:
    print(f"ERRO: /proc/{pid}/mem inacessivel ({e}). Rode como root no namespace do jogo.")
    sys.exit(3)

MAGIC=0x58353256; VERSION=19
BLOCK=1698288                 # sizeof(RuntimeSharedBlock), V26 x86_64
OFF_CTRL_REV=16; OFF_CTRL=24; OFF_SNAP_REV=104; OFF_SNAP=112
OFF_ST=8888; OFF_LOGSEQ=10728; OFF_LOGEV=10736

def rd(addr,n):
    try: b=os.pread(fd,n,addr)
    except OSError: return None
    return b if len(b)==n else None
def u32(a,o): b=rd(a+o,4); return None if b is None else struct.unpack('<I',b)[0]
def i32(a,o): b=rd(a+o,4); return None if b is None else struct.unpack('<i',b)[0]
def u64(a,o): b=rd(a+o,8); return None if b is None else struct.unpack('<Q',b)[0]
def f32(a,o): b=rd(a+o,4); return None if b is None else struct.unpack('<f',b)[0]
def vec3(a,o):
    b=rd(a+o,12); return None if b is None else struct.unpack('<fff',b)
def vec2(a,o):
    b=rd(a+o,8); return None if b is None else struct.unpack('<ff',b)
def cstr(a,o,n=64):
    b=rd(a+o,n)
    if b is None: return None
    return b.split(b'\0')[0].decode('utf-8','replace')

HDR=struct.pack('<III',MAGIC,VERSION,BLOCK)
def scan_region(lo,hi):
    # chunk + find: 8-byte alinhado, sem 12M de preads
    CH=1<<20; addr=lo
    while addr<hi:
        n=min(CH,hi-addr); b=rd(addr,n)
        if not b: return 0
        i=b.find(HDR)
        while i!=-1:
            a=addr+i
            if a%8==0:
                st=rd(a+OFF_ST,16)
                if st and struct.unpack('<II',st[:8])==(MAGIC,VERSION): return a
            i=b.find(HDR,i+1)
        addr+=n
    return 0
def find_block():
    maps=[l.split() for l in open(f"/proc/{pid}/maps")]
    # 1) regiao RW nomeada da propria runtime .so
    for m in maps:
        path=m[-1] if len(m)>5 else ''
        if 'libwaydroid_v25_runtime.so' not in path or not m[1].startswith('rw'): continue
        lo,hi=[int(x,16) for x in m[0].split('-')]
        a=scan_region(lo,hi)
        if a: return a
    # 2) scan RW pequeno/medio (mesmo criterio do RuntimeBridge::locate)
    budget=96*1024*1024; scanned=0
    for m in maps:
        perm=m[1]; path=m[-1] if len(m)>5 else ''
        if not perm.startswith('rw'): continue
        if 'libwaydroid' in path or 'libil2cpp' in path or 'libunity' in path: continue
        lo,hi=[int(x,16) for x in m[0].split('-')]
        span=hi-lo
        if not span or span>24*1024*1024 or scanned+span>budget: continue
        scanned+=span
        a=scan_region(lo,hi)
        if a: return a
    return 0

base=find_block()
if not base:
    print("ERRO: bloco compartilhado nao localizado (runtime nao injetado ou overlay nao conectado).")
    sys.exit(4)
print(f"shared_block=0x{base:x}")
json.dump({"shared_block":base},open(os.path.join(out,"block_addr.json"),"w"))

def snap(a):
    return {
      "snapshot_revision": u64(a,OFF_SNAP_REV),
      "snap.magic":u32(a,OFF_SNAP+0), "snap.version":u32(a,OFF_SNAP+4),
      "snap.size":u32(a,OFF_SNAP+8), "snap.actor_count":u32(a,OFF_SNAP+12),
      "snap.timestamp_ms":u64(a,OFF_SNAP+16),
      "snap.screen":(i32(a,OFF_SNAP+24),i32(a,OFF_SNAP+28)),
      "snap.local_player_id":i32(a,OFF_SNAP+32), "snap.local_team":i32(a,OFF_SNAP+36),
      "actors":[{ "actor":u64(a,OFF_SNAP+40+i*136),
                  "player_id":i32(a,OFF_SNAP+40+i*136+8),
                  "team":i32(a,OFF_SNAP+40+i*136+12),
                  "health":i32(a,OFF_SNAP+40+i*136+16),
                  "flags":u32(a,OFF_SNAP+40+i*136+20),
                  "world":vec3(a,OFF_SNAP+40+i*136+24),
                  "head":vec2(a,OFF_SNAP+40+i*136+36),
                  "feet":vec2(a,OFF_SNAP+40+i*136+44),
                  "depth":f32(a,OFF_SNAP+40+i*136+52),
                  "distance":f32(a,OFF_SNAP+40+i*136+56),
                  "name":cstr(a,OFF_SNAP+40+i*136+72) } for i in range(0,4)],
    }
def status(a):
    st=OFF_ST
    return {
      "hook_bits":hex(u32(a,st+12) or 0), "manager":hex(u64(a,st+24) or 0),
      "current_actor":hex(u64(a,st+32) or 0), "camera":hex(u64(a,st+40) or 0),
      "last_frame_ms":u64(a,st+48), "last_snapshot_ms":u64(a,st+56),
      "roster":u32(a,st+64), "considered":u32(a,st+68), "projected":u32(a,st+72),
      "actors":u32(a,st+76), "snapshot_publishes":u32(a,st+80),
      "camera_wh":(i32(a,st+84),i32(a,st+88)), "esp_error":i32(a,st+92),
      "last_error":i32(a,st+96), "control_flags":hex(u64(a,st+104) or 0),
      "manager_source":u32(a,st+120),
      "calls":{ "get_actors":u32(a,st+124),"get_current":u32(a,st+128),
                "late_update":u32(a,st+136),"hit_ray":u32(a,st+140),
                "hit_threshold":u32(a,st+144)},
      "policy_entries":u32(a,st+168), "hitbox_seen":u32(a,st+172),
      "geom_seen":u32(a,st+176), "bodypart_mask":hex(u32(a,st+180) or 0),
      "policy_misses":u32(a,st+184), "expanded_hits":u32(a,st+188),
      "rebuild_calls":u32(a,st+1136), "lifecycle_changes":u32(a,st+1148),
      "anomalies":u32(a,st+1144), "native_policy_clears":u32(a,st+1176),
      "sound":(u32(a,st+272),u32(a,st+276)), "build":cstr(a,st+1284,32),
    }
def ctrl(a):
    return {"magic":u32(a,OFF_CTRL+0),"version":u32(a,OFF_CTRL+4),"size":u32(a,OFF_CTRL+8),
            "hitbox_mode":u32(a,OFF_CTRL+12),"flags":hex(u64(a,OFF_CTRL+16) or 0),
            "scales":(f32(a,OFF_CTRL+24),f32(a,OFF_CTRL+28),f32(a,OFF_CTRL+32)),
            "max_distance":f32(a,OFF_CTRL+36),"team_mode":i32(a,OFF_CTRL+40),
            "show_unknown":u32(a,OFF_CTRL+44)}

print("control:",json.dumps(ctrl(base)))
print("status:",json.dumps(status(base)))
print("snapshot[0]:",json.dumps(snap(base)))

# objetos do jogo: actor -> PlayerData(+0x138), Transform raiz(+0xE0)/cabeca(+0x170),
# cache Vector3 (+0x2B8), dono de hitboxes (manager+0x48 -> +0x110)
def deref(p,o,label):
    if not p: return None
    b=u64(p+o)
    return {"label":label,"at":hex(p+o),"ptr":hex(b or 0)}

def timer_probe(a):
    rec={"roster":u32(a,OFF_ST+64)}
    mgr=u64(a,OFF_ST+24)
    if mgr and 0x10000<mgr<0x800000000000:
        owners=deref(mgr,0x48,"manager.hitbox_owners")
        os_=u64(mgr+0x48) if owners else 0
        if os_:
            ob=rd(os_,0x18)
            if ob:
                od,oln=struct.unpack('<QQ',ob); rec["owners_span"]={"data":hex(od),"len":oln}
                for j in range(min(oln,3)):
                    op=u64(od+8*j) if od else 0
                    eo={"owner":hex(op or 0)}
                    if op:
                        hb=u64(op+0x110)
                        eo["hitboxes"]=hex(hb or 0)
                        if hb:
                            b2=rd(hb,0x18)
                            if b2:
                                hd,hln=struct.unpack('<QQ',b2); eo["hb_len"]=hln
                                if hd and hln:
                                    en=u64(hd)
                                    if en:
                                        eo["entry0_geo"]=hex(u64(en+0x28) or 0)
                                        geo=u64(en+0x28)
                                        if geo: eo["geo_tr"]=hex(u64(geo+0x38) or 0)
                    rec[f"owner{j}"]=eo
        rec["owners"]=owners
        sp=rd(mgr+0x70,16)
        if sp:
            data,ln=struct.unpack('<QQ',sp); rec["roster_span"]={"data":hex(data),"len":ln}
            for i in range(min(ln,3)):
                ap=u64(data+8*i) if data else 0
                e={"actor":hex(ap or 0)}
                if ap: 
                    e["player_data"]=deref(ap,0x138,"actor.player_data")
                    e["root_tr"]=deref(ap,0xE0,"actor.root_transform")
                    e["head_tr"]=deref(ap,0x170,"actor.head_transform")
                    e["cached_pos"]=vec3(ap,0x2B8)
                    tr=u64(ap+0xE0)
                    if tr: e["root_native"]=hex(u64(tr+0x10) or 0)
                    tr=u64(ap+0x170)
                    if tr: e["head_native"]=hex(u64(tr+0x10) or 0)
                rec[f"actor{i}"]=e
    return rec

prev=None
for k in range(int(samples)):
    print("")
    print(f"-- amostra {k+1}/{samples} --")
    s=snap(base); stt=status(base)
    now=stt.get("last_snapshot_ms") or 0
    print("snapshot_rev=%s actor_count=%s ts=%s publishes=%s esp_err=%s" % (
        s["snapshot_revision"],s["snap.actor_count"],s["snap.timestamp_ms"],
        stt["snapshot_publishes"],stt["esp_error"]))
    for i,ac in enumerate(s["actors"]):
        if ac["actor"]: print("  actor[%d] id=%s team=%s flags=0x%x world=%s head=%s feet=%s name=%r" % (
            i,ac["player_id"],ac["team"],ac["flags"],ac["world"],ac["head"],ac["feet"],ac["name"]))
    print("objetos:",json.dumps(timer_probe(base)))
    if prev:
        d_pub=(stt["snapshot_publishes"] or 0)-(prev[1]["snapshot_publishes"] or 0)
        print("DELTA publishes=%d snap_ts_delta=%d" % (d_pub,(s["snap.timestamp_ms"] or 0)-(prev[0]["snap.timestamp_ms"] or 0)))
        moved=False
        for i in range(4):
            a0=prev[0]["actors"][i]; a1=s["actors"][i]
            if a0["actor"] and a0["head"] and a1["head"]:
                if any(abs(x-y)>0.5 for x,y in zip(a0["head"],a1["head"])) or \
                   any(abs(x-y)>0.5 for x,y in zip(a0["feet"],a1["feet"])): moved=True
        print("VEREDITO: publish=%s posicao_publicada=%s" % (
            "VIVA" if d_pub>0 else "PARADA",
            "ANDANDO" if moved else "CONGELADA"))
        if d_pub==0: print("  -> runtime nao publica: gate de controle/manager. Ver control/esp_error acima.")
        elif not moved: print("  -> publica mas a posicao nao anda: fonte de posicao (actor+0xE0/+0x170) e o defeito.")
        else: print("  -> runtime OK: o defeito esta no lado do overlay (desenho/staleness).")
    prev=(s,stt)
    if k+1<int(samples): time.sleep(1.2)

print("")
print(f"saida: {out}")
PY

say ""
say "-- resumo --"
say "maps.......: $MAPS"
say "logcat.....: $OUT/logcat_runtime.txt"
say "crash......: $OUT/logcat_crash.txt"
say "bloco......: $OUT/block_addr.json"
say "OK (read-only no jogo)"