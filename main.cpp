// waydroid_external_overlay.cpp - Scanner, Disassembler, Xref, Range Scan & IL2CPP Dumper
// Overlay externo para Waydroid com janela decorada e adaptável
// Requer: sudo ./overlay (root para /proc/<pid>/mem)
// Compile manualmente:
// g++ -std=c++17 waydroid_external_overlay.cpp -o overlay \
//     imgui.cpp imgui_draw.cpp imgui_widgets.cpp \
//     backends/imgui_impl_glfw.cpp backends/imgui_impl_opengl3.cpp \
//     -lglfw -lGL -lX11 -lpthread -ldl -lstdc++fs

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <filesystem>

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>

#if defined(__linux__)
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#endif

#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include "modding.hpp"

namespace fs = std::filesystem;

// ---------- Estruturas ----------
struct LogLine {
    std::string time;
    std::string text;
};
struct MemoryRegion {
    uintptr_t start;
    uintptr_t end;
    bool readable;
    bool writable;
};
struct Hit {
    uintptr_t address;
    int32_t value;
};
struct PatternHit {
    uintptr_t address;
    std::string hex;
};
struct PointerHit {
    uintptr_t address;
    uintptr_t target;
};
struct XrefHit {
    uintptr_t address;
    std::string context_hex;
};
struct Il2CppDumpInfo {
    uintptr_t il2cpp_base = 0;
    uintptr_t metadata_addr = 0;
    size_t metadata_size = 0;
    bool is_protected = false;
    std::string status = "Não detectado";
};
struct CommandResult {
    int exit_code = -1;
    std::string output;
};

// ---------- Utilitários ----------
static std::string now_hms() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_r(&t, &tm);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%H:%M:%S");
    return oss.str();
}
static fs::path executable_directory() {
    std::error_code ec;
    fs::path exe=fs::read_symlink("/proc/self/exe",ec);
    if(!ec&&!exe.empty())return exe.parent_path();
    return fs::current_path(ec);
}

static void add_log(std::vector<LogLine>& logs, const std::string& text) {
    logs.push_back({now_hms(), text});
    if (logs.size() > 300) logs.erase(logs.begin(), logs.begin() + static_cast<long>(logs.size() - 300));
}
static std::string exec_command(const char* cmd) {
    std::array<char, 256> buffer;
    std::string result;
    FILE* pipe = popen(cmd, "r");
    if (!pipe) return "";
    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr)
        result += buffer.data();
    pclose(pipe);
    return result;
}
static std::string shell_quote(const std::string& value) {
    std::string quoted = "'";
    for (char c : value) {
        if (c == '\'') quoted += "'\\''";
        else quoted += c;
    }
    quoted += "'";
    return quoted;
}
static std::string injection_script_path() {
#ifdef WAYDROID_OVERLAY_SOURCE_DIR
    fs::path source_script = fs::path(WAYDROID_OVERLAY_SOURCE_DIR) / "tools" / "inject_il2cpp.sh";
    if (fs::exists(source_script)) return source_script.string();
#endif
    fs::path local_script = fs::current_path() / "tools" / "inject_il2cpp.sh";
    if (fs::exists(local_script)) return local_script.string();
    return {};
}
static CommandResult run_injection(const std::string& package, const std::string& abi) {
    CommandResult result;
    std::string script = injection_script_path();
    if (script.empty()) {
        result.output = "Script tools/inject_il2cpp.sh nao encontrado.";
        return result;
    }

    std::string command = shell_quote(script) + " " + shell_quote(package) + " " +
                          shell_quote(abi) + " 2>&1";
    std::array<char, 512> buffer{};
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        result.output = "Falha ao iniciar o processo de injecao.";
        return result;
    }
    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) result.output += buffer.data();
    int status = pclose(pipe);
    if (WIFEXITED(status)) result.exit_code = WEXITSTATUS(status);
    return result;
}
static std::string v25_injection_script_path() {
#ifdef WAYDROID_OVERLAY_SOURCE_DIR
    fs::path source_script = fs::path(WAYDROID_OVERLAY_SOURCE_DIR) / "tools" / "inject_v26_runtime.sh";
    if (fs::exists(source_script)) return source_script.string();
#endif
    fs::path local_script = fs::current_path() / "tools" / "inject_v26_runtime.sh";
    if (fs::exists(local_script)) return local_script.string();
    return {};
}

static CommandResult run_v25_injection(const std::string& package) {
    CommandResult result;
    const std::string script = v25_injection_script_path();
    if (script.empty()) {
        result.output = "Script tools/inject_v26_runtime.sh nao encontrado.";
        return result;
    }
    // O script exige root (waydroid shell); escala automaticamente quando possivel.
    std::string prefix;
    if (geteuid() != 0) {
        FILE* probe = popen("sudo -n true 2>/dev/null", "r");
        const bool passwordless = probe && pclose(probe) == 0;
        if (passwordless) {
            prefix = "sudo -n ";
        } else {
            result.output = "A injecao exige root (sudo sem senha indisponivel).";
            return result;
        }
    }
    const std::string command = prefix + shell_quote(script) + " " + shell_quote(package) + " 2>&1";
    std::array<char, 512> buffer{};
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        result.output = "Falha ao iniciar a injecao do runtime ESP/hitbox.";
        return result;
    }
    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) result.output += buffer.data();
    const int status = pclose(pipe);
    if (WIFEXITED(status)) result.exit_code = WEXITSTATUS(status);
    return result;
}

static void add_command_output(std::vector<LogLine>& logs, const std::string& output) {
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty()) add_log(logs, line);
    }
}

// ---------- PID Detection ----------
static bool waydroid_running() {
    std::string out = exec_command("pidof waydroid-session || systemctl is-active waydroid-container");
    return !out.empty();
}
static std::vector<int> find_all_host_pids_by_package(const std::string& package) {
    std::vector<int> pids;
    if (package.empty()) return pids;
    std::string cmd = "ps -eo pid,cmd | grep -E '" + package + "|app_process' | grep -v grep";
    std::string out = exec_command(cmd.c_str());
    std::istringstream iss(out);
    std::string line;
    while (std::getline(iss, line)) {
        std::istringstream linestream(line);
        int pid = -1;
        if (linestream >> pid) {
            std::string cmdline_path = "/proc/" + std::to_string(pid) + "/cmdline";
            std::ifstream cmdfile(cmdline_path);
            std::string cmdline((std::istreambuf_iterator<char>(cmdfile)),
                                std::istreambuf_iterator<char>());
            std::replace(cmdline.begin(), cmdline.end(), '\0', ' ');
            if (cmdline.find(package) != std::string::npos) {
                pids.push_back(pid);
            }
        }
    }
    return pids;
}

static bool host_pid_maps_contains(int pid, const std::string& needle) {
    if (pid <= 0 || needle.empty()) return false;
    std::ifstream maps("/proc/" + std::to_string(pid) + "/maps");
    std::string line;
    while (std::getline(maps, line)) if (line.find(needle) != std::string::npos) return true;
    return false;
}

static int find_injected_host_pid_by_package(const std::string& package) {
    const auto pids = find_all_host_pids_by_package(package);
    for (int pid : pids) {
        if (host_pid_maps_contains(pid, "libwaydroid_v25_runtime.so")) return pid;
    }
    return -1;
}

static int best_host_pid_by_package(const std::string& package) {
    const int injected = find_injected_host_pid_by_package(package);
    if (injected > 0) return injected;
    const auto pids = find_all_host_pids_by_package(package);
    return pids.empty() ? -1 : pids.front();
}

