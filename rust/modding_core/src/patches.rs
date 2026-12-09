// Gerenciamento de patches: aplicar com backup dos bytes originais e restaurar
// antes de remover (regra do projeto: memoria nunca fica com bytes patcheados
// apos desativar).

use crate::procio;
use std::sync::Mutex;

#[derive(Clone)]
pub struct PatchEntry {
    pub address: u64,
    pub len: usize,
    pub original: Vec<u8>,
    pub patched: Vec<u8>,
    pub note: String,
    pub active: bool,
}

pub struct PatchList {
    pub entries: Mutex<Vec<PatchEntry>>,
}

// Lista global unica (o overlay tem um conjunto de patches por execucao).
static GLOBAL: std::sync::OnceLock<PatchList> = std::sync::OnceLock::new();

pub struct PatchLists;

impl PatchLists {
    pub fn global() -> &'static PatchList {
        GLOBAL.get_or_init(|| PatchList { entries: Mutex::new(Vec::new()) })
    }

    /// Executa `f` com a lista global (padrao usado pela FFI).
    pub fn with<T>(f: impl FnOnce(&PatchList) -> T) -> T {
        f(Self::global())
    }

    pub fn snapshot() -> Vec<PatchEntry> {
        Self::global().snapshot()
    }
}

impl PatchList {
    pub fn new() -> Self {
        Self { entries: Mutex::new(Vec::new()) }
    }

    /// Aplica `bytes` em `address` guardando backup. Ja existente no mesmo
    /// endereco restaura antes (nunca empilhar patches).
    pub fn apply(&self, pid: i32, address: u64, bytes: &[u8], note: &str) -> Result<(), String> {
        if bytes.is_empty() {
            return Err("sem bytes para aplicar".into());
        }
        {
            let mut entries = self.entries.lock().map_err(|_| "mutex envenenado".to_string())?;
            if let Some(prev) = entries.iter_mut().find(|e| e.address == address && e.active) {
                // restaura o anterior no endereco antes de aplicar novo
                let n = procio::write_mem(pid, prev.address, &prev.original);
                if n != prev.original.len() as i64 {
                    return Err(format!("falha ao restaurar patch anterior em {address:#x}"));
                }
                prev.active = false;
            }
        }
        let mut original = vec![0u8; bytes.len()];
        let n = procio::read_mem(pid, address, &mut original);
        if n != bytes.len() as i64 {
            return Err(format!("falha ao ler bytes originais em {address:#x}"));
        }
        let n = procio::write_mem(pid, address, bytes);
        if n != bytes.len() as i64 {
            return Err(format!("falha ao escrever em {address:#x}"));
        }
        let mut entries = self.entries.lock().map_err(|_| "mutex envenenado".to_string())?;
        entries.push(PatchEntry {
            address,
            len: bytes.len(),
            original,
            patched: bytes.to_vec(),
            note: note.to_string(),
            active: true,
        });
        Ok(())
    }

    /// Restaura e desativa (nao remove o historico — a UI decide).
    pub fn restore(&self, pid: i32, index: usize) -> Result<(), String> {
        let mut entries = self.entries.lock().map_err(|_| "mutex envenenado".to_string())?;
        let entry = entries.get_mut(index).ok_or("indice inexistente")?;
        if !entry.active {
            return Err("patch ja inativo".into());
        }
        let n = procio::write_mem(pid, entry.address, &entry.original);
        if n != entry.len as i64 {
            return Err(format!("falha ao restaurar {:#x}", entry.address));
        }
        entry.active = false;
        Ok(())
    }

    /// Copia o estado para uma lista plana (para a UI).
    pub fn snapshot(&self) -> Vec<PatchEntry> {
        match self.entries.lock() {
            Ok(g) => g.clone(),
            Err(_) => Vec::new(),
        }
    }
}
