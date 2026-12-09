// Acesso a /proc/<pid>/maps e /proc/<pid>/mem. Leitura posicional (pread/pwrite
// via std::os::unix::fs::FileExt), um File por chamada e thread-safe.

use std::fs::File;
use std::os::unix::fs::FileExt;
use std::sync::Mutex;

#[derive(Clone, Debug)]
pub struct Region {
    pub start: u64,
    pub end: u64,
    pub file_offset: u64,
    pub readable: bool,
    pub writable: bool,
    pub path: String,
}

impl Region {
    pub fn span(&self) -> u64 {
        self.end.saturating_sub(self.start)
    }
    pub fn is_named(&self) -> bool {
        !self.path.is_empty()
    }
}

pub fn read_maps(pid: i32) -> Vec<Region> {
    let text = match std::fs::read_to_string(format!("/proc/{pid}/maps")) {
        Ok(t) => t,
        Err(_) => return Vec::new(),
    };
    let mut out = Vec::new();
    for line in text.lines() {
        // start-end perms offset dev inode path
        let mut parts = line.split_whitespace();
        let range = match parts.next() {
            Some(r) => r,
            None => continue,
        };
        let perms = match parts.next() {
            Some(p) => p,
            None => continue,
        };
        let offset = parts.next().and_then(|s| u64::from_str_radix(s, 16).ok()).unwrap_or(0);
        // ignora dev/inode; o resto (se houver) e o caminho
        let rest: &str = match line.find(perms) {
            Some(p) => {
                let after = &line[p + perms.len()..];
                after.trim_start()
            }
            None => continue,
        };
        // apos perms vem offset dev inode [path]; remove offset dev inode
        let mut it = rest.splitn(4, ' ');
        let _ = it.next(); // offset ja lido
        let _ = it.next(); // dev
        let _ = it.next(); // inode
        let path = it.next().unwrap_or("").trim().to_string();
        let mut rit = range.splitn(2, '-');
        let start = match rit.next().and_then(|s| u64::from_str_radix(s, 16).ok()) {
            Some(v) => v,
            None => continue,
        };
        let end = match rit.next().and_then(|s| u64::from_str_radix(s, 16).ok()) {
            Some(v) => v,
            None => continue,
        };
        if end <= start {
            continue;
        }
        out.push(Region {
            start,
            end,
            file_offset: offset,
            readable: perms.starts_with('r'),
            writable: perms.len() > 1 && perms.as_bytes()[1] == b'w',
            path,
        });
    }
    out
}

// Cache de fds por pid: evita reabrir /proc/<pid>/mem a cada leitura.
struct FdCache {
    pid: i32,
    file: Option<File>,
}

static FD_CACHE: Mutex<Option<FdCache>> = Mutex::new(None);

fn mem_file(pid: i32) -> Option<File> {
    let mut guard = FD_CACHE.lock().ok()?;
    if let Some(cache) = guard.as_ref() {
        if cache.pid == pid {
            if let Some(f) = cache.file.as_ref() {
                return f.try_clone().ok();
            }
        }
    }
    // read+write: try_clone herda o modo, e File::open (r-only) faz toda
    // escrita falhar com EBADF — foi exatamente o bug do self-test.
    let f = std::fs::OpenOptions::new()
        .read(true)
        .write(true)
        .open(format!("/proc/{pid}/mem"))
        .or_else(|_| File::open(format!("/proc/{pid}/mem")))
        .ok()?;
    let clone = f.try_clone().ok()?;
    *guard = Some(FdCache { pid, file: Some(clone) });
    Some(f)
}

pub fn invalidate_fd_cache() {
    if let Ok(mut guard) = FD_CACHE.lock() {
        *guard = None;
    }
}