// ---------- Acesso à memória ----------
static int open_proc_mem(int host_pid, int flags) {
    std::string path = "/proc/" + std::to_string(host_pid) + "/mem";
    return open(path.c_str(), flags);
}
static bool read_process_memory(int host_pid, uintptr_t address, void* buffer, size_t size) {
    int fd = open_proc_mem(host_pid, O_RDONLY);
    if (fd < 0) return false;
    bool ok = false;
    if (lseek64(fd, static_cast<off64_t>(address), SEEK_SET) != -1) {
        ssize_t n = read(fd, buffer, size);
        ok = (static_cast<size_t>(n) == size);
    }
    close(fd);
    return ok;
}
static bool write_process_memory(int host_pid, uintptr_t address, const void* buffer, size_t size) {
    int fd = open_proc_mem(host_pid, O_WRONLY);
    if (fd < 0) return false;
    bool ok = false;
    if (lseek64(fd, static_cast<off64_t>(address), SEEK_SET) != -1) {
        ssize_t n = write(fd, buffer, size);
        ok = (static_cast<size_t>(n) == size);
    }
    close(fd);
    return ok;
}

// ---------- Memory Maps ----------
static std::vector<MemoryRegion> get_memory_maps(int host_pid) {
    std::string maps_path = "/proc/" + std::to_string(host_pid) + "/maps";
    std::ifstream maps(maps_path);
    std::vector<MemoryRegion> regions;
    std::string line;
    while (std::getline(maps, line)) {
        uintptr_t start, end;
        char perms[5] = {};
        if (sscanf(line.c_str(), "%lx-%lx %4s", &start, &end, perms) == 3) {
            MemoryRegion r{start, end, (perms[0] == 'r'), (perms[1] == 'w')};
            regions.push_back(r);
        }
    }
    return regions;
}

// ---------- Tamanho do ponteiro ----------
static size_t get_pointer_size(int host_pid) {
    auto regions = get_memory_maps(host_pid);
    for (const auto& r : regions) {
        if (r.end > 0xFFFFFFFFULL)
            return 8;
    }
    return 4;
}

// ---------- Busca por string (com suporte a Range) ----------
static std::vector<uintptr_t> find_string_in_memory(int pid, const std::string& needle, uintptr_t limit_start = 0, uintptr_t limit_end = 0) {
    std::vector<uintptr_t> results;
    auto regions = get_memory_maps(pid);
    int fd = open_proc_mem(pid, O_RDONLY);
    if (fd < 0) return results;
    std::array<char, 4096> buffer;
    for (const auto& reg : regions) {
        if (!reg.readable) continue;
        uintptr_t r_start = reg.start;
        uintptr_t r_end = reg.end;
        if (limit_start != 0 || limit_end != 0) {
            if (r_end <= limit_start || r_start >= limit_end) continue;
            r_start = std::max(r_start, limit_start);
            r_end = std::min(r_end, limit_end);
        }
        if (r_end - r_start > 80*1024*1024) continue;

        uintptr_t addr = r_start;
        while (addr < r_end) {
            size_t chunk = std::min<size_t>(buffer.size(), r_end - addr);
            if (pread64(fd, buffer.data(), chunk, static_cast<off64_t>(addr)) == static_cast<ssize_t>(chunk)) {
                for (size_t i = 0; i + needle.size() <= chunk; ++i) {
                    if (std::memcmp(buffer.data() + i, needle.c_str(), needle.size()) == 0) {
                        results.push_back(addr + i);
                    }
                }
            }
            addr += chunk;
        }
    }
    close(fd);
    return results;
}

// ---------- Scanner: int32 (com suporte a Range) ----------
static std::vector<Hit> scan_memory(int pid, int32_t value, std::vector<LogLine>& logs, uintptr_t limit_start = 0, uintptr_t limit_end = 0) {
    std::vector<Hit> hits;
    auto regions = get_memory_maps(pid);
    if (regions.empty()) {
        add_log(logs, "Falha ao ler /proc/<pid>/maps");
        return hits;
    }
    int fd = open_proc_mem(pid, O_RDONLY);
    if (fd < 0) {
        add_log(logs, "Falha ao abrir /proc/<pid>/mem");
        return hits;
    }
    std::array<int32_t, 4096> buffer;
    for (const auto& reg : regions) {
        if (!reg.readable) continue;
        uintptr_t r_start = reg.start;
        uintptr_t r_end = reg.end;
        if (limit_start != 0 || limit_end != 0) {
            if (r_end <= limit_start || r_start >= limit_end) continue;
            r_start = std::max(r_start, limit_start);
            r_end = std::min(r_end, limit_end);
        }
        if (r_end - r_start > 150*1024*1024) continue;

        uintptr_t addr = r_start;
        while (addr < r_end) {
            size_t chunk = std::min<size_t>(buffer.size() * sizeof(int32_t), r_end - addr);
            if (pread64(fd, buffer.data(), chunk, static_cast<off64_t>(addr)) == static_cast<ssize_t>(chunk)) {
                for (size_t i = 0; i < chunk / sizeof(int32_t); ++i) {
                    if (buffer[i] == value) {
                        hits.push_back({addr + i * sizeof(int32_t), buffer[i]});
                        if (hits.size() >= 8000) {
                            close(fd);
                            add_log(logs, "Muitos resultados (limitado)");
                            return hits;
                        }
                    }
                }
            }
            addr += chunk;
        }
    }
    close(fd);
    add_log(logs, "Scan finalizado: " + std::to_string(hits.size()) + " hits");
    return hits;
}

// ---------- Scanner: hex pattern (com suporte a Range) ----------
static std::vector<PatternHit> scan_pattern(int pid, const std::vector<uint8_t>& pattern, std::vector<LogLine>& logs, uintptr_t limit_start = 0, uintptr_t limit_end = 0) {
    std::vector<PatternHit> results;
    auto regions = get_memory_maps(pid);
    if (regions.empty()) {
        add_log(logs, "Falha ao ler maps");
        return results;
    }
    int fd = open_proc_mem(pid, O_RDONLY);
    if (fd < 0) {
        add_log(logs, "Falha ao abrir mem");
        return results;
    }
    std::array<uint8_t, 4096> buffer;
    for (const auto& reg : regions) {
        if (!reg.readable) continue;
        uintptr_t r_start = reg.start;
        uintptr_t r_end = reg.end;
        if (limit_start != 0 || limit_end != 0) {
            if (r_end <= limit_start || r_start >= limit_end) continue;
            r_start = std::max(r_start, limit_start);
            r_end = std::min(r_end, limit_end);
        }
        if (r_end - r_start > 80*1024*1024) continue;

        uintptr_t addr = r_start;
        while (addr < r_end) {
            size_t chunk = std::min<size_t>(buffer.size(), r_end - addr);
            if (pread64(fd, buffer.data(), chunk, static_cast<off64_t>(addr)) == static_cast<ssize_t>(chunk)) {
                for (size_t i = 0; i + pattern.size() <= chunk; ++i) {
                    if (std::memcmp(buffer.data() + i, pattern.data(), pattern.size()) == 0) {
                        PatternHit hit;
                        hit.address = addr + i;
                        std::ostringstream oss;
                        for (size_t j = 0; j < std::min(pattern.size(), size_t(8)); ++j)
                            oss << std::hex << std::setw(2) << std::setfill('0') << (int)pattern[j];
                        hit.hex = oss.str();
                        results.push_back(hit);
                        if (results.size() >= 5000) {
                            close(fd);
                            add_log(logs, "Muitos resultados (limitado)");
                            return results;
                        }
                    }
                }
            }
            addr += chunk;
        }
    }
    close(fd);
    add_log(logs, "Scan pattern: " + std::to_string(results.size()) + " ocorrências");
    return results;
}

