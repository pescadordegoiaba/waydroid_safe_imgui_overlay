// Relatorio do runtime Unity + leitura do snapshot ESP do bloco compartilhado.
// Espelha v25_port/runtime_protocol.hpp (magic 0x58353256 "V25X", versao 19).
//
// Offsets medidos no C++ real (build/probe_sizes.cpp):
//   sizeof: Control=80 Snapshot=8776 Actor=136 Bomb=32 Status=1352
//           MatchCmd=216 MatchResult=256 LogEvent=824 SharedBlock=1698288
//   off: control=24 snapshot=112 status=8888 log_events=10736
//   Actor: player_id=8 team=12 health=16 flags=20 head=36 feet=44 distance=52 name=72
//   Status: hook_bits=12 il2cpp_base=16 manager=24 camera=40
//           last_actor_count=76 snapshot_publishes=80 camera_width=84

use crate::procio;

pub const RUNTIME_MAGIC: u32 = 0x58353256;
pub const RUNTIME_VERSION: u32 = 19;
pub const MAX_ACTORS: usize = 64;

const OFF_CONTROL: u64 = 24;
const OFF_SNAPSHOT: u64 = 112;
const OFF_STATUS: u64 = 8888;
const ACTOR_SIZE: usize = 136;
const SNAPSHOT_ACTORS_OFF: usize = 40; // dentro do RuntimeSnapshot
const BOMB_OFF_IN_BLOCK: u64 = OFF_SNAPSHOT + 40 + ACTOR_SIZE as u64 * MAX_ACTORS as u64;
const STATUS_SIZE: usize = 1352;

fn le_u32(b: &[u8], o: usize) -> Option<u32> {
    if o + 4 > b.len() { return None; }
    Some(u32::from_le_bytes(b[o..o + 4].try_into().ok()?))
}
fn le_i32(b: &[u8], o: usize) -> Option<i32> {
    if o + 4 > b.len() { return None; }
    Some(i32::from_le_bytes(b[o..o + 4].try_into().ok()?))
}
fn le_u64(b: &[u8], o: usize) -> Option<u64> {
    if o + 8 > b.len() { return None; }
    Some(u64::from_le_bytes(b[o..o + 8].try_into().ok()?))
}
fn le_f32(b: &[u8], o: usize) -> Option<f32> {
    if o + 4 > b.len() { return None; }
    Some(f32::from_le_bytes(b[o..o + 4].try_into().ok()?))
}

#[derive(Clone, Debug)]
pub struct EspActor {
    pub player_id: i32,
    pub team: i32,
    pub health: i32,
    pub flags: u32,
    pub head: (f32, f32),
    pub feet: (f32, f32),
    pub distance: f32,
    pub name: String,
}

#[derive(Clone, Debug, Default)]
pub struct EspFrame {
    pub screen_w: i32,
    pub screen_h: i32,
    pub local_player_id: i32,
    pub local_team: i32,
    pub actors: Vec<EspActor>,
    pub bomb_planted: bool,
    pub bomb_screen: (f32, f32),
}

#[derive(Clone, Debug, Default)]
pub struct RuntimeInfo {
    pub shared_address: u64,
    pub block_size: u32,
    pub hook_bits: u32,
    pub il2cpp_base: u64,
    pub manager: u64,
    pub camera: u64,
    pub last_actor_count: u32,
    pub snapshot_publishes: u32,
    pub camera_width: i32,
    pub camera_height: i32,
    pub build: String,
}

fn likely_runtime(r: &procio::Region) -> bool {
    r.path.contains("libwaydroid_v25_runtime.so")
}

fn near_runtime(r: &procio::Region, lo: u64, hi: u64) -> bool {
    const PAD: u64 = 0x40000;
    if !r.readable || !r.writable {
        return false;
    }
    let plo = lo.saturating_sub(PAD);
    let phi = hi.saturating_add(PAD);
    r.end >= plo && r.start <= phi
}

fn probe_shared(pid: i32, candidate: u64, size: u32) -> bool {
    let mut head = vec![0u8; STATUS_SIZE];
    let n = procio::read_mem(pid, candidate + OFF_STATUS, &mut head);
    if n != STATUS_SIZE as i64 {
        return false;
    }
    le_u32(&head, 0) == Some(RUNTIME_MAGIC) && le_u32(&head, 4) == Some(RUNTIME_VERSION)
        && size == 1698288 // sizeof(RuntimeSharedBlock) medido
}