/// Le `len` bytes em `addr`. Retorna bytes lidos (>=0) ou -1.
pub fn read_mem(pid: i32, addr: u64, buf: &mut [u8]) -> i64 {
    if pid <= 0 || addr == 0 {
        return -1;
    }
    let f = match mem_file(pid) {
        Some(f) => f,
        None => return -1,
    };
    match f.read_exact_at(buf, addr) {
        Ok(()) => buf.len() as i64,
        Err(_) => {
            // leitura parcial byte a byte (fim de regiao)
            let mut n = 0i64;
            for (i, b) in buf.iter_mut().enumerate() {
                match f.read_exact_at(std::slice::from_mut(b), addr + i as u64) {
                    Ok(()) => n += 1,
                    Err(_) => break,
                }
            }
            if n > 0 {
                n
            } else {
                -1
            }
        }
    }
}

/// Escreve `buf` em `addr`. Retorna bytes escritos ou -1.
pub fn write_mem(pid: i32, addr: u64, buf: &[u8]) -> i64 {
    if pid <= 0 || addr == 0 {
        return -1;
    }
    let f = match mem_file(pid) {
        Some(f) => f,
        None => return -1,
    };
    match f.write_all_at(buf, addr) {
        Ok(()) => buf.len() as i64,
        Err(_) => -1,
    }
}

/// Varre as regioes rw (ou as informadas) procurando `needle`. Cap em max_results.
/// chunk grande com overlap: nunca perde match na fronteira.
pub fn scan_bytes(pid: i32, needle: &[u8], mask: Option<&[u8]>, regions: &[Region], max_results: usize, progress_stop: &dyn Fn() -> bool) -> Vec<u64> {
    let mut hits = Vec::new();
    if needle.is_empty() {
        return hits;
    }
    let mut buf = vec![0u8; 1 << 20];
    for r in regions {
        if hits.len() >= max_results || progress_stop() {
            break;
        }
        if !r.readable || r.span() == 0 || r.span() > (1 << 30) {
            continue;
        }
        let mut carry = 0usize;
        let mut addr = r.start;
        while addr < r.end && hits.len() < max_results && !progress_stop() {
            let want = std::cmp::min(buf.len() - carry, (r.end - addr) as usize);
            let read_buf = &mut buf[..carry + want];
            let n = read_mem(pid, addr, read_buf);
            if n <= 0 {
                carry = 0;
                addr += want as u64;
                continue;
            }
            let total = n as usize;
            let base = addr - carry as u64;
            let data = &buf[..total];
            let mut i = 0usize;
            while i + needle.len() <= total {
                let window = &data[i..i + needle.len()];
                let ok = match mask {
                    Some(m) => {
                        window.iter().zip(needle.iter()).zip(m.iter()).all(|((w, n), mm)| *mm == 0x3F || w == n)
                    }
                    None => window == needle,
                };
                if ok {
                    hits.push(base + i as u64);
                    if hits.len() >= max_results {
                        break;
                    }
                }
                i += 4; // alinhamento de 4 basta para ponteiros/strings alinhadas
            }
            // overlap para nao perder match na fronteira
            carry = std::cmp::min(needle.len().saturating_sub(1), total);
            if carry > 0 {
                buf.copy_within(total - carry..total, 0);
            }
            addr += want as u64;
        }
    }
    hits
}

/// Regioes rw padrão para scanners (nomeadas e anonimas, nao gigantes).
pub fn default_scan_regions(pid: i32) -> Vec<Region> {
    read_maps(pid)
        .into_iter()
        .filter(|r| r.readable && r.writable && r.span() <= (1 << 30))
        .collect()
}

/// Lista de modulos nomeados (dedupe por caminho, com base = menor start).
pub fn module_list(pid: i32) -> Vec<(u64, u64, String)> {
    let mut out: Vec<(u64, u64, String)> = Vec::new();
    for r in read_maps(pid) {
        if !r.is_named() {
            continue;
        }
        if let Some(entry) = out.iter_mut().find(|(_s, _e, p)| *p == r.path) {
            entry.1 = entry.1.max(r.end);
            entry.0 = entry.0.min(r.start);
        } else {
            out.push((r.start, r.end, r.path.clone()));
        }
    }
    out.sort_by_key(|(s, _, _)| *s);
    out
}
