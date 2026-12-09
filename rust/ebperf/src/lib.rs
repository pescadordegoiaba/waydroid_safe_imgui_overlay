// ebperf — scanner de memória do Estilo BR em Rust (sem deps externas).
//
// Substitui as varreduras que travavam a GUI do overlay:
//   1) scan de instâncias (varre rw do processo por objetos cujo header[0]==klass)
//   2) descoberta da mailbox da bridge (magic scan em libebbridge.so)
// Lê /proc/<pid>/mem com read_at (posicional, thread-safe, um fd por thread).
//
// ABI C:
//   int64_t eb_scan_instances(int32_t pid, uint64_t klass, uint32_t cap, uint64_t* out)
//       -> número de hits escritos (<= cap), ou -1 em erro
//   uint64_t eb_find_mailbox(int32_t pid) -> endereço da mailbox (0 se ausente)
//   int32_t eb_read_batch(int32_t pid, const uint64_t* addrs, uint32_t n,
//                         const uint32_t* sizes, uint8_t* out) -> endereços lidos com sucesso

use std::fs::File;
use std::os::unix::fs::FileExt;
use std::sync::Mutex;

const MAGIC: u64 = 0xEB5BB001;
const MAILBOX_SIZE: usize = 72;

struct Region {
    start: u64,
    end: u64,
    writable: bool,
}

fn read_maps(pid: i32) -> Vec<Region> {
    let mut out = Vec::new();
    if let Ok(text) = std::fs::read_to_string(format!("/proc/{pid}/maps")) {
        for line in text.lines() {
            let mut parts = line.split_whitespace();
            let range = match parts.next() {
                Some(r) => r,
                None => continue,
            };
            let perms = match parts.next() {
                Some(p) => p,
                None => continue,
            };
            let mut it = range.splitn(2, '-');
            let start = match it.next().and_then(|s| u64::from_str_radix(s, 16).ok()) {
                Some(v) => v,
                None => continue,
            };
            let end = match it.next().and_then(|s| u64::from_str_radix(s, 16).ok()) {
                Some(v) => v,
                None => continue,
            };
            if end <= start || end - start > (1u64 << 30) {
                continue;
            }
            out.push(Region {
                start,
                end,
                writable: perms.len() > 1 && perms.as_bytes()[1] == b'w',
            });
        }
    }
    out
}

fn valid_pid_addr(a: u64) -> bool {
    a > 0x1000 && a < (1u64 << 47)
}

fn read_u64(mem: &File, addr: u64) -> Option<u64> {
    let mut b = [0u8; 8];
    mem.read_exact_at(&mut b, addr).ok()?;
    Some(u64::from_le_bytes(b))
}

/// Lê um chunk; perto de páginas não mapeadas tenta tamanho decrescente.
fn read_chunk(mem: &File, addr: u64, buf: &mut [u8]) -> bool {
    let mut len = buf.len();
    while len >= 64 {
        match mem.read_at(&mut buf[..len], addr) {
            Ok(n) if n == len => return true,
            Ok(_) => return true, // parcial: aceita
            Err(_) => len /= 2,
        }
    }
    false
}

fn scan_region(mem: &File, region: &Region, klass: u64, hits: &mut Vec<u64>) {
    const CHUNK: usize = 16 << 20; // 16 MB
    let size = (region.end - region.start) as usize;
    let mut buf = vec![0u8; CHUNK.min(size)];
    let mut off = 0usize;
    while off < size {
        let take = CHUNK.min(size - off);
        let addr = region.start + off as u64;
        if !read_chunk(mem, addr, &mut buf[..take]) {
            return;
        }
        let n = take / 8;
        for i in 0..n {
            let mut v = [0u8; 8];
            v.copy_from_slice(&buf[i * 8..i * 8 + 8]);
            if u64::from_le_bytes(v) != klass {
                continue;
            }
            let obj = addr + (i * 8) as u64;
            // sanity: monitor (obj+8) não pode ser ponteiro de classe com nome
            if let Some(m2) = read_u64(mem, obj + 8) {
                if valid_pid_addr(m2) {
                    if let Some(nm) = read_u64(mem, m2 + 0x10) {
                        if valid_pid_addr(nm) {
                            let mut sbuf = [0u8; 40];
                            if mem.read_at(&mut sbuf, nm).is_ok() {
                                if let Some(z) = sbuf.iter().position(|&c| c == 0) {
                                    if z > 0
                                        && sbuf[..z]
                                            .iter()
                                            .all(|&c| c.is_ascii_alphanumeric() || c == b'_')
                                    {
                                        continue; // tabela de usages
                                    }
                                }
                            }
                        }
                    }
                }
            }
            hits.push(obj);
            if hits.len() >= 512 {
                return;
            }
        }
        off += take;
    }
}