// ---------- Disassembler: find pointers ----------
static std::vector<PointerHit> find_pointers(int pid, uintptr_t target, size_t ptr_size, std::vector<LogLine>& logs) {
    std::vector<PointerHit> results;
    auto regions = get_memory_maps(pid);
    if (regions.empty()) return results;
    int fd = open_proc_mem(pid, O_RDONLY);
    if (fd < 0) return results;
    std::array<uint8_t, 4096> buffer;
    for (const auto& reg : regions) {
        if (!reg.readable || reg.end - reg.start > 150*1024*1024) continue;
        uintptr_t addr = reg.start;
        while (addr < reg.end) {
            size_t chunk = std::min<size_t>(buffer.size(), reg.end - addr);
            if (pread64(fd, buffer.data(), chunk, static_cast<off64_t>(addr)) == static_cast<ssize_t>(chunk)) {
                for (size_t i = 0; i + ptr_size <= chunk; i += ptr_size) {
                    uintptr_t val = 0;
                    if (ptr_size == 8) std::memcpy(&val, buffer.data() + i, 8);
                    else { uint32_t val32; std::memcpy(&val32, buffer.data() + i, 4); val = val32; }
                    if (val == target) {
                        results.push_back({addr + i, target});
                        if (results.size() >= 5000) { close(fd); return results; }
                    }
                }
            }
            addr += chunk;
        }
    }
    close(fd);
    return results;
}

// ---------- Xref Scanner ----------
static std::vector<XrefHit> find_xrefs(int pid, uintptr_t target, size_t ptr_size, std::vector<LogLine>& logs) {
    std::vector<XrefHit> results;
    auto regions = get_memory_maps(pid);
    int fd = open_proc_mem(pid, O_RDONLY);
    if (fd < 0) return results;

    std::vector<uint8_t> target_bytes(ptr_size);
    std::memcpy(target_bytes.data(), &target, ptr_size);

    std::array<uint8_t, 4096> buffer;
    for (const auto& reg : regions) {
        if (!reg.readable || reg.end - reg.start > 150*1024*1024) continue;
        uintptr_t addr = reg.start;
        while (addr < reg.end) {
            size_t chunk = std::min<size_t>(buffer.size(), reg.end - addr);
            if (pread64(fd, buffer.data(), chunk, static_cast<off64_t>(addr)) == static_cast<ssize_t>(chunk)) {
                for (size_t i = 0; i + ptr_size <= chunk; ++i) {
                    if (std::memcmp(buffer.data() + i, target_bytes.data(), ptr_size) == 0) {
                        XrefHit hit;
                        hit.address = addr + i;
                        uintptr_t ctx_start = (hit.address >= 16) ? hit.address - 16 : 0;
                        size_t ctx_size = 32;
                        std::vector<uint8_t> ctx_buf(ctx_size, 0);
                        ssize_t read_bytes = pread64(fd, ctx_buf.data(), ctx_size, static_cast<off64_t>(ctx_start));
                        if (read_bytes > 0) {
                            std::ostringstream oss;
                            for (size_t k = 0; k < (size_t)read_bytes; ++k) {
                                oss << std::hex << std::setw(2) << std::setfill('0') << (int)ctx_buf[k] << " ";
                                if ((k + 1) % 16 == 0) oss << "\n";
                            }
                            hit.context_hex = oss.str();
                        } else {
                            hit.context_hex = "Falha ao ler contexto";
                        }
                        results.push_back(hit);
                        if (results.size() >= 5000) { close(fd); return results; }
                    }
                }
            }
            addr += chunk;
        }
    }
    close(fd);
    add_log(logs, "Xrefs encontrados: " + std::to_string(results.size()));
    return results;
}

// ---------- Hex dump ----------
static std::string hex_dump_memory(int pid, uintptr_t addr, size_t length) {
    std::vector<uint8_t> buf(length);
    if (!read_process_memory(pid, addr, buf.data(), length)) return "Falha na leitura";
    std::ostringstream oss;
    for (size_t i = 0; i < length; ++i) {
        oss << std::hex << std::setw(2) << std::setfill('0') << (int)buf[i] << " ";
        if ((i + 1) % 16 == 0 && i + 1 < length) oss << "\n";
    }
    return oss.str();
}

// ---------- Parse hex string ----------
static std::vector<uint8_t> parse_hex_pattern(const std::string& input) {
    std::string cleaned;
    for (char c : input) if (c != ' ' && c != '\t' && c != '\n' && c != '\r') cleaned += c;
    if (cleaned.size() % 2 != 0) return {};
    std::vector<uint8_t> bytes;
    for (size_t i = 0; i < cleaned.size(); i += 2) {
        std::string byteStr = cleaned.substr(i, 2);
        char* end; long byte = strtol(byteStr.c_str(), &end, 16);
        if (*end != 0) return {};
        bytes.push_back(static_cast<uint8_t>(byte));
    }
    return bytes;
}

// ---------- IL2CPP Dumper com Bypass ----------
static uintptr_t find_module_base(int pid, const std::string& module) {
    std::string maps = "/proc/" + std::to_string(pid) + "/maps";
    std::ifstream f(maps);
    std::string line;
    while (std::getline(f, line)) {
        if (line.find(module) != std::string::npos) {
            uintptr_t base = 0;
            sscanf(line.c_str(), "%lx", &base);
            return base;
        }
    }
    return 0;
}

static bool find_il2cpp_metadata(int pid, Il2CppDumpInfo& info, std::vector<LogLine>& logs) {
    info.il2cpp_base = find_module_base(pid, "libil2cpp.so");
    if (info.il2cpp_base == 0) {
        add_log(logs, "libil2cpp.so não encontrado");
        info.status = "libil2cpp.so não encontrado";
        return false;
    }
    char hex_buf[32];
    snprintf(hex_buf, sizeof(hex_buf), "%lx", info.il2cpp_base);
    add_log(logs, "il2cpp.so base: 0x" + std::string(hex_buf));

    std::vector<uint8_t> magic = {0xAF, 0x1B, 0xB1, 0xFA}; // GlobalMetadata magic
    auto hits = scan_pattern(pid, magic, logs, info.il2cpp_base, info.il2cpp_base + 0x30000000ULL);
    if (!hits.empty()) {
        info.metadata_addr = hits[0].address;
        info.metadata_size = 0x2000000; // 32MB estimado
        info.is_protected = false;
        info.status = "Encontrado (normal)";
        snprintf(hex_buf, sizeof(hex_buf), "%lx", info.metadata_addr);
        add_log(logs, "[SUCESSO] Metadata em 0x" + std::string(hex_buf));
        return true;
    }

    add_log(logs, "Tentando bypass: busca em heap...");
    auto regions = get_memory_maps(pid);
    for (const auto& r : regions) {
        if (r.readable && (r.end - r.start) > 0x400000 && (r.end - r.start) < 0xA000000) {
            auto heap_hits = scan_pattern(pid, magic, logs, r.start, r.end);
            if (!heap_hits.empty()) {
                info.metadata_addr = heap_hits[0].address;
                info.metadata_size = 0x2000000;
                info.is_protected = true;
                info.status = "Encontrado via Bypass (heap)";
                snprintf(hex_buf, sizeof(hex_buf), "%lx", info.metadata_addr);
                add_log(logs, "[BYPASS SUCESSO] Metadata descriptografado em 0x" + std::string(hex_buf));
                return true;
            }
        }
    }
    info.status = "Não encontrado";
    add_log(logs, "Metadata não encontrado. Proteção forte.");
    return false;
}

static bool dump_to_file(int pid, uintptr_t addr, size_t size, const std::string& path, std::vector<LogLine>& logs) {
    std::vector<uint8_t> data(size);
    if (!read_process_memory(pid, addr, data.data(), size)) {
        add_log(logs, "Falha na leitura do dump");
        return false;
    }
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        add_log(logs, "Falha ao criar arquivo em: " + path);
        return false;
    }
    f.write(reinterpret_cast<const char*>(data.data()), size);
    add_log(logs, "Dump salvo: " + path + " (" + std::to_string(size/1024/1024) + " MB)");
    return true;
}

