// ABI C estavel entre o shim C++ (modding.cpp) e o nucleo Rust.
// Regras: nenhuma funcao panica; tipos simples; listas escritas em buffers
// alocados pelo C++; strings de saida em buffers do chamador.

use std::ffi::{c_char, c_int, c_longlong, CStr};
use std::sync::atomic::Ordering;

use crate::explorer;
use crate::freeze;
use crate::patches;
use crate::procio;
use crate::report;
use crate::scanner;
use crate::state;

fn stop_false() -> bool {
    false
}

/// Copia src para dst (NUL-terminado, truncado) e retorna o tamanho escrito.
unsafe fn copy_out(dst: *mut c_char, dst_len: c_int, src: &str) -> c_int {
    let bytes = src.as_bytes();
    let cap = (dst_len.max(1) - 1) as usize;
    let n = bytes.len().min(cap);
    std::ptr::copy_nonoverlapping(bytes.as_ptr() as *const c_char, dst, n);
    *dst.add(n) = 0;
    n as c_int
}

#[no_mangle]
pub extern "C" fn mc_version() -> u32 {
    1
}

// ---------------- anexo / memoria ----------------

#[no_mangle]
pub extern "C" fn mc_set_attach(pid: c_int, package: *const c_char) {
    unsafe {
        let pkg = if package.is_null() { String::new() } else { CStr::from_ptr(package).to_string_lossy().into_owned() };
        state::set_attach(pid, &pkg);
    }
}

#[no_mangle]
pub extern "C" fn mc_read_mem(pid: c_int, addr: u64, buf: *mut u8, len: usize) -> c_longlong {
    if buf.is_null() || len == 0 || len > (1 << 26) {
        return -1;
    }
    let out = unsafe { std::slice::from_raw_parts_mut(buf, len) };
    procio::read_mem(pid, addr, out)
}

#[no_mangle]
pub extern "C" fn mc_write_mem(pid: c_int, addr: u64, buf: *const u8, len: usize) -> c_longlong {
    if buf.is_null() || len == 0 || len > (1 << 26) {
        return -1;
    }
    let src = unsafe { std::slice::from_raw_parts(buf, len) };
    procio::write_mem(pid, addr, src)
}

// ---------------- scanners ----------------

#[no_mangle]
pub extern "C" fn mc_scan_string(pid: c_int, text: *const c_char, mode: c_int, max_results: usize, out: *mut u64, out_cap: usize) -> usize {
    if text.is_null() || out.is_null() || out_cap == 0 {
        return 0;
    }
    let text = unsafe { CStr::from_ptr(text).to_string_lossy().into_owned() };
    let hits = scanner::scan_string(pid, &text, mode, max_results.min(65536));
    let n = hits.len().min(out_cap);
    unsafe {
        std::ptr::copy_nonoverlapping(hits.as_ptr(), out, n);
    }
    n
}

#[no_mangle]
pub extern "C" fn mc_scan_pattern(pid: c_int, pattern: *const c_char, max_results: usize, out: *mut u64, out_cap: usize, err: *mut c_char, err_len: c_int) -> usize {
    if pattern.is_null() || out.is_null() || out_cap == 0 {
        return 0;
    }
    let pattern = unsafe { CStr::from_ptr(pattern).to_string_lossy().into_owned() };
    match scanner::scan_pattern(pid, &pattern, max_results.min(65536)) {
        Ok(hits) => {
            let n = hits.len().min(out_cap);
            unsafe {
                std::ptr::copy_nonoverlapping(hits.as_ptr(), out, n);
            }
            n
        }
        Err(e) => unsafe {
            if !err.is_null() {
                copy_out(err, err_len, &e);
            }
            0
        },
    }
}

#[no_mangle]
pub extern "C" fn mc_hex_dump(pid: c_int, addr: u64, len: usize, out: *mut c_char, out_len: c_int) -> c_int {
    if out.is_null() || len == 0 || len > (1 << 20) {
        return -1;
    }
    let mut data = vec![0u8; len];
    let n = procio::read_mem(pid, addr, &mut data);
    if n <= 0 {
        return -1;
    }
    data.truncate(n as usize);
    let text = scanner::hex_dump(&data, addr);
    unsafe { copy_out(out, out_len, &text) }
}

// ---------------- patches ----------------

#[no_mangle]
pub extern "C" fn mc_patch_apply(pid: c_int, addr: u64, bytes: *const u8, len: usize, note: *const c_char, err: *mut c_char, err_len: c_int) -> c_int {
    if bytes.is_null() || len == 0 || len > 4096 {
        return -1;
    }
    let data = unsafe { std::slice::from_raw_parts(bytes, len).to_vec() };
    let note = unsafe { if note.is_null() { String::new() } else { CStr::from_ptr(note).to_string_lossy().into_owned() } };
    let result = patches::PatchLists::with(|list| list.apply(pid, addr, &data, &note));
    match result {
        Ok(()) => 0,
        Err(e) => unsafe {
            if !err.is_null() {
                copy_out(err, err_len, &e);
            }
            -1
        },
    }
}

