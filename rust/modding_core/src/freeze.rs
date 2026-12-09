// Congelamento de valores: loop em background reescreve o valor no endereco
// enquanto o freeze estiver ativo. O shutdown encerra as threads.

use crate::procio;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Mutex;
use std::time::Duration;

#[derive(Clone)]
pub struct FreezeEntry {
    pub address: u64,
    pub size: u32, // 1,2,4,8
    pub value: u64,
    pub label: String,
}

pub struct FreezeManager {
    entries: Mutex<Vec<FreezeEntry>>,
    shutdown: AtomicBool,
}

static GLOBAL: std::sync::OnceLock<FreezeManager> = std::sync::OnceLock::new();

pub fn global() -> &'static FreezeManager {
    GLOBAL.get_or_init(|| FreezeManager {
        entries: Mutex::new(Vec::new()),
        shutdown: AtomicBool::new(false),
    })
}

impl FreezeManager {
    pub fn add(&self, pid: i32, address: u64, size: u32, value: u64, label: &str) -> Result<(), String> {
        if ![1, 2, 4, 8].contains(&size) {
            return Err("tamanho invalido".into());
        }
        {
            let entries = self.entries.lock().map_err(|_| "mutex envenenado".to_string())?;
            if entries.iter().any(|e| e.address == address) {
                return Err("endereco ja congelado".into());
            }
        }
        // escreve o valor imediatamente (feedback no ato)
        let bytes = value.to_le_bytes()[..size as usize].to_vec();
        let n = procio::write_mem(pid, address, &bytes);
        if n != size as i64 {
            return Err("falha ao escrever valor".into());
        }
        self.entries.lock().map_err(|_| "mutex envenenado".to_string())?.push(FreezeEntry {
            address,
            size,
            value,
            label: label.to_string(),
        });
        self.ensure_worker(pid);
        Ok(())
    }

    pub fn remove(&self, index: usize) -> Result<(), String> {
        let mut entries = self.entries.lock().map_err(|_| "mutex envenenado".to_string())?;
        if index >= entries.len() {
            return Err("indice inexistente".into());
        }
        entries.remove(index);
        Ok(())
    }

    pub fn list(&self) -> Vec<FreezeEntry> {
        self.entries.lock().map(|g| g.clone()).unwrap_or_default()
    }

    pub fn shutdown(&self) {
        self.shutdown.store(true, Ordering::SeqCst);
    }

    fn ensure_worker(&self, pid: i32) {
        // worker unico: uma thread serve todos os freezes do pid corrente
        if self.worker_flag().swap(true, Ordering::SeqCst) {
            return;
        }
        let this = unsafe { &*(self as *const FreezeManager) };
        std::thread::Builder::new()
            .name("freeze-worker".into())
            .spawn(move || loop {
                if this.shutdown.load(Ordering::SeqCst) {
                    this.worker_flag().store(false, Ordering::SeqCst);
                    break;
                }
                let entries = this.entries.lock().map(|g| g.clone()).unwrap_or_default();
                for e in &entries {
                    let bytes = e.value.to_le_bytes()[..e.size as usize].to_vec();
                    let _ = procio::write_mem(pid, e.address, &bytes);
                }
                std::thread::sleep(Duration::from_millis(250));
            })
            .ok();
    }
}

impl FreezeManager {
    fn worker_flag(&self) -> &AtomicBool {
        static WORKER: std::sync::OnceLock<AtomicBool> = std::sync::OnceLock::new();
        WORKER.get_or_init(|| AtomicBool::new(false))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn add_rejects_bad_size() {
        let m = FreezeManager {
            entries: Mutex::new(Vec::new()),
            shutdown: AtomicBool::new(false),
        };
        assert!(m.add(1, 0x1000, 3, 42, "t").is_err());
        assert!(m.add(-1, 0x1000, 4, 42, "t").is_err()); // pid invalido -> falha ao escrever
    }
}
