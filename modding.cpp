// modding.cpp — SHIM C++ fino sobre o nucleo Rust (rust/modding_core).
//
// Toda a logica (memoria, scanners, patches, freeze, explorer, error log,
// relatorio do runtime, snapshot ESP) vive em Rust e e exposta pela ABI C
// (mc_* em rust/modding_core/src/ffi.rs). Este arquivo implementa o contrato
// de modding.hpp: abas ImGui, callbacks de anexo/injecao e os modos CLI.
//
// Nucleo = Rust. Aqui e so UI (ImGui) e colagem.

#include "modding.hpp"

#include "imgui.h"

#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstring>
#include <future>
#include <string>
#include <vector>

// ---------------- ABI do nucleo Rust (modding_core) ----------------

extern "C" {
std::uint32_t mc_version();
void mc_set_attach(int pid, const char* package);
long long mc_read_mem(int pid, unsigned long long addr, unsigned char* buf, unsigned long long len);
long long mc_write_mem(int pid, unsigned long long addr, const unsigned char* buf, unsigned long long len);
unsigned long long mc_scan_string(int pid, const char* text, int mode, unsigned long long max_results, unsigned long long* out, unsigned long long out_cap);
unsigned long long mc_scan_pattern(int pid, const char* pattern, unsigned long long max_results, unsigned long long* out, unsigned long long out_cap, char* err, int err_len);
int mc_hex_dump(int pid, unsigned long long addr, unsigned long long len, char* out, int out_len);
int mc_patch_apply(int pid, unsigned long long addr, const unsigned char* bytes, unsigned long long len, const char* note, char* err, int err_len);
int mc_patch_restore(int pid, unsigned long long index, char* err, int err_len);
int mc_patch_list(char* out, int out_len);
int mc_freeze_add(int pid, unsigned long long addr, unsigned int size, unsigned long long value, const char* label, char* err, int err_len);
int mc_freeze_remove(unsigned long long index, char* err, int err_len);
int mc_freeze_list(char* out, int out_len);
unsigned long long mc_explorer_load(const char* path, char* err, int err_len);
int mc_explorer_classes(const char* filter, char* out, int out_len, unsigned long long* count_out);
int mc_explorer_members(unsigned long long class_index, char* out, int out_len);
void mc_error_log_configure(const char* path);
void mc_error_log_poll();
int mc_error_log_tail(int n, char* out, int out_len);
int mc_poll_logs(char* out, int out_len);
void mc_ui_log(const char* msg);
int mc_unity_report(int pid, char* out, int out_len);
unsigned long long mc_read_esp(int pid, void* out, unsigned long long cap, int* screen_w, int* screen_h, int* local_id, int* local_team);
void mc_shutdown();
}

namespace Modding {

// callbacks registrados pelo main.cpp (set_attach_callbacks)
static AttachCallback g_on_attach;
static AttachCallback g_on_inject;

namespace {

constexpr int kTextCap = 32768; // buffers de texto grandes (listas)
constexpr int kErrCap = 512;

struct EspRow {
    int player_id = 0;
    int team = -1;
    int health = 0;
    unsigned int flags = 0;
    float head[2] = {0.f, 0.f};
    float feet[2] = {0.f, 0.f};
    float distance = 0.f;
    char name[64] = {};
};

struct State {
    int pid = -1;
    std::string package;
    bool have_package = false;

    // Editor de memoria
    char addr_buf[32] = {};
    unsigned long long edit_addr = 0;
    int edit_size = 4;
    char edit_buf[64] = {};
    unsigned long long edit_live = 0;
    bool edit_frozen = false;

    // Scanner de strings
    char string_buf[128] = {};
    int string_mode = 0; // 0 utf-8, 1 utf-16
    std::vector<unsigned long long> string_hits;

    // Scanner de padrao
    char pattern_buf[256] = {};
    std::vector<unsigned long long> pattern_hits;

    // Hex dump
    char hex_text[kTextCap] = {};

    // Patch manual
    char patch_hex[256] = {};
    char patch_note[128] = {};

    // Explorer
    char dump_path[256] = "reports/estilobr/roxforge_dump.tsv";
    char class_filter[96] = {};
    std::vector<std::string> class_rows;
    unsigned long long class_total = 0;
    int selected_class = -1;
    std::vector<std::string> member_rows;
    char status[512] = {};