#[no_mangle]
pub extern "C" fn mc_patch_restore(pid: c_int, index: usize, err: *mut c_char, err_len: c_int) -> c_int {
    let result = patches::PatchLists::with(|list| list.restore(pid, index));
    match result {
        Ok(()) => 0,
        Err(e) => unsafe {
            if !err.is_null() {
                copy_out(err, err_len, &e);
            }
            -1
        },
    }
}

/// Formato de saida: "addr|len|active|note\n" por linha.
#[no_mangle]
pub extern "C" fn mc_patch_list(out: *mut c_char, out_len: c_int) -> c_int {
    let mut text = String::new();
    for e in patches::PatchLists::snapshot() {
        text.push_str(&format!("{:#x}|{}|{}|{}\n", e.address, e.len, if e.active { 1 } else { 0 }, e.note));
    }
    unsafe { copy_out(out, out_len, &text) }
}

// ---------------- freeze ----------------

#[no_mangle]
pub extern "C" fn mc_freeze_add(pid: c_int, addr: u64, size: u32, value: u64, label: *const c_char, err: *mut c_char, err_len: c_int) -> c_int {
    let label = unsafe { if label.is_null() { String::new() } else { CStr::from_ptr(label).to_string_lossy().into_owned() } };
    match freeze::global().add(pid, addr, size, value, &label) {
        Ok(()) => 0,
        Err(e) => unsafe {
            if !err.is_null() {
                copy_out(err, err_len, &e);
            }
            -1
        },
    }
}

#[no_mangle]
pub extern "C" fn mc_freeze_remove(index: usize, err: *mut c_char, err_len: c_int) -> c_int {
    match freeze::global().remove(index) {
        Ok(()) => 0,
        Err(e) => unsafe {
            if !err.is_null() {
                copy_out(err, err_len, &e);
            }
            -1
        },
    }
}

/// Formato: "addr|size|value|label\n".
#[no_mangle]
pub extern "C" fn mc_freeze_list(out: *mut c_char, out_len: c_int) -> c_int {
    let mut text = String::new();
    for e in freeze::global().list() {
        text.push_str(&format!("{:#x}|{}|{}|{}\n", e.address, e.size, e.value, e.label));
    }
    unsafe { copy_out(out, out_len, &text) }
}

// ---------------- explorer ----------------

#[no_mangle]
pub extern "C" fn mc_explorer_load(path: *const c_char, err: *mut c_char, err_len: c_int) -> usize {
    if path.is_null() {
        return 0;
    }
    let path = unsafe { CStr::from_ptr(path).to_string_lossy().into_owned() };
    match explorer::parse_tsv(&path) {
        Ok(classes) => {
            explorer::store_set(classes);
            explorer::store_len()
        }
        Err(e) => unsafe {
            if !err.is_null() {
                copy_out(err, err_len, &e);
            }
            0
        },
    }
}

/// Lista "addr|ns|name|image" das classes filtradas. Retorna total antes do cap.
#[no_mangle]
pub extern "C" fn mc_explorer_classes(filter: *const c_char, out: *mut c_char, out_len: c_int, count_out: *mut usize) -> c_int {
    if out.is_null() {
        return -1;
    }
    let filter = unsafe { if filter.is_null() { String::new() } else { CStr::from_ptr(filter).to_string_lossy().into_owned() } };
    let all = explorer::store_get();
    let mut text = String::new();
    let mut shown = 0usize;
    for c in all.iter() {
        if !explorer::matches_filter(c, &filter) {
            continue;
        }
        if shown >= 4096 {
            break;
        }
        text.push_str(&format!("{:#x}|{}|{}|{}\n", c.address, c.ns, c.name, c.image));
        shown += 1;
    }
    unsafe {
        if !count_out.is_null() {
            // conta o total filtrado
            let total = all.iter().filter(|c| explorer::matches_filter(c, &filter)).count();
            *count_out = total;
        }
        copy_out(out, out_len, &text)
    }
}

/// Campos/metodos/propriedades de uma classe: "kind|a|b|c\n".
#[no_mangle]
pub extern "C" fn mc_explorer_members(class_index: usize, out: *mut c_char, out_len: c_int) -> c_int {
    if out.is_null() {
        return -1;
    }
    let all = explorer::store_get();
    let Some(c) = all.get(class_index) else {
        return -1;
    };
    let mut text = String::new();
    for f in &c.fields {
        text.push_str(&format!("F|{:#x}|{}|{}|{}\n", f.offset, f.name, f.edit_type, if f.is_static { 1 } else { 0 }));
    }
    for m in &c.methods {
        text.push_str(&format!("M|{:#x}|{}\n", m.code, m.name));
    }
    for p in &c.properties {
        text.push_str(&format!("P|{:#x}|{:#x}|{}\n", p.get, p.set, p.name));
    }
    unsafe { copy_out(out, out_len, &text) }
}

