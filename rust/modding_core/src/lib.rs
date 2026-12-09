// modding_core — nucleo de modding do overlay Waydroid em Rust.
//
// Toda a logica que antes vivia em modding.cpp (leitura/escrita de /proc/<pid>/mem,
// scanners de string/padrao, patches com backup, congelamento, explorer IL2CPP via
// TSV, error log, self-test, relatorio do runtime Unity e leitura do snapshot ESP)
// vive aqui e e exposta ao shim C++ (modding.cpp) por uma ABI C estavel.
//
// Regras mantidas do projeto original:
//   - nenhum pânico atravessa a FFI: toda funcao extern "C" captura unwind;
//   - resultados por listas alocadas pelo chamador (C++) — Rust nao devolve ponteiros
//     que o C++ precise liberar, exceto onde indicado (mc_cstring_free);
//   - o log da UI e uma fila drenada por mc_poll_logs (sem callbacks mutaveis).

pub mod procio;
pub mod scanner;
pub mod patches;
pub mod freeze;
pub mod explorer;
pub mod report;
pub mod state;
pub mod ffi;