    // ESP
    std::vector<EspRow> esp_rows;
    int esp_w = 0, esp_h = 0, esp_local_id = 0, esp_local_team = -1;

    // Injecao assincrona
    std::future<int> inject_future;
    bool inject_running = false;

    // Diagnostico
    char diag_report[kTextCap] = {};
};

State& state() {
    static State s;
    return s;
}

std::vector<std::string> split_lines(const char* text) {
    std::vector<std::string> out;
    if (!text) return out;
    const char* p = text;
    while (*p) {
        const char* nl = std::strchr(p, '\n');
        if (!nl) {
            out.emplace_back(p);
            break;
        }
        out.emplace_back(p, static_cast<std::size_t>(nl - p));
        p = nl + 1;
    }
    return out;
}

std::string to_hex(unsigned long long v) {
    char b[24];
    std::snprintf(b, sizeof(b), "%llx", v);
    return std::string(b);
}

bool parse_hex_ull(const char* text, unsigned long long& out) {
    if (!text || !*text) return false;
    const char* p = text;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    unsigned long long v = 0;
    for (; *p; ++p) {
        int d;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (*p >= 'a' && *p <= 'f') d = *p - 'a' + 10;
        else if (*p >= 'A' && *p <= 'F') d = *p - 'A' + 10;
        else return false;
        v = (v << 4) | static_cast<unsigned long long>(d);
    }
    out = v;
    return true;
}

bool parse_hex_bytes(const char* text, std::vector<unsigned char>& out) {
    out.clear();
    int hi = -1;
    for (const char* p = text; *p; ++p) {
        int d;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (*p >= 'a' && *p <= 'f') d = *p - 'a' + 10;
        else if (*p >= 'A' && *p <= 'F') d = *p - 'A' + 10;
        else if (*p == ' ' || *p == '\t') continue;
        else return false;
        if (hi < 0) {
            hi = d;
        } else {
            out.push_back(static_cast<unsigned char>((hi << 4) | d));
            hi = -1;
        }
    }
    return hi < 0 && !out.empty();
}

void read_live(State& s) {
    if (s.pid <= 0 || s.edit_addr == 0) return;
    unsigned char tmp[8] = {};
    if (mc_read_mem(s.pid, s.edit_addr, tmp, 8) == 8) {
        std::memcpy(&s.edit_live, tmp, 8);
    }
}

void set_status(State& s, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(s.status, sizeof(s.status), fmt, ap);
    va_end(ap);
}

void draw_target(State& s, const LogCallback& log) {
    ImGui::Text("PID externo: %d | Package: %s", s.pid, s.package.c_str());
    if (s.pid <= 0) {
        ImGui::TextColored(ImVec4(1.f, .4f, .4f, 1.f), "Nao anexado.");
    }
    if (ImGui::Button("Reanexar PID")) {
        if (!g_on_attach) {
            set_status(s, "callbacks de anexo nao registrados");
        } else {
            const int pid = g_on_attach(s.package);
            if (pid > 0) {
                s.pid = pid;
                mc_set_attach(pid, s.package.c_str());
                log("Modding: anexado ao PID " + std::to_string(pid));
                set_status(s, "anexado ao PID %d", pid);
            } else {
                set_status(s, "package nao localizado no host");
            }
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(s.inject_running || s.package.empty());
    if (ImGui::Button("Injetar Runtime")) {
        if (!g_on_inject) {
            set_status(s, "callback de injecao nao registrado");
        } else {
            const std::string pkg = s.package;
            s.inject_running = true;
            s.inject_future = std::async(std::launch::async, [pkg] {
                return g_on_inject(pkg);
            });
            log("Modding: injecao iniciada em " + pkg);
        }
    }
    ImGui::EndDisabled();
    if (s.inject_running) {
        if (s.inject_future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const int pid = s.inject_future.get();
            s.inject_running = false;
            if (pid > 0) {
                s.pid = pid;
                mc_set_attach(pid, s.package.c_str());
                set_status(s, "injecao concluida, PID %d", pid);
            } else {
                set_status(s, "injecao falhou");
            }
        } else {
            ImGui::TextColored(ImVec4(1.f, .78f, .2f, 1.f), "Injetando...");
        }
    }
    ImGui::Separator();
    if (ImGui::CollapsingHeader("Runtime (diagnostico)")) {
        if (ImGui::Button("Gerar relatorio")) {
            if (s.pid > 0) {
                mc_unity_report(s.pid, s.diag_report, sizeof(s.diag_report));
            } else {
                std::snprintf(s.diag_report, sizeof(s.diag_report), "PID invalido.\n");
            }
        }
        if (s.diag_report[0]) ImGui::TextUnformatted(s.diag_report);
    }
}

static void draw_editor(State& s) {
    if (!ImGui::CollapsingHeader("Editor de memoria", ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::InputText("Endereco", s.addr_buf, sizeof(s.addr_buf));
    ImGui::SetNextItemWidth(120);
    ImGui::Combo("Tamanho", &s.edit_size, "1\0 2\0 4\0 8\0");
    if (ImGui::Button("Ir")) {
        if (!parse_hex_ull(s.addr_buf, s.edit_addr)) {
            set_status(s, "endereco invalido");
        } else {
            read_live(s);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Ler")) read_live(s);
    ImGui::Text("Valor vivo: %llu (%llx)", s.edit_live, s.edit_live);
    ImGui::InputText("Novo valor (u64)", s.edit_buf, sizeof(s.edit_buf));
    if (ImGui::Button("Escrever") && s.pid > 0 && s.edit_addr) {
        unsigned long long v = 0;
        if (parse_hex_ull(s.edit_buf, v)) {
            const long long n = mc_write_mem(s.pid, s.edit_addr, reinterpret_cast<const unsigned char*>(&v), static_cast<unsigned long long>(s.edit_size));
            set_status(s, n > 0 ? "escrito (%lld bytes)" : "falha ao escrever", n);
            read_live(s);
        } else {
            set_status(s, "valor invalido");
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(s.edit_frozen ? "Descongelar" : "Congelar") && s.pid > 0 && s.edit_addr) {
        unsigned long long v = 0;
        if (!s.edit_frozen) {
            if (!parse_hex_ull(s.edit_buf, v)) v = s.edit_live;
            char err[kErrCap] = {};
            const int rc = mc_freeze_add(s.pid, s.edit_addr, static_cast<unsigned int>(s.edit_size), v, "editor", err, sizeof(err));
            if (rc == 0) {
                s.edit_frozen = true;
                set_status(s, "congelado em %llx", s.edit_addr);
            } else {
                set_status(s, "freeze: %s", err);
            }
        } else {
            // remove o freeze deste endereco
            char fl[kTextCap] = {};
            mc_freeze_list(fl, sizeof(fl));
            int idx = 0, target = -1;
            for (const auto& line : split_lines(fl)) {
                if (line.rfind(to_hex(s.edit_addr), 0) == 0) {
                    target = idx;
                    break;
                }
                ++idx;
            }
            if (target >= 0) {
                char err[kErrCap] = {};
                mc_freeze_remove(static_cast<unsigned long long>(target), err, sizeof(err));
                s.edit_frozen = false;
                set_status(s, "freeze removido");
            } else {
                s.edit_frozen = false;
            }
        }
    }
    char fl[kTextCap] = {};
    mc_freeze_list(fl, sizeof(fl));
    int idx = 0;
    for (const auto& line : split_lines(fl)) {
        ImGui::Text("freeze[%d] %s", idx, line.c_str());
        ImGui::SameLine();
        ImGui::PushID(2000 + idx);
        if (ImGui::SmallButton("x")) {
            char err[kErrCap] = {};
            mc_freeze_remove(static_cast<unsigned long long>(idx), err, sizeof(err));
        }
        ImGui::PopID();
        ++idx;
    }
}

static void draw_scanner(State& s) {
    if (!ImGui::CollapsingHeader("Scanner", ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::InputText("Texto", s.string_buf, sizeof(s.string_buf));
    ImGui::SetNextItemWidth(140);
    ImGui::Combo("Encoding", &s.string_mode, "UTF-8\0UTF-16LE\0");
    ImGui::SameLine();
    if (ImGui::Button("Buscar##str") && s.pid > 0 && s.string_buf[0]) {
        s.string_hits.assign(1024, 0);
        const auto n = mc_scan_string(s.pid, s.string_buf, s.string_mode, 1024, s.string_hits.data(), s.string_hits.size());
        s.string_hits.resize(static_cast<std::size_t>(n));
        set_status(s, "%zu resultados de string", s.string_hits.size());
    }
    ImGui::TextDisabled("Resultados de string: %zu", s.string_hits.size());
    ImGui::Separator();
    ImGui::InputText("Padrao IDA (ex: 48 8B ?? 3B)", s.pattern_buf, sizeof(s.pattern_buf));
    ImGui::SameLine();
    if (ImGui::Button("Escanear##pat") && s.pid > 0 && s.pattern_buf[0]) {
        s.pattern_hits.assign(1024, 0);
        char err[kErrCap] = {};
        const auto n = mc_scan_pattern(s.pid, s.pattern_buf, 1024, s.pattern_hits.data(), s.pattern_hits.size(), err, sizeof(err));
        s.pattern_hits.resize(static_cast<std::size_t>(n));
        if (err[0]) set_status(s, "%s", err);
        else set_status(s, "%zu resultados de padrao", s.pattern_hits.size());
    }
    ImGui::TextDisabled("Resultados de padrao: %zu", s.pattern_hits.size());
    if (ImGui::BeginChild("##modhits", ImVec2(0, 200), ImGuiChildFlags_Borders)) {
        for (const auto h : s.string_hits) {
            ImGui::PushID(static_cast<int>(h & 0x7fffffff));
            if (ImGui::Selectable(("str  " + to_hex(h)).c_str())) {
                std::snprintf(s.addr_buf, sizeof(s.addr_buf), "%llx", h);
                s.edit_addr = h;
                read_live(s);
            }
            ImGui::PopID();
        }
        for (const auto h : s.pattern_hits) {
            ImGui::PushID(static_cast<int>((h ^ 0x55555555) & 0x7fffffff));
            if (ImGui::Selectable(("pat  " + to_hex(h)).c_str())) {
                std::snprintf(s.addr_buf, sizeof(s.addr_buf), "%llx", h);
                s.edit_addr = h;
                read_live(s);
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    if (s.edit_addr) {
        if (ImGui::Button("Hex dump (256B)")) {
            mc_hex_dump(s.pid, s.edit_addr, 256, s.hex_text, sizeof(s.hex_text));
        }
        if (s.hex_text[0]) ImGui::TextUnformatted(s.hex_text);
    }
}

static void draw_patches(State& s) {
    if (!ImGui::CollapsingHeader("Patches", ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::TextDisabled("Endereco alvo: %s (selecione no Editor/Scanner)", s.addr_buf);
    ImGui::InputText("Bytes hex (ex: 90 90 c3)", s.patch_hex, sizeof(s.patch_hex));
    ImGui::InputText("Nota", s.patch_note, sizeof(s.patch_note));
    if (ImGui::Button("Aplicar") && s.pid > 0 && s.edit_addr) {
        std::vector<unsigned char> bytes;
        if (!parse_hex_bytes(s.patch_hex, bytes)) {
            set_status(s, "bytes invalidos");
        } else {
            char err[kErrCap] = {};
            const int rc = mc_patch_apply(s.pid, s.edit_addr, bytes.data(), bytes.size(), s.patch_note, err, sizeof(err));
            if (rc == 0) set_status(s, "patch aplicado (%zu bytes)", bytes.size());
            else set_status(s, "patch: %s", err);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("NOP x1")) std::snprintf(s.patch_hex, sizeof(s.patch_hex), "90");
    ImGui::SameLine();
    if (ImGui::Button("RET")) std::snprintf(s.patch_hex, sizeof(s.patch_hex), "c3");
    ImGui::SameLine();
    if (ImGui::Button("return false")) std::snprintf(s.patch_hex, sizeof(s.patch_hex), "31 c0 c3");
    ImGui::SameLine();
    if (ImGui::Button("return true")) std::snprintf(s.patch_hex, sizeof(s.patch_hex), "b8 01 00 00 00 c3");
    char pl[kTextCap] = {};
    mc_patch_list(pl, sizeof(pl));
    int idx = 0;
    for (const auto& line : split_lines(pl)) {
        ImGui::Text("[%d] %s", idx, line.c_str());
        ImGui::SameLine();
        ImGui::PushID(1000 + idx);
        if (ImGui::SmallButton("restaurar")) {
            char err[kErrCap] = {};
            const int rc = mc_patch_restore(s.pid, static_cast<unsigned long long>(idx), err, sizeof(err));
            if (rc == 0) set_status(s, "restaurado");
            else set_status(s, "restore: %s", err);
        }
        ImGui::PopID();
        ++idx;
    }
}

static void draw_explorer(State& s) {
    if (!ImGui::CollapsingHeader("IL2CPP Explorer (Roxforge)")) return;
    ImGui::InputText("Dump TSV", s.dump_path, sizeof(s.dump_path));
    if (ImGui::Button("Carregar dump")) {
        char err[kErrCap] = {};
        const auto n = mc_explorer_load(s.dump_path, err, sizeof(err));
        if (n) set_status(s, "%llu classes carregadas", n);
        else set_status(s, "%s", err[0] ? err : "dump vazio");
    }
    ImGui::InputText("Filtro", s.class_filter, sizeof(s.class_filter));
    ImGui::SameLine();
    if (ImGui::Button("Listar")) {
        char buf[kTextCap] = {};
        unsigned long long total = 0;
        mc_explorer_classes(s.class_filter, buf, sizeof(buf), &total);
        s.class_rows = split_lines(buf);
        s.class_total = total;
        s.selected_class = -1;
        s.member_rows.clear();
        set_status(s, "%llu classes (mostrando %zu)", total, s.class_rows.size());
    }
    ImGui::TextDisabled("%zu classes visiveis de %llu", s.class_rows.size(), s.class_total);
    if (ImGui::BeginChild("##modclasses", ImVec2(0, 220), ImGuiChildFlags_Borders)) {
        int i = 0;
        for (const auto& row : s.class_rows) {
            ImGui::PushID(3000 + i);
            if (ImGui::Selectable(row.c_str(), s.selected_class == i)) {
                s.selected_class = i;
                char buf[kTextCap] = {};
                mc_explorer_members(static_cast<unsigned long long>(i), buf, sizeof(buf));
                s.member_rows = split_lines(buf);
            }
            ImGui::PopID();
            ++i;
        }
    }
    ImGui::EndChild();
    if (s.selected_class >= 0) {
        ImGui::TextDisabled("%zu membros", s.member_rows.size());
        ImGui::BeginChild("##modmembers", ImVec2(0, 220), ImGuiChildFlags_Borders);
        for (const auto& m : s.member_rows) ImGui::TextUnformatted(m.c_str());
        ImGui::EndChild();
    }
}

static void draw_esp(State& s) {
    if (!ImGui::CollapsingHeader("ESP (snapshot do runtime)", ImGuiTreeNodeFlags_DefaultOpen)) return;
    if (s.pid <= 0) {
        ImGui::TextDisabled("anexe a um processo primeiro");
        return;
    }
    s.esp_rows.assign(64, EspRow{});
    const auto n = mc_read_esp(s.pid, s.esp_rows.data(), s.esp_rows.size(), &s.esp_w, &s.esp_h, &s.esp_local_id, &s.esp_local_team);
    s.esp_rows.resize(static_cast<std::size_t>(n));
    if (n == 0) {
        ImGui::TextDisabled("sem snapshot (runtime nao injetado ou sessao inativa)");
        return;
    }
    ImGui::Text("tela %dx%d | local id %d | time %d | %zu atores validos", s.esp_w, s.esp_h, s.esp_local_id, s.esp_local_team, s.esp_rows.size());
    if (ImGui::BeginTable("##esptable", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("id");
        ImGui::TableSetupColumn("time");
        ImGui::TableSetupColumn("vida");
        ImGui::TableSetupColumn("dist");
        ImGui::TableSetupColumn("cabeca");
        ImGui::TableSetupColumn("nome");
        ImGui::TableHeadersRow();
        for (const auto& a : s.esp_rows) {
            const bool dead = (a.flags & (1u << 7)) != 0;
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::Text("%d", a.player_id);
            ImGui::TableNextColumn(); ImGui::Text("%d", a.team);
            ImGui::TableNextColumn();
            if (dead) ImGui::TextColored(ImVec4(.6f, .6f, .6f, 1.f), "morto");
            else ImGui::Text("%d", a.health);
            ImGui::TableNextColumn(); ImGui::Text("%.1f", a.distance);
            ImGui::TableNextColumn(); ImGui::Text("%.0f,%.0f", a.head[0], a.head[1]);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(a.name);
        }
        ImGui::EndTable();
    }
}

} // namespace

// ---------------- ciclo de vida ----------------

void configure_error_log(const std::string& path) {
    mc_error_log_configure(path.c_str());
}

void poll_error_log() {
    mc_error_log_poll();
}

std::string error_log_path() {
    char buf[1024] = {};
    // o nucleo expoe apenas o tail; o caminho configurado vive no main.cpp
    mc_error_log_tail(0, buf, sizeof(buf));
    return buf;
}

void shutdown() {
    mc_shutdown();
}

// ---------------- API principal ----------------

void draw(int target_pid, const std::string& package_name, const LogCallback& log) {
    State& s = state();
    if (!s.have_package) {
        s.package = package_name;
        s.have_package = true;
    }
    if (target_pid > 0 && target_pid != s.pid) {
        s.pid = target_pid;
        mc_set_attach(s.pid, s.package.c_str());
    }
    // drenar logs do nucleo para o painel do overlay
    char drained[kTextCap] = {};
    if (mc_poll_logs(drained, sizeof(drained)) > 0) {
        for (const auto& line : split_lines(drained)) log(line);
    }

    if (ImGui::BeginTabBar("##modding_tabs")) {
        if (ImGui::BeginTabItem("Alvo (Modding)")) {
            draw_target(s, log);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Editor")) {
            draw_editor(s);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Scanner")) {
            draw_scanner(s);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Patches")) {
            draw_patches(s);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("IL2CPP Explorer")) {
            draw_explorer(s);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("ESP")) {
            draw_esp(s);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (s.status[0]) ImGui::TextColored(ImVec4(1.f, .8f, .3f, 1.f), "%s", s.status);
}

void set_attach_callbacks(AttachCallback on_attach_cb, AttachCallback on_inject_cb) {
    state();
    g_on_attach = std::move(on_attach_cb);
    g_on_inject = std::move(on_inject_cb);
}

// ---------------- ESP no modo overlay ----------------

void draw_v25_overlay(float display_width, float display_height) {
    (void)display_width;
    (void)display_height;
    State& s = state();
    if (s.pid <= 0) return;
    s.esp_rows.assign(64, EspRow{});
    const auto n = mc_read_esp(s.pid, s.esp_rows.data(), s.esp_rows.size(), &s.esp_w, &s.esp_h, &s.esp_local_id, &s.esp_local_team);
    s.esp_rows.resize(static_cast<std::size_t>(n));
    if (n == 0) return;

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const bool have_screen = s.esp_w > 0 && s.esp_h > 0;
    const float vw = have_screen ? static_cast<float>(s.esp_w) : display_width;
    const float vh = have_screen ? static_cast<float>(s.esp_h) : display_height;
    for (const auto& a : s.esp_rows) {
        const bool dead = (a.flags & (1u << 7)) != 0;
        const bool enemy = (a.flags & (1u << 1)) != 0 || (s.esp_local_team >= 0 && a.team != s.esp_local_team);
        ImU32 color = dead ? IM_COL32(140, 140, 140, 200)
                           : (enemy ? IM_COL32(255, 60, 90, 220) : IM_COL32(70, 200, 120, 220));
        const ImVec2 head(a.head[0], a.head[1]);
        const ImVec2 feet(a.feet[0], a.feet[1]);
        const float h = feet.y - head.y;
        // projecao absurda descarta; h pequeno NAO descarta (regra do projeto)
        if (head.x < -vw * 0.5f || head.x > vw * 1.5f || head.y < -vh || feet.y > vh * 2.f) continue;
        const float w = std::max(6.f, h * 0.45f);
        dl->AddRect(ImVec2(head.x - w * .5f, head.y), ImVec2(head.x + w * .5f, feet.y), color);
        dl->AddLine(ImVec2(vw * .5f, vh), feet, color);
        if (a.name[0]) {
            dl->AddText(ImVec2(head.x - w * .5f, head.y - 16.f), color, a.name);
        }
        char hp[32];
        if (dead) std::snprintf(hp, sizeof(hp), "morto");
        else std::snprintf(hp, sizeof(hp), "%d", a.health);
        dl->AddText(ImVec2(head.x - w * .5f, feet.y + 2.f), color, hp);
    }
    char hud[96];
    std::snprintf(hud, sizeof(hud), "ESP: %zu atores", s.esp_rows.size());
    dl->AddText(ImVec2(12.f, 28.f), IM_COL32(255, 140, 220, 220), hud);
}

// ---------------- self test / relatorio CLI ----------------

bool self_test(std::string& report_out) {
    std::string r;
    bool ok = true;
    char buf[kTextCap] = {};

    r += "== Modding self-test (nucleo Rust mc_version=" + std::to_string(mc_version()) + ") ==\n";

    // 1) leitura de memoria do proprio processo
    const int self_pid = static_cast<int>(::getpid());
    unsigned long long probe_val = 0x4142434445464748ull;
    unsigned long long readback = 0;
    if (mc_read_mem(self_pid, reinterpret_cast<unsigned long long>(&probe_val),
                    reinterpret_cast<unsigned char*>(&readback), 8) == 8 && readback == probe_val) {
        r += "read_mem proprio processo: OK\n";
    } else {
        r += "read_mem proprio processo: FALHOU\n";
        ok = false;
    }

    // 2) patch apply/restore em pagina propria
    static unsigned char patch_target[4] = {0x11, 0x22, 0x33, 0x44};
    const unsigned char newb[2] = {0x90, 0x90};
    const unsigned long long addr = reinterpret_cast<unsigned long long>(patch_target);
    char err[kErrCap] = {};
    if (mc_patch_apply(self_pid, addr, newb, 2, "selftest", err, sizeof(err)) == 0) {
        const bool applied = patch_target[0] == 0x90 && patch_target[1] == 0x90;
        mc_patch_restore(self_pid, 0, err, sizeof(err));
        const bool restored = patch_target[0] == 0x11 && patch_target[1] == 0x22;
        r += (applied && restored) ? "patch apply/restore: OK\n" : "patch apply/restore: FALHOU\n";
        ok = ok && applied && restored;
    } else {
        r += std::string("patch apply: FALHOU (") + err + ")\n";
        ok = false;
    }

    // 3) scanner (padrao com wildcards sobre a propria pagina)
    unsigned long long hits[16] = {};
    const auto nhits = mc_scan_pattern(self_pid, "11 ?? 33", 16, hits, 16, err, sizeof(err));
    bool found = false;
    for (unsigned long long i = 0; i < nhits; ++i) {
        if (hits[i] == addr) found = true;
    }
    r += found ? "scan_pattern com wildcards: OK\n" : "scan_pattern com wildcards: FALHOU\n";
    ok = ok && found;

    // 4) parser de padrao invalido deve reportar erro
    if (mc_scan_pattern(self_pid, "zz", 16, hits, 16, err, sizeof(err)) == 0 && err[0]) {
        r += "padrao invalido reportado: OK\n";
    } else {
        r += "padrao invalido reportado: FALHOU\n";
        ok = false;
    }

    // 5) explorer TSV
    const auto nclasses = mc_explorer_load("reports/estilobr/roxforge_dump.tsv", err, sizeof(err));
    if (nclasses) {
        r += "explorer TSV: " + std::to_string(nclasses) + " classes\n";
        unsigned long long total = 0;
        char rows[kTextCap] = {};
        mc_explorer_classes("", rows, sizeof(rows), &total);
        if (total >= nclasses && rows[0]) {
            r += "explorer classes: OK (" + std::to_string(total) + " no filtro vazio)\n";
        } else {
            r += "explorer classes: FALHOU\n";
            ok = false;
        }
        bool have_members = false;
        for (unsigned long long ci = 0; ci < 200 && ci < nclasses && !have_members; ++ci) {
            char members[kTextCap] = {};
            mc_explorer_members(ci, members, sizeof(members));
            have_members = members[0] != 0;
        }
        if (have_members) {
            r += "explorer members: OK\n";
        } else {
            r += "explorer members: FALHOU (nenhuma das 200 primeiras tem membros)\n";
            ok = false;
        }
    } else {
        r += "explorer TSV: ausente (ok fora da raiz do projeto)\n";
    }

    // 6) unity report com pid invalido (texto seguro)
    mc_unity_report(-1, buf, sizeof(buf));
    r += buf[0] ? "unity_report pid -1: ok\n" : "unity_report pid -1: vazio\n";

    r += ok ? "RESULTADO: PASS\n" : "RESULTADO: FAIL\n";
    report_out = r;
    return ok;
}

bool unity_runtime_report(int target_pid, std::string& report_out) {
    char buf[kTextCap] = {};
    const int n = mc_unity_report(target_pid, buf, sizeof(buf));
    report_out.assign(buf, n > 0 ? static_cast<std::size_t>(n) : 0);
    return report_out.find("runtime: OK") != std::string::npos;
}

} // namespace Modding