// ---------------- error log ----------------

#[no_mangle]
pub extern "C" fn mc_error_log_configure(path: *const c_char) {
    if path.is_null() {
        return;
    }
    let path = unsafe { CStr::from_ptr(path).to_string_lossy().into_owned() };
    state::error_log().configure(&path);
}

#[no_mangle]
pub extern "C" fn mc_error_log_poll() {
    state::error_log().poll();
}

/// Ultimas n linhas, "linha\n" concatenadas.
#[no_mangle]
pub extern "C" fn mc_error_log_tail(n: c_int, out: *mut c_char, out_len: c_int) -> c_int {
    if out.is_null() {
        return -1;
    }
    let lines = state::error_log().tail(n.max(0) as usize);
    let text = lines.join("\n");
    unsafe { copy_out(out, out_len, &text) }
}

/// Fila de logs da UI (mensagens do nucleo para o painel do overlay).
/// Cada drenagem remove as linhas lidas. Formato: "linha\n" por linha.
#[no_mangle]
pub extern "C" fn mc_poll_logs(out: *mut c_char, out_len: c_int) -> c_int {
    if out.is_null() {
        return -1;
    }
    let text = state::drain_ui_logs();
    unsafe { copy_out(out, out_len, &text) }
}

#[no_mangle]
pub extern "C" fn mc_ui_log(msg: *const c_char) {
    if msg.is_null() {
        return;
    }
    let msg = unsafe { CStr::from_ptr(msg).to_string_lossy().into_owned() };
    state::push_ui_log(&msg);
}

// ---------------- runtime / relatorio ----------------

#[no_mangle]
pub extern "C" fn mc_unity_report(pid: c_int, out: *mut c_char, out_len: c_int) -> c_int {
    if out.is_null() {
        return -1;
    }
    let text = report::unity_report(pid);
    unsafe { copy_out(out, out_len, &text) }
}

#[no_mangle]
pub extern "C" fn mc_read_esp(pid: c_int, out: *mut EspActorC, cap: usize, screen_w: *mut c_int, screen_h: *mut c_int, local_id: *mut c_int, local_team: *mut c_int) -> usize {
    if out.is_null() {
        return 0;
    }
    let Some(frame) = report::read_esp_frame(pid) else {
        return 0;
    };
    unsafe {
        if !screen_w.is_null() { *screen_w = frame.screen_w; }
        if !screen_h.is_null() { *screen_h = frame.screen_h; }
        if !local_id.is_null() { *local_id = frame.local_player_id; }
        if !local_team.is_null() { *local_team = frame.local_team; }
    }
    let n = frame.actors.len().min(cap);
    for (i, a) in frame.actors.iter().take(n).enumerate() {
        let mut e = EspActorC {
            player_id: a.player_id,
            team: a.team,
            health: a.health,
            flags: a.flags,
            head: a.head,
            feet: a.feet,
            distance: a.distance,
            name: [0; 64],
        };
        let bytes = a.name.as_bytes();
        let m = bytes.len().min(63);
        e.name[..m].copy_from_slice(&bytes[..m]);
        unsafe {
            std::ptr::write(out.add(i), e);
        }
    }
    n
}

#[repr(C)]
pub struct EspActorC {
    pub player_id: i32,
    pub team: i32,
    pub health: i32,
    pub flags: u32,
    pub head: (f32, f32),
    pub feet: (f32, f32),
    pub distance: f32,
    pub name: [u8; 64],
}

// ---------------- scanner de instancias (ebperf) ----------------

/// Varre as regioes rw do processo por objetos cujo header[0] == klass.
/// Usa o crate ebperf (Rust) — a mesma maquina de scan do Estilo BR.
#[no_mangle]
pub extern "C" fn mc_scan_instances(pid: c_int, klass: u64, cap: usize, out: *mut u64) -> c_longlong {
    if out.is_null() || cap == 0 {
        return -1;
    }
    let slice = unsafe { std::slice::from_raw_parts_mut(out, cap) };
    ebperf::eb_scan_instances(pid, klass, cap as u32, slice.as_mut_ptr()) as c_longlong
}

// ---------------- shutdown ----------------

#[no_mangle]
pub extern "C" fn mc_shutdown() {
    freeze::global().shutdown();
    state::error_log().last_seq.store(state::error_log().last_seq.load(Ordering::SeqCst), Ordering::SeqCst);
}