// ========== BYPASS MELHORADO PARA LIBIL2CPP.SO ==========
static void dump_unpacked_libil2cpp(int pid, std::vector<LogLine>& logs) {
    uintptr_t base = find_module_base(pid, "libil2cpp.so");
    if (base == 0) {
        add_log(logs, "libil2cpp.so não encontrada no maps");
        return;
    }

    add_log(logs, "Iniciando busca refinada por libil2cpp desprotegida...");
    auto regions = get_memory_maps(pid);
    uintptr_t best_start = 0;
    size_t best_size = 0;
    int best_score = 0;

    std::vector<std::vector<uint8_t>> strong_signatures = {
        {'U','n','i','t','y','.','I','L','2','C','P','P'},
        {'i','l','2','c','p','p','_','r','u','n','t','i','m','e'},
        {0x48, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x8D},
        {'R','e','f','l','e','c','t','i','o','n'},
        {0x4C, 0x8B, 0x05}
    };

    for (const auto& reg : regions) {
        if (!reg.readable) continue;
        if ((reg.end - reg.start) < 0x400000) continue;
        if (reg.start < base || reg.start > base + 0x10000000) continue;

        int score = 0;
        for (const auto& sig : strong_signatures) {
            auto hits = scan_pattern(pid, sig, logs, reg.start, reg.end);
            if (!hits.empty()) {
                score += (int)hits.size() * 2;
            }
        }

        if (score > best_score) {
            best_score = score;
            best_start = reg.start;
            best_size = reg.end - reg.start;
        }
    }

    if (best_start && best_size > 0x800000 && best_score >= 6) {
        std::string dump_dir = "/home/gullin/cops/manual";
        fs::create_directories(dump_dir);
        std::string path = dump_dir + "/libil2cpp_dump.so";

        size_t dump_size = std::min(best_size, size_t(0x6400000));
        if (dump_to_file(pid, best_start, dump_size, path, logs)) {
            add_log(logs, "[BYPASS LIBIL2CPP] Sucesso! Dump salvo.");
            add_log(logs, "Arquivo: " + path);
            add_log(logs, "Tamanho: " + std::to_string(dump_size / (1024*1024)) + " MB");
        }
    } else {
        add_log(logs, "Não encontrou região com alto score de IL2CPP.");
        add_log(logs, "Dicas: Espere o jogo carregar 100%, tente novamente ou use Range Scan manual.");
    }
}

// ---------- Estilo ----------
static void style_overlay() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 14.0f; s.ChildRounding = 12.0f; s.FrameRounding = 9.0f;
    s.PopupRounding = 12.0f; s.ScrollbarRounding = 10.0f; s.GrabRounding = 10.0f;
    s.WindowBorderSize = 1.0f; s.FrameBorderSize = 0.0f;
    s.WindowPadding = ImVec2(14, 14); s.ItemSpacing = ImVec2(10, 8);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.07f, 0.09f, 0.88f);
    c[ImGuiCol_ChildBg] = ImVec4(0.08f, 0.09f, 0.12f, 0.70f);
    c[ImGuiCol_Border] = ImVec4(0.25f, 0.80f, 1.00f, 0.34f);
    c[ImGuiCol_Text] = ImVec4(0.92f, 0.96f, 1.00f, 1.00f);
    c[ImGuiCol_Button] = ImVec4(0.13f, 0.38f, 0.56f, 0.88f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.10f, 0.56f, 0.82f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.05f, 0.74f, 0.94f, 1.00f);
    c[ImGuiCol_Header] = ImVec4(0.10f, 0.40f, 0.62f, 0.70f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.12f, 0.56f, 0.82f, 0.85f);
    c[ImGuiCol_FrameBg] = ImVec4(0.11f, 0.13f, 0.17f, 0.92f);
    c[ImGuiCol_Tab] = ImVec4(0.10f, 0.18f, 0.25f, 0.85f);
    c[ImGuiCol_TabHovered] = ImVec4(0.10f, 0.48f, 0.70f, 0.95f);
    c[ImGuiCol_TabSelected] = ImVec4(0.08f, 0.38f, 0.56f, 0.95f);
    c[ImGuiCol_TitleBg] = ImVec4(0.06f, 0.07f, 0.09f, 0.70f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.06f, 0.12f, 0.16f, 0.90f);
}

#if defined(__linux__)
static bool x11_global_key_down(KeySym sym) {
    Display* dpy = glfwGetX11Display();
    if (!dpy) return false;
    const KeyCode code = XKeysymToKeycode(dpy, sym);
    if (!code) return false;
    char keys[32]{};
    XQueryKeymap(dpy, keys);
    return (keys[code >> 3] & (1 << (code & 7))) != 0;
}
#endif

struct WindowPlacement {
    int x = 80;
    int y = 80;
    int w = 980;
    int h = 760;
};

static void enter_overlay_mode(GLFWwindow* window, WindowPlacement& normal) {
    glfwGetWindowPos(window, &normal.x, &normal.y);
    glfwGetWindowSize(window, &normal.w, &normal.h);
    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = mon ? glfwGetVideoMode(mon) : nullptr;
    const int screen_w = mode ? mode->width : 1920;
    const int screen_h = mode ? mode->height : 1080;
#ifdef GLFW_MOUSE_PASSTHROUGH
    glfwSetWindowAttrib(window, GLFW_MOUSE_PASSTHROUGH, GLFW_TRUE);
#endif
    glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_FALSE);
    glfwSetWindowAttrib(window, GLFW_RESIZABLE, GLFW_FALSE);
    glfwSetWindowAttrib(window, GLFW_FLOATING, GLFW_TRUE);
    glfwSetWindowPos(window, 0, 0);
    glfwSetWindowSize(window, screen_w, screen_h);
}

static void enter_menu_mode(GLFWwindow* window, const WindowPlacement& normal) {
#ifdef GLFW_MOUSE_PASSTHROUGH
    glfwSetWindowAttrib(window, GLFW_MOUSE_PASSTHROUGH, GLFW_FALSE);
#endif
    glfwSetWindowAttrib(window, GLFW_FLOATING, GLFW_FALSE);
    glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_TRUE);
    glfwSetWindowAttrib(window, GLFW_RESIZABLE, GLFW_TRUE);
    glfwSetWindowSize(window, std::max(normal.w, 760), std::max(normal.h, 560));
    glfwSetWindowPos(window, normal.x, normal.y);
    glfwShowWindow(window);
    glfwFocusWindow(window);
}