/// Localiza o RuntimeSharedBlock no processo (port de RuntimeBridge::locate).
pub fn locate_shared_block(pid: i32) -> Option<u64> {
    if pid <= 0 {
        return None;
    }
    let maps = procio::read_maps(pid);
    if maps.is_empty() {
        return None;
    }
    let (mut lo, mut hi, mut seen) = (u64::MAX, 0u64, false);
    for r in &maps {
        if likely_runtime(r) {
            seen = true;
            lo = lo.min(r.start);
            hi = hi.max(r.end);
        }
    }
    let mut scan_region = |r: &procio::Region| -> Option<u64> {
        if !r.readable || !r.writable || r.span() == 0 {
            return None;
        }
        const CHUNK: usize = 4096;
        const OVERLAP: usize = 256;
        let mut buf = vec![0u8; CHUNK + OVERLAP];
        let mut carry = 0usize;
        let mut addr = r.start;
        while addr < r.end {
            let want = std::cmp::min(CHUNK, (r.end - addr) as usize);
            let n = procio::read_mem(pid, addr, &mut buf[..carry + want]);
            if n <= 0 {
                carry = 0;
                addr += want as u64;
                continue;
            }
            let total = n as usize;
            let base = addr - carry as u64;
            let mut i = 0usize;
            while i + 16 <= total {
                let magic = u32::from_le_bytes(buf[i..i + 4].try_into().unwrap_or([0; 4]));
                let version = u32::from_le_bytes(buf[i + 4..i + 8].try_into().unwrap_or([0; 4]));
                let size = u32::from_le_bytes(buf[i + 8..i + 12].try_into().unwrap_or([0; 4]));
                if magic == RUNTIME_MAGIC && version == RUNTIME_VERSION && size == 1698288 {
                    let candidate = base + i as u64;
                    if probe_shared(pid, candidate, size) {
                        return Some(candidate);
                    }
                }
                i += 4;
            }
            carry = std::cmp::min(OVERLAP, total);
            if carry > 0 {
                buf.copy_within(total - carry..total, 0);
            }
            addr += want as u64;
        }
        None
    };
    for r in &maps {
        if likely_runtime(r) {
            if let Some(a) = scan_region(r) {
                return Some(a);
            }
        }
    }
    if seen {
        for r in &maps {
            if !likely_runtime(r) && near_runtime(r, lo, hi) {
                if let Some(a) = scan_region(r) {
                    return Some(a);
                }
            }
        }
    }
    // fallback controlado: rw pequenos/medios com orcamento (como o C++)
    const REGION_CAP: u64 = 8 << 20;
    const BUDGET: u64 = 64 << 20;
    let mut scanned = 0u64;
    for r in &maps {
        let span = r.span();
        if !r.readable || !r.writable || span == 0 || span > REGION_CAP || scanned + span > BUDGET {
            continue;
        }
        scanned += span;
        if let Some(a) = scan_region(r) {
            return Some(a);
        }
    }
    None
}

/// Le o frame ESP atual do bloco compartilhado.
pub fn read_esp_frame(pid: i32) -> Option<EspFrame> {
    let addr = locate_shared_block(pid)?;
    // cabecalho do snapshot (off 112): magic version size actor_count
    // timestamp(8) screen_w screen_h local_player_id local_team
    let mut head = vec![0u8; 40];
    let n = procio::read_mem(pid, addr + OFF_SNAPSHOT, &mut head);
    if n != 40 {
        return None;
    }
    if le_u32(&head, 0) != Some(RUNTIME_MAGIC) || le_u32(&head, 4) != Some(RUNTIME_VERSION) {
        return None;
    }
    let actor_count = le_u32(&head, 12).unwrap_or(0);
    let mut actors = Vec::new();
    let mut raw = vec![0u8; ACTOR_SIZE];
    let count = actor_count.min(MAX_ACTORS as u32) as usize;
    for i in 0..count {
        let a_off = addr + OFF_SNAPSHOT + SNAPSHOT_ACTORS_OFF as u64 + (i * ACTOR_SIZE) as u64;
        if procio::read_mem(pid, a_off, &mut raw) != ACTOR_SIZE as i64 {
            break;
        }
        let flags = le_u32(&raw, 20).unwrap_or(0);
        if flags & 1 == 0 {
            continue; // AF_VALID
        }
        let name_raw = &raw[72..72 + 64];
        let name_len = name_raw.iter().position(|&c| c == 0).unwrap_or(64);
        actors.push(EspActor {
            player_id: le_i32(&raw, 8).unwrap_or(0),
            team: le_i32(&raw, 12).unwrap_or(-1),
            health: le_i32(&raw, 16).unwrap_or(0),
            flags,
            head: (le_f32(&raw, 36).unwrap_or(0.0), le_f32(&raw, 40).unwrap_or(0.0)),
            feet: (le_f32(&raw, 44).unwrap_or(0.0), le_f32(&raw, 48).unwrap_or(0.0)),
            distance: le_f32(&raw, 52).unwrap_or(0.0),
            name: String::from_utf8_lossy(&name_raw[..name_len]).into_owned(),
        });
    }
    let mut bomb = vec![0u8; 32];
    let mut out = EspFrame {
        actors,
        screen_w: le_i32(&head, 24).unwrap_or(0),
        screen_h: le_i32(&head, 28).unwrap_or(0),
        local_player_id: le_i32(&head, 32).unwrap_or(0),
        local_team: le_i32(&head, 36).unwrap_or(-1),
        ..Default::default()
    };
    if procio::read_mem(pid, addr + BOMB_OFF_IN_BLOCK, &mut bomb) == 32 {
        out.bomb_planted = le_u32(&bomb, 0).unwrap_or(0) != 0;
        out.bomb_screen = (
            le_f32(&bomb, 20).unwrap_or(0.0),
            le_f32(&bomb, 24).unwrap_or(0.0),
        );
    }
    Some(out)
}

