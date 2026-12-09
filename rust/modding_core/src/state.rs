// Estado global do modding + error log (fila de linhas do runtime, drenada
// pela UI via poll). Sem estado mutavel estatico solto: tudo atras de Mutex.

use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::Mutex;

pub struct ErrorLog {
    pub path: Mutex<String>,
    pub lines: Mutex<Vec<String>>,
    pub last_seq: AtomicU64,
}

static ERROR_LOG: std::sync::OnceLock<ErrorLog> = std::sync::OnceLock::new();

pub fn error_log() -> &'static ErrorLog {
    ERROR_LOG.get_or_init(|| ErrorLog {
        path: Mutex::new(String::new()),
        lines: Mutex::new(Vec::new()),
        last_seq: AtomicU64::new(0),
    })
}

impl ErrorLog {
    pub fn configure(&self, path: &str) {
        if let Ok(mut p) = self.path.lock() {
            if p.as_str() != path {
                *p = path.to_string();
                // novo arquivo: limpa fila e zera seq
                if let Ok(mut l) = self.lines.lock() {
                    l.clear();
                }
                self.last_seq.store(0, Ordering::SeqCst);
                let _ = std::fs::write(path, "");
            }
        }
    }

    /// Le novas linhas do arquivo para a fila (chamado 1x por frame pela UI).
    pub fn poll(&self) {
        let path = match self.path.lock() {
            Ok(p) => p.clone(),
            Err(_) => return,
        };
        if path.is_empty() {
            return;
        }
        let text = match std::fs::read_to_string(&path) {
            Ok(t) => t,
            Err(_) => return,
        };
        if let Ok(mut lines) = self.lines.lock() {
            for line in text.lines() {
                if !line.is_empty() && lines.last().map(|l| l.as_str()) != Some(line) {
                    lines.push(line.to_string());
                    if lines.len() > 512 {
                        let excess = lines.len() - 512;
                        lines.drain(..excess);
                    }
                }
            }
        }
    }

    pub fn tail(&self, n: usize) -> Vec<String> {
        self.lines.lock().map(|l| l.iter().rev().take(n).rev().cloned().collect()).unwrap_or_default()
    }
}

/// Estado de anexo compartilhado (pid/package correntes).
#[derive(Clone, Debug)]
pub struct AttachState {
    pub pid: i32,
    pub package: String,
}

pub struct ModState {
    pub attach: Mutex<AttachState>,
}

pub fn state() -> &'static ModState {
    static S: std::sync::OnceLock<ModState> = std::sync::OnceLock::new();
    S.get_or_init(|| ModState {
        attach: Mutex::new(AttachState { pid: -1, package: String::new() }),
    })
}

pub fn set_attach(pid: i32, package: &str) {
    if let Ok(mut a) = state().attach.lock() {
        a.pid = pid;
        a.package = package.to_string();
    }
    if pid > 0 {
        crate::procio::invalidate_fd_cache();
    }
}

pub fn current_pid() -> i32 {
    state().attach.lock().map(|a| a.pid).unwrap_or(-1)
}

// Fila de mensagens do nucleo para o painel de log da UI (drenada por frame).

static UI_LOGS: std::sync::OnceLock<Mutex<Vec<String>>> = std::sync::OnceLock::new();

pub fn push_ui_log(msg: &str) {
    let q = UI_LOGS.get_or_init(|| Mutex::new(Vec::new()));
    if let Ok(mut g) = q.lock() {
        g.push(msg.to_string());
        if g.len() > 256 {
            let excess = g.len() - 256;
            g.drain(..excess);
        }
    }
}

pub fn drain_ui_logs() -> String {
    let q = UI_LOGS.get_or_init(|| Mutex::new(Vec::new()));
    match q.lock() {
        Ok(mut g) => {
            let text = g.join("\n");
            g.clear();
            if !text.is_empty() {
                format!("{text}\n")
            } else {
                text
            }
        }
        Err(_) => String::new(),
    }
}