// ---------- UI principal ----------
static void render_main_panel(
    std::vector<LogLine>& logs, std::vector<Hit>& hits, int32_t& scan_value, int32_t& write_value,
    int& selected_hit, int& target_pid, char* package_buf, size_t package_buf_size,
    std::vector<uintptr_t>& string_results, int& scan_mode, char* pattern_input_buf, size_t pattern_input_size,
    char* string_input_buf, size_t string_input_buf_size, std::vector<PatternHit>& pattern_hits, int& selected_pattern,
    char* disasm_addr_buf, size_t disasm_addr_size, std::vector<PointerHit>& pointer_hits, int& selected_pointer,
    bool& show_hex_dump, std::string& hex_dump_text,
    char* range_start_buf, size_t range_start_size, char* range_end_buf, size_t range_end_size,
    int& range_scan_mode, std::vector<Hit>& range_hits_int, std::vector<PatternHit>& range_hits_hex,
    std::vector<uintptr_t>& range_hits_str, std::vector<XrefHit>& xref_hits, int& selected_xref,
    Il2CppDumpInfo& il2cpp_info, GLFWwindow* window, bool& menu_visible
) {
    ImGuiIO& io = ImGui::GetIO();
    const float panel_w = std::max(1.0f, io.DisplaySize.x);
    const float panel_h = std::max(1.0f, io.DisplaySize.y);
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(panel_w, panel_h), ImGuiCond_Always);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("Waydroid IL2CPP Overlay", nullptr, flags);

    ImGui::Text("UID: %d | Root: %s | Waydroid: %s", (int)geteuid(), geteuid()==0?"SIM":"não", waydroid_running()?"SIM":"não");
    ImGui::SameLine(ImGui::GetWindowWidth() - 310);
    if (ImGui::Button("Ocultar")) menu_visible = false;
    ImGui::SameLine();
    if (ImGui::Button("Minimizar")) glfwIconifyWindow(window);
    ImGui::SameLine();
    if (ImGui::Button("Fechar")) glfwSetWindowShouldClose(window, GLFW_TRUE);
    ImGui::TextDisabled("Menu visivel: janela normal movivel/redimensionavel. F10/Insert oculta e ativa overlay click-through.");
    ImGui::Separator();

    if (ImGui::BeginTabBar("tabs")) {
        // Aba Alvo
        if (ImGui::BeginTabItem("Alvo")) {
            ImGui::InputText("Package Name", package_buf, package_buf_size);
            if (ImGui::Button("Anexar PID")) {
                const int pid = best_host_pid_by_package(package_buf);
                if (pid > 0) {
                    target_pid = pid;
                    add_log(logs, "Anexado PID host: " + std::to_string(target_pid) +
                                  (host_pid_maps_contains(target_pid, "libwaydroid_v25_runtime.so") ? " (runtime mapeado)" : ""));
                } else add_log(logs, "App não encontrado.");
            }
            ImGui::SameLine(); ImGui::Text("PID: %d", target_pid);
            if (ImGui::Button("Buscar OA612B62A8")) {
                if (target_pid > 0) {
                    string_results = find_string_in_memory(target_pid, "OA612B62A8");
                    add_log(logs, "Strings: " + std::to_string(string_results.size()));
                } else add_log(logs, "Anexe um PID primeiro!");
            }
            if (!string_results.empty()) {
                ImGui::BeginChild("strings", ImVec2(0, 180), true);
                for (auto addr : string_results) ImGui::Text("0x%lx", addr);
                ImGui::EndChild();
            }
            ImGui::EndTabItem();
        }

        // Aba Scanner
        if (ImGui::BeginTabItem("Scanner")) {
            ImGui::RadioButton("Valor int32", &scan_mode, 0); ImGui::SameLine();
            ImGui::RadioButton("Padrão Hex", &scan_mode, 1); ImGui::SameLine();
            ImGui::RadioButton("String", &scan_mode, 2);

            if (scan_mode == 0) {
                ImGui::InputInt("Valor int32", &scan_value);
                if (ImGui::Button("Scan Int")) {
                    if (target_pid > 0) hits = scan_memory(target_pid, scan_value, logs);
                    else add_log(logs, "Nenhum PID");
                }
                ImGui::SameLine(); if (ImGui::Button("Limpar")) hits.clear();
                ImGui::BeginChild("hits", ImVec2(0, -1), true);
                for (size_t i = 0; i < hits.size(); ++i) {
                    char label[64]; snprintf(label, sizeof(label), "0x%lx = %d", hits[i].address, hits[i].value);
                    if (ImGui::Selectable(label, selected_hit == (int)i)) selected_hit = i;
                    if (ImGui::BeginPopupContextItem(("hit_ctx" + std::to_string(i)).c_str())) {
                        char addr_hex[32]; snprintf(addr_hex, sizeof(addr_hex), "%lx", hits[i].address);
                        if (ImGui::MenuItem("Copiar Endereço (Hex)")) ImGui::SetClipboardText(addr_hex);
                        if (ImGui::MenuItem("Remover")) { hits.erase(hits.begin() + i); ImGui::EndPopup(); break; }
                        ImGui::EndPopup();
                    }
                }
                ImGui::EndChild();
            } else if (scan_mode == 1) {
                ImGui::InputText("Padrão Hex", pattern_input_buf, pattern_input_size, ImGuiInputTextFlags_CharsHexadecimal);
                if (ImGui::Button("Scan Hex")) {
                    if (target_pid > 0) {
                        auto bytes = parse_hex_pattern(pattern_input_buf);
                        if (!bytes.empty()) { pattern_hits = scan_pattern(target_pid, bytes, logs); selected_pattern = -1; }
                        else add_log(logs, "Padrão hex inválido");
                    } else add_log(logs, "Sem PID");
                }
                ImGui::SameLine(); if (ImGui::Button("Limpar")) pattern_hits.clear();
                ImGui::BeginChild("pattern_hits", ImVec2(0, -1), true);
                for (size_t i = 0; i < pattern_hits.size(); ++i) {
                    char label[64]; snprintf(label, sizeof(label), "0x%lx", pattern_hits[i].address);
                    if (ImGui::Selectable(label, selected_pattern == (int)i)) selected_pattern = i;
                    if (ImGui::BeginPopupContextItem(("patt_ctx" + std::to_string(i)).c_str())) {
                        char addr_hex[32]; snprintf(addr_hex, sizeof(addr_hex), "%lx", pattern_hits[i].address);
                        if (ImGui::MenuItem("Copiar Endereço (Hex)")) ImGui::SetClipboardText(addr_hex);
                        if (ImGui::MenuItem("Copiar Hex do Pattern")) ImGui::SetClipboardText(pattern_hits[i].hex.c_str());
                        if (ImGui::MenuItem("Remover")) { pattern_hits.erase(pattern_hits.begin() + i); ImGui::EndPopup(); break; }
                        ImGui::EndPopup();
                    }
                }
                ImGui::EndChild();
            } else if (scan_mode == 2) {
                ImGui::InputText("String para buscar", string_input_buf, string_input_buf_size);
                if (ImGui::Button("Buscar")) {
                    if (target_pid > 0) {
                        string_results = find_string_in_memory(target_pid, string_input_buf);
                        add_log(logs, "Strings: " + std::to_string(string_results.size()));
                    } else add_log(logs, "Nenhum PID");
                }
                ImGui::SameLine(); if (ImGui::Button("Limpar")) string_results.clear();
                if (!string_results.empty()) {
                    ImGui::BeginChild("string_hits", ImVec2(0, -1), true);
                    for (size_t i = 0; i < string_results.size(); ++i) {
                        char label[64]; snprintf(label, sizeof(label), "0x%lx", string_results[i]);
                        if (ImGui::Selectable(label)) {}
                        if (ImGui::BeginPopupContextItem(("str_ctx" + std::to_string(i)).c_str())) {
                            char addr_hex[32]; snprintf(addr_hex, sizeof(addr_hex), "%lx", string_results[i]);
                            if (ImGui::MenuItem("Copiar Endereço (Hex)")) ImGui::SetClipboardText(addr_hex);
                            if (ImGui::MenuItem("Remover")) { string_results.erase(string_results.begin() + i); ImGui::EndPopup(); break; }
                            ImGui::EndPopup();
                        }
                    }
                    ImGui::EndChild();
                }
            }
            ImGui::EndTabItem();
        }

        // Aba Editor
        if (ImGui::BeginTabItem("Editor")) {
            ImGui::InputInt("Novo valor", &write_value);
            if (selected_hit >= 0 && selected_hit < (int)hits.size() && target_pid > 0) {
                if (ImGui::Button("Escrever")) {
                    if (write_process_memory(target_pid, hits[selected_hit].address, &write_value, 4)) {
                        hits[selected_hit].value = write_value; add_log(logs, "Escrita OK");
                    } else add_log(logs, "Falha na escrita");
                }
            } else ImGui::TextDisabled("Selecione um hit do Scanner int.");
            ImGui::EndTabItem();
        }

        // Aba Disassembler & Advanced
        if (ImGui::BeginTabItem("Disassembler & Advanced")) {
            if (ImGui::BeginTabBar("adv_tabs")) {
                if (ImGui::BeginTabItem("Pointer Scan")) {
                    ImGui::TextWrapped("Encontre ponteiros absolutos para um endereço alvo.");
                    ImGui::InputText("Endereço alvo (hex)", disasm_addr_buf, disasm_addr_size, ImGuiInputTextFlags_CharsHexadecimal);
                    if (ImGui::Button("Find Pointers")) {
                        if (target_pid > 0) {
                            uintptr_t addr = 0;
                            if (sscanf(disasm_addr_buf, "%lx", &addr) == 1) {
                                size_t ptr_size = get_pointer_size(target_pid);
                                pointer_hits = find_pointers(target_pid, addr, ptr_size, logs);
                                selected_pointer = -1;
                            } else add_log(logs, "Endereço inválido");
                        } else add_log(logs, "Sem PID");
                    }
                    ImGui::SameLine(); if (ImGui::Button("Limpar")) pointer_hits.clear();
                    ImGui::BeginChild("pointers", ImVec2(0, -1), true);
                    for (size_t i = 0; i < pointer_hits.size(); ++i) {
                        char label[64]; snprintf(label, sizeof(label), "0x%lx -> 0x%lx", pointer_hits[i].address, pointer_hits[i].target);
                        if (ImGui::Selectable(label, selected_pointer == (int)i)) selected_pointer = i;
                        if (ImGui::BeginPopupContextItem(("ptr_ctx" + std::to_string(i)).c_str())) {
                            char addr_hex[32]; snprintf(addr_hex, sizeof(addr_hex), "%lx", pointer_hits[i].address);
                            if (ImGui::MenuItem("Copiar Endereço (Hex)")) ImGui::SetClipboardText(addr_hex);
                            if (ImGui::MenuItem("Remover")) { pointer_hits.erase(pointer_hits.begin() + i); ImGui::EndPopup(); break; }
                            ImGui::EndPopup();
                        }
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Xref / Calls")) {
                    ImGui::TextWrapped("Encontra onde o endereço é chamado/usado (Referências Absolutas) e exibe o Hex de contexto.");
                    ImGui::InputText("Endereço alvo (hex)", disasm_addr_buf, disasm_addr_size, ImGuiInputTextFlags_CharsHexadecimal);
                    if (ImGui::Button("Find Xrefs")) {
                        if (target_pid > 0) {
                            uintptr_t addr = 0;
                            if (sscanf(disasm_addr_buf, "%lx", &addr) == 1) {
                                size_t ptr_size = get_pointer_size(target_pid);
                                xref_hits = find_xrefs(target_pid, addr, ptr_size, logs);
                                selected_xref = -1;
                            } else add_log(logs, "Endereço inválido");
                        } else add_log(logs, "Sem PID");
                    }
                    ImGui::SameLine(); if (ImGui::Button("Limpar")) xref_hits.clear();
                    ImGui::BeginChild("xrefs", ImVec2(0, -1), true);
                    for (size_t i = 0; i < xref_hits.size(); ++i) {
                        char label[128]; snprintf(label, sizeof(label), "0x%lx", xref_hits[i].address);
                        if (ImGui::Selectable(label, selected_xref == (int)i)) selected_xref = i;
                        if (selected_xref == (int)i) {
                            ImGui::Indent();
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.9f, 0.6f, 1.0f));
                            ImGui::TextUnformatted(xref_hits[i].context_hex.c_str());
                            ImGui::PopStyleColor();
                            ImGui::Unindent();
                        }
                        if (ImGui::BeginPopupContextItem(("xref_ctx" + std::to_string(i)).c_str())) {
                            char addr_hex[32]; snprintf(addr_hex, sizeof(addr_hex), "%lx", xref_hits[i].address);
                            if (ImGui::MenuItem("Copiar Endereço (Hex)")) ImGui::SetClipboardText(addr_hex);
                            if (ImGui::MenuItem("Copiar Contexto Hex")) ImGui::SetClipboardText(xref_hits[i].context_hex.c_str());
                            if (ImGui::MenuItem("Remover")) { xref_hits.erase(xref_hits.begin() + i); ImGui::EndPopup(); break; }
                            ImGui::EndPopup();
                        }
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Range Scan")) {
                    ImGui::TextWrapped("Escanear apenas uma região específica da memória.");
                    ImGui::InputText("Start Addr (Hex)", range_start_buf, range_start_size, ImGuiInputTextFlags_CharsHexadecimal);
                    ImGui::InputText("End Addr (Hex)", range_end_buf, range_end_size, ImGuiInputTextFlags_CharsHexadecimal);
                    ImGui::RadioButton("Int32", &range_scan_mode, 0); ImGui::SameLine();
                    ImGui::RadioButton("Hex Pattern", &range_scan_mode, 1); ImGui::SameLine();
                    ImGui::RadioButton("String", &range_scan_mode, 2);

                    if (range_scan_mode == 0) {
                        ImGui::InputInt("Valor int32", &scan_value);
                        if (ImGui::Button("Scan Range Int")) {
                            if (target_pid > 0) {
                                uintptr_t s = 0, e = 0;
                                sscanf(range_start_buf, "%lx", &s); sscanf(range_end_buf, "%lx", &e);
                                if (s < e) range_hits_int = scan_memory(target_pid, scan_value, logs, s, e);
                                else add_log(logs, "Range inválido");
                            }
                        }
                        ImGui::SameLine(); if (ImGui::Button("Limpar")) range_hits_int.clear();
                        ImGui::BeginChild("range_int", ImVec2(0, -1), true);
                        for (size_t i = 0; i < range_hits_int.size(); ++i) {
                            char label[64]; snprintf(label, sizeof(label), "0x%lx = %d", range_hits_int[i].address, range_hits_int[i].value);
                            ImGui::Selectable(label);
                        }
                        ImGui::EndChild();
                    } else if (range_scan_mode == 1) {
                        ImGui::InputText("Padrão Hex", pattern_input_buf, pattern_input_size, ImGuiInputTextFlags_CharsHexadecimal);
                        if (ImGui::Button("Scan Range Hex")) {
                            if (target_pid > 0) {
                                uintptr_t s = 0, e = 0;
                                sscanf(range_start_buf, "%lx", &s); sscanf(range_end_buf, "%lx", &e);
                                if (s < e) {
                                    auto bytes = parse_hex_pattern(pattern_input_buf);
                                    if (!bytes.empty()) range_hits_hex = scan_pattern(target_pid, bytes, logs, s, e);
                                } else add_log(logs, "Range inválido");
                            }
                        }
                        ImGui::SameLine(); if (ImGui::Button("Limpar")) range_hits_hex.clear();
                        ImGui::BeginChild("range_hex", ImVec2(0, -1), true);
                        for (size_t i = 0; i < range_hits_hex.size(); ++i) {
                            char label[64]; snprintf(label, sizeof(label), "0x%lx", range_hits_hex[i].address);
                            ImGui::Selectable(label);
                        }
                        ImGui::EndChild();
                    } else if (range_scan_mode == 2) {
                        ImGui::InputText("String", string_input_buf, string_input_buf_size);
                        if (ImGui::Button("Scan Range String")) {
                            if (target_pid > 0) {
                                uintptr_t s = 0, e = 0;
                                sscanf(range_start_buf, "%lx", &s); sscanf(range_end_buf, "%lx", &e);
                                if (s < e) range_hits_str = find_string_in_memory(target_pid, string_input_buf, s, e);
                                else add_log(logs, "Range inválido");
                            }
                        }
                        ImGui::SameLine(); if (ImGui::Button("Limpar")) range_hits_str.clear();
                        ImGui::BeginChild("range_str", ImVec2(0, -1), true);
                        for (size_t i = 0; i < range_hits_str.size(); ++i) {
                            char label[64]; snprintf(label, sizeof(label), "0x%lx", range_hits_str[i]);
                            ImGui::Selectable(label);
                        }
                        ImGui::EndChild();
                    }
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::EndTabItem();
        }

        // Aba IL2CPP Dumper (NOVO CAMINHO)
        if (ImGui::BeginTabItem("Modding")) {
            static std::future<CommandResult> v25_injection_future;
            static bool v25_injection_running = false;
            if (v25_injection_running &&
                v25_injection_future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                CommandResult result = v25_injection_future.get();
                v25_injection_running = false;
                add_command_output(logs, result.output);
                if (!result.output.empty()) {
                    std::cerr << "[V26-INJECT]\n" << result.output;
                    if (result.output.back() != '\n') std::cerr << '\n';
                }
                if (result.exit_code == 0) {
                    add_log(logs, "Runtime ESP/hitbox x86_64 injetado; atualizando PID host...");
                    const int injected_pid = find_injected_host_pid_by_package(package_buf);
                    if (injected_pid > 0) {
                        target_pid = injected_pid;
                        add_log(logs, "PID host do runtime confirmado por /proc/maps: " + std::to_string(target_pid));
                    } else {
                        const int fallback_pid = best_host_pid_by_package(package_buf);
                        if (fallback_pid > 0) {
                            target_pid = fallback_pid;
                            add_log(logs, "AVISO: runtime nao localizado no maps host; usando PID candidato " + std::to_string(target_pid));
                        }
                    }
                } else {
                    add_log(logs, "Falha ao injetar runtime ESP/hitbox; codigo " + std::to_string(result.exit_code) + ".");
                }
            }
            ImGui::BeginDisabled(v25_injection_running || package_buf[0] == '\0');
            if (ImGui::Button("Injetar Runtime V26 / Match Hub")) {
                const std::string package(package_buf);
                v25_injection_running = true;
                add_log(logs, "Iniciando injecao do runtime ESP/hitbox x86_64 em " + package + "...");
                v25_injection_future = std::async(std::launch::async, [package] {
                    return run_v25_injection(package);
                });
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Reanexar PID")) {
                const int pid = best_host_pid_by_package(package_buf);
                if (pid > 0) {
                    target_pid = pid;
                    add_log(logs, "PID host atualizado: " + std::to_string(target_pid) +
                                  (host_pid_maps_contains(target_pid, "libwaydroid_v25_runtime.so") ? " (runtime mapeado)" : " (sem runtime no maps)"));
                } else add_log(logs, "Package nao localizado no host.");
            }
            if (v25_injection_running)
                ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.2f, 1.0f), "Injetando runtime ESP/hitbox...");
            ImGui::Separator();
            Modding::set_attach_callbacks(
                [&](const std::string& pkg) -> int {
                    const int pid = best_host_pid_by_package(pkg);
                    if (pid > 0) {
                        target_pid = pid;
                        // Sincroniza o package da aba Alvo para o resto do overlay (maps, modules,
                        // comparison state.package == eb_package) funcionar com o Estilo BR.
                        std::snprintf(package_buf, package_buf_size, "%s", pkg.c_str());
                        add_log(logs, "Estilo BR: PID host reanexado " + std::to_string(pid));
                    } else {
                        add_log(logs, "Estilo BR: package '" + pkg + "' nao localizado no host.");
                    }
                    return pid;
                },
                [&](const std::string& pkg) -> int {
                    add_log(logs, "Estilo BR: iniciando injecao em " + pkg + "...");
                    CommandResult result = run_v25_injection(pkg);
                    add_command_output(logs, result.output);
                    if (result.exit_code == 0) {
                        const int injected = find_injected_host_pid_by_package(pkg);
                        if (injected > 0) {
                            target_pid = injected;
                            add_log(logs, "Estilo BR: PID pos-injecao " + std::to_string(injected));
                        } else {
                            const int fallback = best_host_pid_by_package(pkg);
                            if (fallback > 0) target_pid = fallback;
                        }
                        std::snprintf(package_buf, package_buf_size, "%s", pkg.c_str());
                    } else {
                        add_log(logs, "Estilo BR: injecao falhou (codigo " + std::to_string(result.exit_code) + ")");
                    }
                    return best_host_pid_by_package(pkg);
                });
            Modding::draw(target_pid, package_buf, [&](const std::string& message) {
                add_log(logs, message);
            });
            ImGui::EndTabItem();
        }

        // Aba IL2CPP Dumper (NOVO CAMINHO)
        if (ImGui::BeginTabItem("IL2CPP Dumper")) {
            ImGui::Text("IL2CPP Dumper com Bypass");
            ImGui::Separator();

            static std::future<CommandResult> injection_future;
            static bool injection_running = false;
            if (injection_running &&
                injection_future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                CommandResult result = injection_future.get();
                injection_running = false;
                add_command_output(logs, result.output);
                if (result.exit_code == 0) add_log(logs, "Injecao e coleta concluidas com sucesso.");
                else add_log(logs, "Processo de injecao terminou com codigo " + std::to_string(result.exit_code) + ".");
            }

            ImGui::TextWrapped("Dumper in-process (feng-xingzhe-cn/IL2CPP-Dumper)");
            ImGui::TextWrapped("O app alvo sera iniciado se necessario. Resultados: /home/gullin/cops/");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputText("Target / Package", package_buf, package_buf_size);
            auto start_injection = [&](const char* abi) {
                if (package_buf[0] == '\0') {
                    add_log(logs, "Informe o Target / Package para injetar.");
                    return;
                }
                std::string package(package_buf);
                injection_running = true;
                add_log(logs, "Iniciando injecao " + std::string(abi) + " em " + package + "...");
                injection_future = std::async(std::launch::async, [package, abi_name = std::string(abi)] {
                    return run_injection(package, abi_name);
                });
            };

            ImGui::BeginDisabled(injection_running);
            if (ImGui::Button("Injetar Dumper x86_64")) start_injection("x86_64");
            ImGui::SameLine();
            if (ImGui::Button("Injetar Dumper armv8a")) start_injection("arm64-v8a");
            ImGui::EndDisabled();
            if (injection_running) ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.2f, 1.0f), "Compilando/injetando/coletando...");
            ImGui::Separator();

            if (ImGui::Button("1. Detectar Metadata")) {
                if (target_pid > 0) find_il2cpp_metadata(target_pid, il2cpp_info, logs);
                else add_log(logs, "Anexe um PID primeiro!");
            }

            if (ImGui::Button("2. Dump libil2cpp.so DESPROTEGIDA")) {
                if (target_pid > 0) dump_unpacked_libil2cpp(target_pid, logs);
                else add_log(logs, "Anexe um PID primeiro!");
            }

            ImGui::Text("Status Metadata: %s", il2cpp_info.status.c_str());
            if (il2cpp_info.il2cpp_base) ImGui::Text("Base: 0x%lx", il2cpp_info.il2cpp_base);
            if (il2cpp_info.metadata_addr) {
                ImGui::Text("Metadata: 0x%lx (Protegido: %s)", il2cpp_info.metadata_addr,
                            il2cpp_info.is_protected ? "SIM" : "NÃO");
            }

            static std::string dump_dir_ui = "/home/gullin/cops/manual";
            static char dump_path[512];
            static bool init_path = false;
            if (!init_path) {
                std::string p = dump_dir_ui + "/global-metadata.dat";
                strncpy(dump_path, p.c_str(), sizeof(dump_path) - 1);
                dump_path[sizeof(dump_path) - 1] = '\0';
                init_path = true;
            }

            ImGui::TextWrapped("Diretório de salvamento (Host):");
            ImGui::TextColored(ImVec4(0.6f, 0.9f, 0.6f, 1.0f), "%s", dump_dir_ui.c_str());

            ImGui::InputText("Caminho Metadata", dump_path, sizeof(dump_path));

            if (il2cpp_info.metadata_addr && ImGui::Button("Dump Metadata (32MB)")) {
                fs::create_directories(dump_dir_ui);
                dump_to_file(target_pid, il2cpp_info.metadata_addr, 0x2000000, dump_path, logs);
            }

            ImGui::Separator();
            ImGui::TextWrapped("Todos os dumps e logs sao salvos em /home/gullin/cops/");
            ImGui::EndTabItem();
        }

        // Aba Logs
        if (ImGui::BeginTabItem("Logs")) {
            if (ImGui::Button("Limpar Logs")) logs.clear();
            ImGui::BeginChild("log", ImVec2(0, -1), true);
            for (const auto& l : logs) ImGui::Text("[%s] %s", l.time.c_str(), l.text.c_str());
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

// ---------- Main ----------
int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--find-pid") {
        // Testa o mesmo caminho do callback "Reanexar PID" da aba Estilo BR.
        const std::string package = argv[2];
        const int pid = best_host_pid_by_package(package);
        std::cout << "package=" << package << " pid=" << pid << "\n";
        return pid > 0 ? 0 : 1;
    }
    if (argc == 3 && std::string(argv[1]) == "--inject-runtime") {
        // Testa o mesmo caminho do callback "Injetar Runtime" da aba Estilo BR.
        const std::string package = argv[2];
        std::cout << "[--inject-runtime] injetando em " << package << "...\n";
        CommandResult result = run_v25_injection(package);
        std::cout << result.output;
        if (!result.output.empty() && result.output.back() != '\n') std::cout << "\n";
        std::cout << "exit_code=" << result.exit_code << "\n";
        const int injected = find_injected_host_pid_by_package(package);
        std::cout << "injected_pid=" << injected << "\n";
        return result.exit_code;
    }
    if (argc == 2 && std::string(argv[1]) == "--modding-self-test") {
        std::string report;
        const bool ok = Modding::self_test(report);
        std::cout << report;
        return ok ? 0 : 1;
    }
    if (argc == 3 && std::string(argv[1]) == "--unity-runtime") {
        std::string report;
        bool ok = false;
        try {
            ok = Modding::unity_runtime_report(std::stoi(argv[2]), report);
        } catch (...) {
            report = "PID invalido.\n";
        }
        std::cout << report;
        return ok ? 0 : 1;
    }