/// Le o status resumido do bloco compartilhado.
pub fn read_runtime_info(pid: i32) -> Option<RuntimeInfo> {
    let addr = locate_shared_block(pid)?;
    let mut status = vec![0u8; STATUS_SIZE];
    let n = procio::read_mem(pid, addr + OFF_STATUS, &mut status);
    if n != STATUS_SIZE as i64 {
        return None;
    }
    if le_u32(&status, 0) != Some(RUNTIME_MAGIC) || le_u32(&status, 4) != Some(RUNTIME_VERSION) {
        return None;
    }
    let build_raw = &status[STATUS_SIZE - 64..STATUS_SIZE];
    let build_len = build_raw.iter().position(|&c| c == 0).unwrap_or(64);
    let build = String::from_utf8_lossy(&build_raw[..build_len]).into_owned();
    Some(RuntimeInfo {
        shared_address: addr,
        block_size: le_u32(&status, 8).unwrap_or(0),
        hook_bits: le_u32(&status, 12).unwrap_or(0),
        il2cpp_base: le_u64(&status, 16).unwrap_or(0),
        manager: le_u64(&status, 24).unwrap_or(0),
        camera: le_u64(&status, 40).unwrap_or(0),
        last_actor_count: le_u32(&status, 76).unwrap_or(0),
        snapshot_publishes: le_u32(&status, 80).unwrap_or(0),
        camera_width: le_i32(&status, 84).unwrap_or(0),
        camera_height: le_i32(&status, 88).unwrap_or(0),
        build,
    })
}

/// Relatorio textual do runtime para CLI (--unity-runtime) e aba Diagnostico.
pub fn unity_report(pid: i32) -> String {
    let mut out = String::new();
    let maps = procio::read_maps(pid);
    if maps.is_empty() {
        return format!("PID {pid}: /proc/<pid>/maps indisponivel (root? PID host valido?).\n");
    }
    out.push_str(&format!("PID {pid}: {} regioes mapeadas.\n", maps.len()));
    let modules = procio::module_list(pid);
    let il2cpp = modules.iter().find(|(_, _, p)| p.ends_with("libil2cpp.so"));
    match il2cpp {
        Some((s, e, p)) => out.push_str(&format!("libil2cpp.so: {s:#x}-{e:#x} ({p})\n")),
        None => out.push_str("libil2cpp.so: ausente no maps.\n"),
    }
    let runtime = modules.iter().find(|(_, _, p)| p.contains("libwaydroid_v25_runtime.so"));
    match runtime {
        Some((s, e, p)) => out.push_str(&format!("runtime injetado: {s:#x}-{e:#x} ({p})\n")),
        None => out.push_str("runtime injetado: NAO presente no maps.\n"),
    }
    match read_runtime_info(pid) {
        Some(info) => {
            out.push_str(&format!(
                "shared block: {:#x} ({} bytes) | hooks={:#x} | il2cpp_base={:#x} | manager={:#x}\n",
                info.shared_address, info.block_size, info.hook_bits, info.il2cpp_base, info.manager
            ));
            out.push_str(&format!(
                "atores no ultimo snapshot: {} | publishes: {} | camera: {}x{}\n",
                info.last_actor_count, info.snapshot_publishes, info.camera_width, info.camera_height
            ));
            if !info.build.is_empty() {
                out.push_str(&format!("build: {}\n", info.build));
            }
            out.push_str("runtime: OK\n");
        }
        None => out.push_str("bloco compartilhado V25X: nao localizado (runtime nao injetado ou sessao inativa).\n"),
    }
    out
}
