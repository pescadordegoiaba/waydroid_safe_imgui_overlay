// Explorer IL2CPP: carrega o TSV gerado pelo pipeline Roxforge
// (reports/estilobr/roxforge_dump.tsv) com linhas:
//   C\t<addr hex>\t<ns>\t<name>\t<image>
//   F\t<offset decimal>\t<name>\t<type>\t<edit-type>\t<static>
//   M\t<name>\t<code ptr hex|0x0>
//   P\t<name>\t<get hex>\t<set hex>
// As linhas F/M/P seguintes pertencem ao ultimo C visto.

use std::sync::Mutex;

#[derive(Clone, Debug)]
pub struct EbField {
    pub offset: u32,
    pub name: String,
    pub kind: String,
    pub edit_type: String,
    pub is_static: bool,
}

#[derive(Clone, Debug)]
pub struct EbMethod {
    pub name: String,
    pub code: u64,
}

#[derive(Clone, Debug)]
pub struct EbProperty {
    pub name: String,
    pub get: u64,
    pub set: u64,
}

#[derive(Clone, Debug)]
pub struct EbClass {
    pub address: u64,
    pub ns: String,
    pub name: String,
    pub image: String,
    pub fields: Vec<EbField>,
    pub methods: Vec<EbMethod>,
    pub properties: Vec<EbProperty>,
}

pub fn parse_tsv(path: &str) -> Result<Vec<EbClass>, String> {
    let text = std::fs::read_to_string(path).map_err(|e| format!("falha ao abrir {path}: {e}"))?;
    let mut classes: Vec<EbClass> = Vec::new();
    for line in text.lines() {
        let mut cols = line.split('\t');
        match cols.next() {
            Some("C") => {
                let address = cols.next().and_then(|s| u64::from_str_radix(s.trim().trim_start_matches("0x"), 16).ok()).unwrap_or(0);
                let ns = cols.next().unwrap_or("").trim().to_string();
                let name = cols.next().unwrap_or("").trim().to_string();
                let image = cols.next().unwrap_or("").trim().to_string();
                classes.push(EbClass { address, ns, name, image, fields: Vec::new(), methods: Vec::new(), properties: Vec::new() });
            }
            Some("F") => {
                let offset: u32 = cols.next().and_then(|s| s.trim().parse().ok()).unwrap_or(0);
                let name = cols.next().unwrap_or("").trim().to_string();
                let kind = cols.next().unwrap_or("").trim().to_string();
                let edit = cols.next().unwrap_or("").trim().to_string();
                let is_static = cols.next().map(|s| s.trim() != "0").unwrap_or(false);
                if let Some(last) = classes.last_mut() {
                    last.fields.push(EbField { offset, name, kind, edit_type: edit, is_static });
                }
            }
            Some("M") => {
                let name = cols.next().unwrap_or("").trim().to_string();
                let code = cols.next().and_then(|s| u64::from_str_radix(s.trim().trim_start_matches("0x"), 16).ok()).unwrap_or(0);
                if let Some(last) = classes.last_mut() {
                    last.methods.push(EbMethod { name, code });
                }
            }
            Some("P") => {
                let name = cols.next().unwrap_or("").trim().to_string();
                let get = cols.next().and_then(|s| u64::from_str_radix(s.trim().trim_start_matches("0x"), 16).ok()).unwrap_or(0);
                let set = cols.next().and_then(|s| u64::from_str_radix(s.trim().trim_start_matches("0x"), 16).ok()).unwrap_or(0);
                if let Some(last) = classes.last_mut() {
                    last.properties.push(EbProperty { name, get, set });
                }
            }
            _ => {}
        }
    }
    if classes.is_empty() {
        return Err("nenhuma classe no TSV (formato C/F/M/P esperado)".into());
    }
    Ok(classes)
}

/// Categoria derivada do namespace (Roxforge.<Categoria>...) para os chips da UI.
pub fn category_of(c: &EbClass) -> String {
    if c.ns.is_empty() {
        return "(sem namespace)".into();
    }
    let first = c.ns.split(['.', '|']).next().unwrap_or(&c.ns);
    if first == "Roxforge" {
        c.ns.split('.').nth(1).unwrap_or("Roxforge").to_string()
    } else {
        first.to_string()
    }
}

pub fn matches_filter(c: &EbClass, filter: &str) -> bool {
    if filter.is_empty() {
        return true;
    }
    let f = filter.to_lowercase();
    c.name.to_lowercase().contains(&f)
        || c.ns.to_lowercase().contains(&f)
        || c.image.to_lowercase().contains(&f)
}

// Armazenamento global das classes carregadas (UI recarrega a cada dump novo).
static STORE: std::sync::OnceLock<Mutex<Vec<EbClass>>> = std::sync::OnceLock::new();

fn store() -> &'static Mutex<Vec<EbClass>> {
    STORE.get_or_init(|| Mutex::new(Vec::new()))
}

pub fn store_set(classes: Vec<EbClass>) {
    if let Ok(mut g) = store().lock() {
        *g = classes;
    }
}

pub fn store_len() -> usize {
    store().lock().map(|g| g.len()).unwrap_or(0)
}

pub fn store_get() -> Vec<EbClass> {
    store().lock().map(|g| g.clone()).unwrap_or_default()
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Write;

    #[test]
    fn parses_sample() {
        let mut tmp = std::env::temp_dir();
        tmp.push("mc_test_dump.tsv");
        let mut f = std::fs::File::create(&tmp).unwrap();
        writeln!(f, "C\t0x1000\tRoxforge.Inventory\tItem\tgame.dll").unwrap();
        writeln!(f, "F\t24\tcolor\tkind17\tint32\t0").unwrap();
        writeln!(f, "M\tget_Color\t0x400029d37534").unwrap();
        writeln!(f, "P\tColor\t0x400029d37534\t0x0").unwrap();
        let classes = parse_tsv(tmp.to_str().unwrap()).unwrap();
        assert_eq!(classes.len(), 1);
        let c = &classes[0];
        assert_eq!(c.name, "Item");
        assert_eq!(category_of(c), "Inventory");
        assert_eq!(c.fields[0].offset, 24);
        assert_eq!(c.methods[0].code, 0x400029d37534);
        assert_eq!(c.properties[0].get, 0x400029d37534);
        let _ = std::fs::remove_file(&tmp);
    }
}