#ifdef GLFW_PLATFORM_X11
    // Este projeto depende de X11/XWayland para hotkey global, posicionamento
    // do overlay e mouse passthrough previsivel no KDE/Wayland.
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#endif
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_DECORATED, GLFW_TRUE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    glfwWindowHint(GLFW_FLOATING, GLFW_FALSE);
    glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_TRUE);

    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = mon ? glfwGetVideoMode(mon) : nullptr;
    int screen_w = mode ? mode->width : 1920;
    int screen_h = mode ? mode->height : 1080;

    const int win_w = std::min(980, std::max(760, screen_w - 120));
    const int win_h = std::min(800, std::max(560, screen_h - 140));
    GLFWwindow* window = glfwCreateWindow(win_w, win_h, "Waydroid IL2CPP Overlay", nullptr, nullptr);
    if (!window) { glfwTerminate(); return 1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    glfwSetWindowSizeLimits(window, 760, 560, GLFW_DONT_CARE, GLFW_DONT_CARE);
    WindowPlacement normal_window{};
    normal_window.w = win_w;
    normal_window.h = win_h;
    normal_window.x = std::max(20, (screen_w - win_w) / 2);
    normal_window.y = std::max(20, (screen_h - win_h) / 2);
    glfwSetWindowPos(window, normal_window.x, normal_window.y);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    style_overlay();

    const char* glsl_version = "#version 150";
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);

    std::vector<LogLine> logs;
    const fs::path error_log_file=executable_directory()/"error.log";
    Modding::configure_error_log(error_log_file.string());
    add_log(logs, "Overlay + IL2CPP Dumper iniciado. Use sudo.");
    add_log(logs, "Logger Error 8720: " + error_log_file.string());
    if (geteuid() != 0) add_log(logs, "AVISO: Sem root - acesso à memória falhará!");

    char package_buf[128] = "com.criticalforceentertainment.criticalops";
    int target_pid = -1;
    std::vector<Hit> hits;
    std::vector<uintptr_t> string_results;
    int32_t scan_value = 1337;
    int32_t write_value = 9999;
    int selected_hit = -1;
    int scan_mode = 0;
    char pattern_input_buf[256] = "0A612B61A8";
    char string_input_buf[128] = "";
    std::vector<PatternHit> pattern_hits;
    int selected_pattern = -1;
    char disasm_addr_buf[32] = "0";
    std::vector<PointerHit> pointer_hits;
    int selected_pointer = -1;
    bool show_hex_dump = false;
    std::string hex_dump_text;

    char range_start_buf[32] = "0";
    char range_end_buf[32] = "FFFFFFFFFFFFFFFF";
    int range_scan_mode = 0;
    std::vector<Hit> range_hits_int;
    std::vector<PatternHit> range_hits_hex;
    std::vector<uintptr_t> range_hits_str;
    std::vector<XrefHit> xref_hits;
    int selected_xref = -1;

    Il2CppDumpInfo il2cpp_info;

    bool menu_visible = true;
    bool applied_menu_visible = true;
    bool toggle_prev = false;
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        Modding::poll_error_log();
        bool toggle_now = glfwGetKey(window, GLFW_KEY_F10) == GLFW_PRESS ||
                          glfwGetKey(window, GLFW_KEY_INSERT) == GLFW_PRESS;