#[no_mangle]
pub extern "C" fn eb_scan_instances(pid: i32, klass: u64, cap: u32, out: *mut u64) -> i64 {
    if klass <= 0x1000 || cap == 0 || out.is_null() {
        return -1;
    }
    let mem = match File::open(format!("/proc/{pid}/mem")) {
        Ok(f) => f,
        Err(_) => return -1,
    };
    let regions = read_maps(pid);
    let writable: Vec<&Region> = regions.iter().filter(|r| r.writable).collect();

    // paraleliza por região com scoped threads (std, sem dependências)
    let collected: Mutex<Vec<u64>> = Mutex::new(Vec::new());
    std::thread::scope(|scope| {
        for r in &writable {
            let mem_ref = &mem;
            let collected_ref = &collected;
            scope.spawn(move || {
                let mut hits = Vec::new();
                scan_region(mem_ref, r, klass, &mut hits);
                if !hits.is_empty() {
                    if let Ok(mut g) = collected_ref.lock() {
                        g.extend_from_slice(&hits);
                    }
                }
            });
        }
    });
    let hits = collected.into_inner().unwrap_or_default();
    let cap = cap as usize;
    let n = hits.len().min(cap);
    let out_slice = unsafe { std::slice::from_raw_parts_mut(out, cap) };
    out_slice[..n].copy_from_slice(&hits[..n]);
    n as i64
}

#[no_mangle]
pub extern "C" fn eb_find_mailbox(pid: i32) -> u64 {
    let mem = match File::open(format!("/proc/{pid}/mem")) {
        Ok(f) => f,
        Err(_) => return 0,
    };
    let magic_bytes = MAGIC.to_le_bytes();
    let regions = read_maps(pid);
    for r in &regions {
        if !r.writable {
            continue;
        }
        let size = (r.end - r.start) as usize;
        if size > (16usize << 20) || size < MAILBOX_SIZE {
            continue;
        }
        let mut buf = vec![0u8; size];
        if !read_chunk(&mem, r.start, &mut buf) {
            continue;
        }
        let mut i = 0usize;
        while i + MAILBOX_SIZE <= size {
            if buf[i..i + 4] == magic_bytes[..4] {
                let ver = u32::from_le_bytes([buf[i + 4], buf[i + 5], buf[i + 6], buf[i + 7]]);
                if ver == 1 {
                    return r.start + i as u64;
                }
            }
            i += 4;
        }
    }
    0
}

/// Leitura em lote: N endereços numa só travessia FFI (evita N chamadas
/// cross-language por frame no Explorer).
#[no_mangle]
pub extern "C" fn eb_read_batch(
    pid: i32,
    addrs: *const u64,
    addrs_len: u32,
    sizes: *const u32,
    out_buf: *mut u8,
) -> i32 {
    if addrs.is_null() || sizes.is_null() || out_buf.is_null() || addrs_len == 0 {
        return -1;
    }
    let mem = match File::open(format!("/proc/{pid}/mem")) {
        Ok(f) => f,
        Err(_) => return -1,
    };
    let addrs = unsafe { std::slice::from_raw_parts(addrs, addrs_len as usize) };
    let sizes = unsafe { std::slice::from_raw_parts(sizes, addrs_len as usize) };
    let mut cursor = 0usize;
    let mut ok_count = 0i32;
    for (i, &a) in addrs.iter().enumerate() {
        let sz = sizes[i] as usize;
        let dst = unsafe { std::slice::from_raw_parts_mut(out_buf.add(cursor), sz) };
        if mem.read_exact_at(dst, a).is_ok() {
            ok_count += 1;
        } else {
            for b in dst.iter_mut() {
                *b = 0;
            }
        }
        cursor += sz;
    }
    ok_count
}
