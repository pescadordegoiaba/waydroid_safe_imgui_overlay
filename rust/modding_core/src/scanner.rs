// Scanners de texto (UTF-8 / UTF-16LE) e de padrao IDA ("AA BB ?? CC").
// Entrada por slices; a varredura em si usa procio::scan_bytes.

use crate::procio;

/// Codifica o texto conforme o modo (0=UTF-8, 1=UTF-16LE).
pub fn encode_text(text: &str, mode: i32) -> Vec<u8> {
    match mode {
        1 => {
            let mut out = Vec::with_capacity(text.len() * 2);
            for unit in text.encode_utf16() {
                out.extend_from_slice(&unit.to_le_bytes());
            }
            out
        }
        _ => text.as_bytes().to_vec(),
    }
}

/// Busca de string no processo. Retorna enderecos (max_results cap).
pub fn scan_string(pid: i32, text: &str, mode: i32, max_results: usize) -> Vec<u64> {
    let needle = encode_text(text, mode);
    let regions = procio::default_scan_regions(pid);
    procio::scan_bytes(pid, &needle, None, &regions, max_results, &|| false)
}

/// Parser de padrao IDA: "48 8B ?? 3B" -> (bytes, mask) onde mask 0x3F = wildcard.
pub fn parse_ida_pattern(pattern: &str) -> Option<(Vec<u8>, Vec<u8>)> {
    let mut bytes = Vec::new();
    let mut mask = Vec::new();
    for tok in pattern.split_whitespace() {
        if tok == "?" || tok == "??" {
            bytes.push(0);
            mask.push(0x3F);
        } else {
            if tok.len() != 2 {
                return None;
            }
            let b = u8::from_str_radix(tok, 16).ok()?;
            bytes.push(b);
            mask.push(0xFF);
        }
    }
    if bytes.is_empty() {
        None
    } else {
        Some((bytes, mask))
    }
}

/// Busca de padrao com wildcards no processo. Retorna enderecos.
pub fn scan_pattern(pid: i32, pattern: &str, max_results: usize) -> Result<Vec<u64>, String> {
    let (bytes, mask) = parse_ida_pattern(pattern).ok_or_else(|| "padrao invalido".to_string())?;
    let regions = procio::default_scan_regions(pid);
    Ok(procio::scan_bytes(pid, &bytes, Some(&mask), &regions, max_results, &|| false))
}

/// Formata hex para dump (16 por linha), estilo "0000: 48 8b ...  |ascii|".
pub fn hex_dump(data: &[u8], base: u64) -> String {
    let mut out = String::new();
    for (row, chunk) in data.chunks(16).enumerate() {
        out.push_str(&format!("{:08x}  ", base + (row * 16) as u64));
        for i in 0..16 {
            match chunk.get(i) {
                Some(b) => out.push_str(&format!("{:02x} ", b)),
                None => out.push_str("   "),
            }
            if i == 7 {
                out.push(' ');
            }
        }
        out.push_str(" |");
        for b in chunk {
            let c = *b as char;
            out.push(if c.is_ascii_graphic() || *b == b' ' { c } else { '.' });
        }
        out.push_str("|\n");
    }
    out
}