#if defined(__linux__)
        toggle_now = toggle_now || x11_global_key_down(XK_F10) || x11_global_key_down(XK_Insert);
#endif
        if (toggle_now && !toggle_prev) menu_visible = !menu_visible;
        toggle_prev = toggle_now;
        if (menu_visible != applied_menu_visible) {
            if (menu_visible) enter_menu_mode(window, normal_window);
            else enter_overlay_mode(window, normal_window);
            applied_menu_visible = menu_visible;
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        if (menu_visible) render_main_panel(logs, hits, scan_value, write_value, selected_hit,
                          target_pid, package_buf, sizeof(package_buf),
                          string_results, scan_mode, pattern_input_buf, sizeof(pattern_input_buf),
                          string_input_buf, sizeof(string_input_buf),
                          pattern_hits, selected_pattern,
                          disasm_addr_buf, sizeof(disasm_addr_buf),
                          pointer_hits, selected_pointer,
                          show_hex_dump, hex_dump_text,
                          range_start_buf, sizeof(range_start_buf),
                          range_end_buf, sizeof(range_end_buf),
                          range_scan_mode, range_hits_int, range_hits_hex, range_hits_str,
                          xref_hits, selected_xref,
                          il2cpp_info, window, menu_visible);

        if (!menu_visible) {
            Modding::draw_v25_overlay(ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y);
            ImDrawList* dl = ImGui::GetForegroundDrawList();
            dl->AddText(ImVec2(12.0f, 10.0f), IM_COL32(200,200,200,180), "F10 / Insert: abrir menu");
        }
        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    Modding::shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
