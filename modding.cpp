#include "modding.hpp"

#include "imgui.h"

#include <capstone/capstone.h>
#include <lua.hpp>
#include <openssl/evp.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <elf.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Modding {
namespace {

namespace fs = std::filesystem;

constexpr size_t kChunkSize = 1024 * 1024;
constexpr size_t kDefaultMaxResults = 100000;

enum class ValueType {
    Bool,
    I8,
    U8,
    I16,
    U16,
    I32,
    U32,
    I64,
    U64,
    F32,
    F64,
    Pointer,
};

enum class CompareMode {
    Equal,
    NotEqual,
    Changed,
    Unchanged,
    Increased,
    Decreased,
};

struct Region {
    uintptr_t start = 0;
    uintptr_t end = 0;
    uintptr_t file_offset = 0;
    std::string perms;
    std::string path;

    bool readable() const { return perms.size() > 0 && perms[0] == 'r'; }
    bool writable() const { return perms.size() > 1 && perms[1] == 'w'; }
    bool executable() const { return perms.size() > 2 && perms[2] == 'x'; }
};

struct ScanResult {
    uintptr_t address = 0;
    std::vector<uint8_t> previous;
    std::vector<uint8_t> current;
};

struct FreezeEntry {
    int id = 0;
    uintptr_t address = 0;
    ValueType type = ValueType::I32;
    std::vector<uint8_t> value;
    bool enabled = true;
    std::string label;
};

struct PatchEntry {
    std::string label;
    std::string module;
    uintptr_t offset = 0;
    uintptr_t address = 0;
    std::vector<uint8_t> original;
    std::vector<uint8_t> replacement;
    bool enabled = false;
};

enum class CatalogKind { Class, Method, Field };

struct CatalogEntry {
    CatalogKind kind = CatalogKind::Class;
    std::string namespc;
    std::string class_name;
    std::string signature;
    uintptr_t offset = 0;
    bool has_offset = false;
};

struct UnityRuntimeInfo {
    uintptr_t il2cpp_base = 0;
    uintptr_t unity_base = 0;
    uintptr_t il2cpp_init = 0;
    uintptr_t runtime_init = 0;
    uintptr_t unity_init = 0;
    uintptr_t unity_callsite = 0;
    uintptr_t resolver_name = 0;
    uintptr_t resolver_call = 0;
    uintptr_t resolver_store = 0;
    uintptr_t function_slot = 0;
    uintptr_t slot_value = 0;
    std::string il2cpp_path;
    std::string unity_path;
    std::string il2cpp_sha256;
    std::string unity_sha256;
    std::string resolver_string;
    std::vector<uint8_t> callsite_bytes;
    bool callsite_is_call_rax = false;
    bool slot_matches_init = false;
    std::string status = "Nao verificado";
};

struct CriticalOpsDumpInfo {
    uintptr_t metadata_pointer_primary = 0;
    uintptr_t metadata_pointer_mirror = 0;
    uintptr_t metadata_address = 0;
    size_t metadata_size = 0;
    uint32_t metadata_version = 0;
    bool metadata_header_repaired = false;
    size_t il2cpp_dump_size = 0;
    std::string metadata_source;
    std::string metadata_header_preview;
    std::string output_directory;
    std::string status = "Nao iniciado";
};

enum class CriticalOpsInitKind {
    RvaHex,
    RvaDecimal,
    RuntimeAddressHex,
    FileOffsetHex,
    SymbolString,
    BytesHex,
};

struct CriticalOpsInitInput {
    char value[512] = "0x13481CA";
    int kind = static_cast<int>(CriticalOpsInitKind::RvaHex);
    uintptr_t resolved_rva = 0;
    uintptr_t resolved_address = 0;
    std::string status = "Entrada ainda nao validada";
};

struct CriticalOpsMetadataFileInfo {
    size_t file_size = 0;
    uint32_t raw_magic = 0;
    uint32_t raw_version = 0;
    uint32_t output_version = 0;
    bool valid_layout = false;
    bool protected_header = false;
    std::string sha256;
    std::string status = "Arquivo ainda nao analisado";
};

constexpr uintptr_t kIl2CppInitRva = 0x13481ca;
constexpr uintptr_t kRuntimeInitRva = 0x13a022a;
constexpr uintptr_t kUnityInitRva = 0x80a0cd;
constexpr uintptr_t kUnityCallsiteRva = 0x80a1a1;
constexpr uintptr_t kResolverNameRva = 0x8037ea;
constexpr uintptr_t kResolverCallRva = 0x8037f6;
constexpr uintptr_t kResolverStoreRva = 0x8037fb;
constexpr uintptr_t kFunctionSlotRva = 0x17bec30;
constexpr uintptr_t kMetadataPointerRva = 0x323b8f0;
constexpr uintptr_t kMetadataPointerMirrorRva = 0x323b8f8;
constexpr uint32_t kCriticalOpsMetadataVersion = 31;
constexpr const char* kExpectedIl2CppSha256 = "150d0acfcbde1fc6cfea130f0fb9d8d2a508175abb4c5b9d1740d2b0b1e84f18";
constexpr const char* kExpectedUnitySha256 = "8a370d995bb3958ea4b424c67f0d73633b579b29ba048494222531dc7fc66508";
constexpr const char* kExpectedApkMetadataSha256 = "4eb47983738ed59d56967bb96a9a9a027c5933dbb1e635cb959d35372d0e4d1c";
constexpr const char* kExpectedBypassedMetadataSha256 = "fdbe44d54cd24eade90d0676451f425a8606d94d23ff6cdde8fc782dda47ba6b";
constexpr size_t kExpectedApkMetadataSize = 14141624;
constexpr uint32_t kProtectedApkMetadataVersion = 0xffffffe2;
constexpr const char* kCriticalOpsPackage = "com.criticalforceentertainment.criticalops";
constexpr const char* kExpectedIl2CppInitSymbol = "_ZNSt94zms";

static const char* type_name(ValueType type) {
    switch (type) {
        case ValueType::Bool: return "bool";
        case ValueType::I8: return "int8";
        case ValueType::U8: return "uint8";
        case ValueType::I16: return "int16";
        case ValueType::U16: return "uint16";
        case ValueType::I32: return "int32";
        case ValueType::U32: return "uint32";
        case ValueType::I64: return "int64";
        case ValueType::U64: return "uint64";
        case ValueType::F32: return "float";
        case ValueType::F64: return "double";
        case ValueType::Pointer: return "pointer";
    }
    return "unknown";
}

static size_t type_size(ValueType type) {
    switch (type) {
        case ValueType::Bool:
        case ValueType::I8:
        case ValueType::U8: return 1;
        case ValueType::I16:
        case ValueType::U16: return 2;
        case ValueType::I32:
        case ValueType::U32:
        case ValueType::F32: return 4;
        case ValueType::I64:
        case ValueType::U64:
        case ValueType::F64:
        case ValueType::Pointer: return 8;
    }
    return 1;
}

static std::optional<uintptr_t> parse_address(const std::string& text) {
    if (text.empty()) return std::nullopt;
    try {
        size_t used = 0;
        auto value = static_cast<uintptr_t>(std::stoull(text, &used, 16));
        if (used != text.size()) return std::nullopt;
        return value;
    } catch (...) {
        return std::nullopt;
    }
}

template <typename T>
static std::vector<uint8_t> bytes_of(T value) {
    std::vector<uint8_t> out(sizeof(T));
    std::memcpy(out.data(), &value, sizeof(T));
    return out;
}

static std::optional<std::vector<uint8_t>> parse_value(ValueType type, const std::string& text) {
    try {
        size_t used = 0;
        switch (type) {
            case ValueType::Bool: {
                if (text == "true" || text == "TRUE" || text == "1") return bytes_of<uint8_t>(1);
                if (text == "false" || text == "FALSE" || text == "0") return bytes_of<uint8_t>(0);
                return std::nullopt;
            }
            case ValueType::I8: return bytes_of<int8_t>(static_cast<int8_t>(std::stoll(text, &used, 0)));
            case ValueType::U8: return bytes_of<uint8_t>(static_cast<uint8_t>(std::stoull(text, &used, 0)));
            case ValueType::I16: return bytes_of<int16_t>(static_cast<int16_t>(std::stoll(text, &used, 0)));
            case ValueType::U16: return bytes_of<uint16_t>(static_cast<uint16_t>(std::stoull(text, &used, 0)));
            case ValueType::I32: return bytes_of<int32_t>(static_cast<int32_t>(std::stoll(text, &used, 0)));
            case ValueType::U32: return bytes_of<uint32_t>(static_cast<uint32_t>(std::stoull(text, &used, 0)));
            case ValueType::I64: return bytes_of<int64_t>(std::stoll(text, &used, 0));
            case ValueType::U64: return bytes_of<uint64_t>(std::stoull(text, &used, 0));
            case ValueType::F32: return bytes_of<float>(std::stof(text, &used));
            case ValueType::F64: return bytes_of<double>(std::stod(text, &used));
            case ValueType::Pointer: return bytes_of<uint64_t>(std::stoull(text, &used, 0));
        }
    } catch (...) {
    }
    return std::nullopt;
}

template <typename T>
static T load_value(const std::vector<uint8_t>& bytes) {
    T value{};
    if (bytes.size() >= sizeof(T)) std::memcpy(&value, bytes.data(), sizeof(T));
    return value;
}

static long double numeric_value(ValueType type, const std::vector<uint8_t>& bytes) {
    switch (type) {
        case ValueType::Bool: return load_value<uint8_t>(bytes) != 0;
        case ValueType::I8: return load_value<int8_t>(bytes);
        case ValueType::U8: return load_value<uint8_t>(bytes);
        case ValueType::I16: return load_value<int16_t>(bytes);
        case ValueType::U16: return load_value<uint16_t>(bytes);
        case ValueType::I32: return load_value<int32_t>(bytes);
        case ValueType::U32: return load_value<uint32_t>(bytes);
        case ValueType::I64: return static_cast<long double>(load_value<int64_t>(bytes));
        case ValueType::U64:
        case ValueType::Pointer: return static_cast<long double>(load_value<uint64_t>(bytes));
        case ValueType::F32: return load_value<float>(bytes);
        case ValueType::F64: return load_value<double>(bytes);
    }
    return 0;
}

static std::string format_value(ValueType type, const std::vector<uint8_t>& bytes) {
    std::ostringstream out;
    out << std::setprecision(12);
    switch (type) {
        case ValueType::Bool: out << (load_value<uint8_t>(bytes) ? "true" : "false"); break;
        case ValueType::I8: out << static_cast<int>(load_value<int8_t>(bytes)); break;
        case ValueType::U8: out << static_cast<unsigned>(load_value<uint8_t>(bytes)); break;
        case ValueType::I16: out << load_value<int16_t>(bytes); break;
        case ValueType::U16: out << load_value<uint16_t>(bytes); break;
        case ValueType::I32: out << load_value<int32_t>(bytes); break;
        case ValueType::U32: out << load_value<uint32_t>(bytes); break;
        case ValueType::I64: out << load_value<int64_t>(bytes); break;
        case ValueType::U64: out << load_value<uint64_t>(bytes); break;
        case ValueType::F32: out << load_value<float>(bytes); break;
        case ValueType::F64: out << load_value<double>(bytes); break;
        case ValueType::Pointer:
            out << "0x" << std::hex << load_value<uint64_t>(bytes);
            break;
    }
    return out.str();
}

static std::string bytes_to_hex(const std::vector<uint8_t>& bytes) {
    std::ostringstream out;
    out << std::hex << std::uppercase << std::setfill('0');
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (i) out << ' ';
        out << std::setw(2) << static_cast<unsigned>(bytes[i]);
    }
    return out.str();
}

static std::optional<std::vector<uint8_t>> parse_hex(const std::string& text) {
    std::string compact;
    compact.reserve(text.size());
    for (char c : text) {
        if (!std::isspace(static_cast<unsigned char>(c))) compact.push_back(c);
    }
    if (compact.empty() || compact.size() % 2 != 0) return std::nullopt;
    std::vector<uint8_t> bytes;
    bytes.reserve(compact.size() / 2);
    try {
        for (size_t i = 0; i < compact.size(); i += 2) {
            size_t used = 0;
            auto byte = std::stoul(compact.substr(i, 2), &used, 16);
            if (used != 2 || byte > 0xff) return std::nullopt;
            bytes.push_back(static_cast<uint8_t>(byte));
        }
    } catch (...) {
        return std::nullopt;
    }
    return bytes;
}

static int open_mem(int pid, int flags) {
    const std::string path = "/proc/" + std::to_string(pid) + "/mem";
    return ::open(path.c_str(), flags | O_CLOEXEC);
}

static bool read_memory(int pid, uintptr_t address, void* data, size_t size) {
    int fd = open_mem(pid, O_RDONLY);
    if (fd < 0) return false;
    const ssize_t got = ::pread(fd, data, size, static_cast<off_t>(address));
    ::close(fd);
    return got == static_cast<ssize_t>(size);
}

static bool write_memory(int pid, uintptr_t address, const void* data, size_t size) {
    int fd = open_mem(pid, O_WRONLY);
    if (fd < 0) return false;
    const ssize_t wrote = ::pwrite(fd, data, size, static_cast<off_t>(address));
    ::close(fd);
    return wrote == static_cast<ssize_t>(size);
}

static std::vector<Region> read_maps(int pid) {
    std::vector<Region> result;
    std::ifstream maps("/proc/" + std::to_string(pid) + "/maps");
    std::string line;
    while (std::getline(maps, line)) {
        std::istringstream input(line);
        std::string range;
        Region region;
        std::string offset, dev, inode;
        if (!(input >> range >> region.perms >> offset >> dev >> inode)) continue;
        std::getline(input, region.path);
        region.path.erase(region.path.begin(), std::find_if(region.path.begin(), region.path.end(), [](unsigned char c) {
            return !std::isspace(c);
        }));
        const auto dash = range.find('-');
        if (dash == std::string::npos) continue;
        try {
            region.start = std::stoull(range.substr(0, dash), nullptr, 16);
            region.end = std::stoull(range.substr(dash + 1), nullptr, 16);
            region.file_offset = std::stoull(offset, nullptr, 16);
            if (region.start < region.end) result.push_back(std::move(region));
        } catch (...) {
        }
    }
    return result;
}

static std::vector<Region> module_regions(const std::vector<Region>& maps) {
    std::vector<Region> modules;
    std::unordered_map<std::string, size_t> indexes;
    for (const auto& region : maps) {
        if (region.path.empty() || region.path[0] == '[') continue;
        auto [it, inserted] = indexes.emplace(region.path, modules.size());
        if (inserted) {
            modules.push_back(region);
        } else {
            auto& module = modules[it->second];
            module.start = std::min(module.start, region.start);
            module.end = std::max(module.end, region.end);
            if (region.executable()) module.perms = region.perms;
        }
    }
    std::sort(modules.begin(), modules.end(), [](const Region& a, const Region& b) { return a.start < b.start; });
    return modules;
}

static std::optional<uintptr_t> module_base(const std::vector<Region>& maps, const std::string& name) {
    uintptr_t best = std::numeric_limits<uintptr_t>::max();
    for (const auto& region : maps) {
        if (!region.path.empty() && region.path.find(name) != std::string::npos && region.start >= region.file_offset) {
            best = std::min(best, region.start - region.file_offset);
        }
    }
    if (best == std::numeric_limits<uintptr_t>::max()) return std::nullopt;
    return best;
}

static std::string module_path(const std::vector<Region>& maps, const std::string& name) {
    for (const auto& region : maps) {
        if (!region.path.empty() && region.path.find(name) != std::string::npos) return region.path;
    }
    return {};
}

static fs::path process_mapped_file(int pid, std::string mapped_path) {
    const std::string deleted_suffix = " (deleted)";
    if (mapped_path.size() >= deleted_suffix.size() &&
        mapped_path.compare(mapped_path.size() - deleted_suffix.size(), deleted_suffix.size(), deleted_suffix) == 0) {
        mapped_path.resize(mapped_path.size() - deleted_suffix.size());
    }
    if (mapped_path.empty()) return {};
    if (mapped_path[0] == '/') return fs::path("/proc") / std::to_string(pid) / "root" / mapped_path.substr(1);
    return mapped_path;
}

static std::string sha256_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return {};
    EVP_MD_CTX* context = EVP_MD_CTX_new();
    if (!context) return {};
    std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
    unsigned int digest_size = 0;
    bool ok = EVP_DigestInit_ex(context, EVP_sha256(), nullptr) == 1;
    std::array<char, 1024 * 1024> buffer{};
    while (ok && input) {
        input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto amount = input.gcount();
        if (amount > 0) ok = EVP_DigestUpdate(context, buffer.data(), static_cast<size_t>(amount)) == 1;
    }
    if (ok) ok = EVP_DigestFinal_ex(context, digest.data(), &digest_size) == 1;
    EVP_MD_CTX_free(context);
    if (!ok) return {};
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (unsigned int i = 0; i < digest_size; ++i) out << std::setw(2) << static_cast<unsigned>(digest[i]);
    return out.str();
}

static std::optional<uintptr_t> elf_module_load_bias(
    int pid, const std::vector<Region>& maps, const std::string& name,
    const std::string& mapped_path) {
    std::ifstream input(process_mapped_file(pid, mapped_path), std::ios::binary);
    Elf64_Ehdr header{};
    input.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!input || std::memcmp(header.e_ident, ELFMAG, SELFMAG) != 0 ||
        header.e_ident[EI_CLASS] != ELFCLASS64 || header.e_phentsize != sizeof(Elf64_Phdr) ||
        header.e_phnum == 0 || header.e_phnum > 128) {
        return std::nullopt;
    }
    input.seekg(static_cast<std::streamoff>(header.e_phoff));
    std::vector<Elf64_Phdr> program_headers(header.e_phnum);
    input.read(reinterpret_cast<char*>(program_headers.data()),
               static_cast<std::streamsize>(program_headers.size() * sizeof(Elf64_Phdr)));
    if (!input) return std::nullopt;

    std::map<uintptr_t, size_t> candidates;
    for (const auto& region : maps) {
        if (region.path.find(name) == std::string::npos) continue;
        for (const auto& segment : program_headers) {
            if (segment.p_type != PT_LOAD || region.file_offset > segment.p_offset) continue;
            const bool segment_executable = (segment.p_flags & PF_X) != 0;
            if (segment_executable != region.executable()) continue;
            const uint64_t delta = segment.p_offset - region.file_offset;
            const uint64_t alignment = std::max<uint64_t>(segment.p_align, 0x1000);
            if (delta >= alignment || segment.p_vaddr < delta) continue;
            const uint64_t mapped_vaddr = segment.p_vaddr - delta;
            if (region.start < mapped_vaddr) continue;
            const uintptr_t candidate = region.start - static_cast<uintptr_t>(mapped_vaddr);
            candidates[candidate] += segment_executable ? 3 : 1;
        }
    }
    if (candidates.empty()) return std::nullopt;
    return std::max_element(candidates.begin(), candidates.end(),
        [](const auto& left, const auto& right) {
            if (left.second != right.second) return left.second < right.second;
            return left.first > right.first;
        })->first;
}

static std::string read_cstring(int pid, uintptr_t address, size_t max_length = 256) {
    std::vector<char> bytes(max_length + 1, '\0');
    int fd = open_mem(pid, O_RDONLY);
    if (fd < 0) return {};
    const ssize_t got = ::pread(fd, bytes.data(), max_length, static_cast<off_t>(address));
    ::close(fd);
    if (got <= 0) return {};
    bytes[static_cast<size_t>(got)] = '\0';
    std::string value(bytes.data(), strnlen(bytes.data(), static_cast<size_t>(got)));
    if (value.empty() || std::any_of(value.begin(), value.end(), [](unsigned char c) {
            return c < 0x20 || c > 0x7e;
        })) return {};
    return value;
}

class Scanner {
  public:
    int pid = -1;
    ValueType type = ValueType::I32;
    std::vector<ScanResult> results;
    std::string last_error;
    bool truncated = false;

    bool first_scan(const std::vector<uint8_t>& wanted, bool aligned, bool writable_only,
                    uintptr_t start, uintptr_t end, size_t max_results) {
        results.clear();
        last_error.clear();
        truncated = false;
        if (pid <= 0 || wanted.size() != type_size(type)) {
            last_error = "PID ou valor invalido";
            return false;
        }

        const auto maps = read_maps(pid);
        int fd = open_mem(pid, O_RDONLY);
        if (fd < 0) {
            last_error = "Nao foi possivel abrir /proc/" + std::to_string(pid) + "/mem";
            return false;
        }
        const size_t width = wanted.size();
        const size_t step = aligned ? width : 1;
        std::vector<uint8_t> buffer(kChunkSize + width);
        for (const auto& region : maps) {
            if (!region.readable() || (writable_only && !region.writable())) continue;
            uintptr_t region_start = std::max(region.start, start);
            uintptr_t region_end = end ? std::min(region.end, end) : region.end;
            if (region_start >= region_end || region_end - region_start < width) continue;

            for (uintptr_t cursor = region_start; cursor < region_end;) {
                const size_t amount = static_cast<size_t>(std::min<uintptr_t>(kChunkSize, region_end - cursor));
                const ssize_t got = ::pread(fd, buffer.data(), amount, static_cast<off_t>(cursor));
                if (got <= 0) {
                    cursor += amount;
                    continue;
                }
                const size_t available = static_cast<size_t>(got);
                for (size_t offset = 0; offset + width <= available; offset += step) {
                    if (std::memcmp(buffer.data() + offset, wanted.data(), width) == 0) {
                        ScanResult hit;
                        hit.address = cursor + offset;
                        hit.previous = wanted;
                        hit.current = wanted;
                        results.push_back(std::move(hit));
                        if (results.size() >= max_results) {
                            truncated = true;
                            ::close(fd);
                            return true;
                        }
                    }
                }
                cursor += amount;
            }
        }
        ::close(fd);
        return true;
    }

    bool refine(CompareMode mode, const std::optional<std::vector<uint8_t>>& wanted) {
        last_error.clear();
        if (pid <= 0 || results.empty()) {
            last_error = "Nao ha resultados para refinar";
            return false;
        }
        if ((mode == CompareMode::Equal || mode == CompareMode::NotEqual) && !wanted) {
            last_error = "Esse filtro exige um valor";
            return false;
        }
        const size_t width = type_size(type);
        std::vector<ScanResult> kept;
        kept.reserve(results.size());
        for (auto& item : results) {
            std::vector<uint8_t> current(width);
            if (!read_memory(pid, item.address, current.data(), current.size())) continue;
            bool match = false;
            switch (mode) {
                case CompareMode::Equal: match = current == *wanted; break;
                case CompareMode::NotEqual: match = current != *wanted; break;
                case CompareMode::Changed: match = current != item.current; break;
                case CompareMode::Unchanged: match = current == item.current; break;
                case CompareMode::Increased:
                    match = numeric_value(type, current) > numeric_value(type, item.current);
                    break;
                case CompareMode::Decreased:
                    match = numeric_value(type, current) < numeric_value(type, item.current);
                    break;
            }
            if (match) {
                item.previous = std::move(item.current);
                item.current = std::move(current);
                kept.push_back(std::move(item));
            }
        }
        results = std::move(kept);
        return true;
    }

    void refresh(size_t limit = 1000) {
        const size_t width = type_size(type);
        for (size_t i = 0; i < std::min(limit, results.size()); ++i) {
            auto& item = results[i];
            std::vector<uint8_t> current(width);
            if (read_memory(pid, item.address, current.data(), width)) item.current = std::move(current);
        }
    }
};

class FreezeManager {
  public:
    FreezeManager() : worker_([this] { run(); }) {}
    ~FreezeManager() { stop(); }

    void set_pid(int pid) { pid_.store(pid); }

    int add(uintptr_t address, ValueType type, std::vector<uint8_t> value, std::string label) {
        std::lock_guard<std::mutex> lock(mutex_);
        const int id = next_id_++;
        entries_.push_back({id, address, type, std::move(value), true, std::move(label)});
        return id;
    }

    void remove(int id) {
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [id](const FreezeEntry& item) {
            return item.id == id;
        }), entries_.end());
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.clear();
    }

    std::vector<FreezeEntry> snapshot() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return entries_;
    }

    void set_enabled(int id, bool enabled) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& item : entries_) if (item.id == id) item.enabled = enabled;
    }

    void stop() {
        bool expected = true;
        if (running_.compare_exchange_strong(expected, false) && worker_.joinable()) worker_.join();
    }

  private:
    void run() {
        while (running_.load()) {
            const int pid = pid_.load();
            std::vector<FreezeEntry> copy;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                copy = entries_;
            }
            if (pid > 0) {
                for (const auto& item : copy) {
                    if (item.enabled && !item.value.empty()) {
                        write_memory(pid, item.address, item.value.data(), item.value.size());
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
        }
    }

    mutable std::mutex mutex_;
    std::vector<FreezeEntry> entries_;
    std::atomic<int> pid_{-1};
    std::atomic<bool> running_{true};
    std::thread worker_;
    int next_id_ = 1;
};

struct State {
    int pid = -1;
    std::string package;
    LogCallback log;
    Scanner scanner;
    FreezeManager freezes;
    std::vector<PatchEntry> patches;
    std::vector<Region> maps;
    std::vector<Region> modules;
    int type_index = 5;
    int compare_index = 0;
    int selected_result = -1;
    int selected_patch = -1;
    bool aligned = true;
    bool writable_only = true;
    char value[128] = "100";
    char write_value[128] = "9999";
    char range_start[32] = "0";
    char range_end[32] = "0";
    int max_results = static_cast<int>(kDefaultMaxResults);
    char patch_label[128] = "Novo patch";
    char patch_module[256] = "libil2cpp.so";
    char patch_offset[32] = "0x0";
    char patch_address[32] = "0x0";
    char patch_hex[512] = "";
    int patch_arch = 0;
    char disasm_address[32] = "0x0";
    int disasm_size = 128;
    int disasm_arch = 0;
    std::string disassembly;
    char lua_script[32768] = {};
    std::vector<std::string> lua_output;
    bool lua_initialized = false;
    char dump_path[512] = "/home/gullin/cops/manual/dump.cs";
    char catalog_query[256] = "*Player*";
    bool catalog_classes = true;
    bool catalog_methods = true;
    bool catalog_fields = true;
    bool catalog_case_sensitive = false;
    std::vector<CatalogEntry> catalog;
    std::vector<size_t> catalog_results;
    std::string catalog_status = "Nenhum dump.cs carregado";
    UnityRuntimeInfo unity_runtime;
    char unity_query[256] = "*";
    bool unity_namespaces = true;
    bool system_namespaces = true;
    bool unity_include_other = false;
    int unity_selected_class = -1;
    std::vector<size_t> unity_classes;
    std::string unity_selected_namespace;
    char critical_ops_output[512] = "/home/gullin/cops";
    char critical_ops_metadata_path[1024] =
        "/home/gullin/cops/lib/base/assets/bin/Data/Managed/Metadata/global-metadata.dat";
    char critical_ops_browser_directory[1024] =
        "/home/gullin/cops/lib/base/assets/bin/Data/Managed/Metadata";
    CriticalOpsInitInput critical_ops_init;
    CriticalOpsMetadataFileInfo critical_ops_metadata_file;
    CriticalOpsDumpInfo critical_ops_dump;

    State() {
        std::snprintf(lua_script, sizeof(lua_script),
            "-- Automacao externa do Waydroid (enderecos em hexadecimal)\n"
            "local base = mod.module('libil2cpp.so')\n"
            "print('libil2cpp base', base and string.format('0x%%x', base) or 'nao encontrada')\n"
            "-- local hits = mod.scan('100', 'int32', 5000)\n"
            "-- print('resultados', #hits)\n"
            "-- mod.write(hits[1], 'int32', '9999')\n");
    }

    void emit(const std::string& message) {
        if (log) log(message);
    }

    void refresh_maps() {
        maps = read_maps(pid);
        modules = module_regions(maps);
    }
};

static std::unique_ptr<State> g_state;

static ValueType selected_type(State& state) {
    static constexpr ValueType types[] = {
        ValueType::Bool, ValueType::I8, ValueType::U8, ValueType::I16,
        ValueType::U16, ValueType::I32, ValueType::U32, ValueType::I64,
        ValueType::U64, ValueType::F32, ValueType::F64, ValueType::Pointer,
    };
    state.type_index = std::clamp(state.type_index, 0, static_cast<int>(std::size(types)) - 1);
    return types[state.type_index];
}

static void refresh_unity_runtime(State& state, bool calculate_hashes) {
    state.refresh_maps();
    UnityRuntimeInfo info;
    info.il2cpp_path = module_path(state.maps, "libil2cpp.so");
    info.unity_path = module_path(state.maps, "libunity.so");
    info.il2cpp_base = elf_module_load_bias(
        state.pid, state.maps, "libil2cpp.so", info.il2cpp_path)
        .value_or(module_base(state.maps, "libil2cpp.so").value_or(0));
    info.unity_base = elf_module_load_bias(
        state.pid, state.maps, "libunity.so", info.unity_path)
        .value_or(module_base(state.maps, "libunity.so").value_or(0));
    if (!info.il2cpp_base || !info.unity_base) {
        info.status = "libil2cpp.so/libunity.so nao estao mapeadas no PID anexado";
        state.unity_runtime = std::move(info);
        return;
    }

    info.il2cpp_init = info.il2cpp_base + kIl2CppInitRva;
    info.runtime_init = info.il2cpp_base + kRuntimeInitRva;
    info.unity_init = info.unity_base + kUnityInitRva;
    info.unity_callsite = info.unity_base + kUnityCallsiteRva;
    info.resolver_name = info.unity_base + kResolverNameRva;
    info.resolver_call = info.unity_base + kResolverCallRva;
    info.resolver_store = info.unity_base + kResolverStoreRva;
    info.function_slot = info.unity_base + kFunctionSlotRva;
    read_memory(state.pid, info.function_slot, &info.slot_value, sizeof(info.slot_value));
    info.callsite_bytes.resize(8);
    if (!read_memory(state.pid, info.unity_callsite, info.callsite_bytes.data(), info.callsite_bytes.size())) {
        info.callsite_bytes.clear();
    }
    info.callsite_is_call_rax = info.callsite_bytes.size() >= 2 &&
        info.callsite_bytes[0] == 0xff && info.callsite_bytes[1] == 0x10;
    info.slot_matches_init = info.slot_value == info.il2cpp_init;
    info.resolver_string = read_cstring(state.pid, info.resolver_name, 64);
    if (calculate_hashes) {
        info.il2cpp_sha256 = sha256_file(process_mapped_file(state.pid, info.il2cpp_path));
        info.unity_sha256 = sha256_file(process_mapped_file(state.pid, info.unity_path));
    } else {
        info.il2cpp_sha256 = state.unity_runtime.il2cpp_sha256;
        info.unity_sha256 = state.unity_runtime.unity_sha256;
    }

    const bool il2cpp_hash_ok = info.il2cpp_sha256 == kExpectedIl2CppSha256;
    const bool unity_hash_ok = info.unity_sha256 == kExpectedUnitySha256;
    if (calculate_hashes && (!il2cpp_hash_ok || !unity_hash_ok)) {
        info.status = "ATENCAO: pelo menos um SHA-256 nao corresponde ao perfil informado";
    } else if (info.callsite_is_call_rax && info.slot_matches_init) {
        info.status = "Cadeia runtime validada: call [rax] e slot apontam para il2cpp_init";
    } else if (info.callsite_is_call_rax) {
        info.status = "Call site validado; slot ainda nao aponta para o RVA esperado";
    } else {
        info.status = "Bases resolvidas, mas os bytes do call site nao correspondem a call [rax]";
    }
    state.unity_runtime = std::move(info);
}

static bool read_exact_fd(int fd, uintptr_t address, void* output, size_t size) {
    auto* bytes = static_cast<uint8_t*>(output);
    size_t done = 0;
    while (done < size) {
        const ssize_t amount = ::pread(fd, bytes + done, size - done,
                                       static_cast<off_t>(address + done));
        if (amount <= 0) return false;
        done += static_cast<size_t>(amount);
    }
    return true;
}

static bool process_is_critical_ops(int pid) {
    std::ifstream cmdline("/proc/" + std::to_string(pid) + "/cmdline", std::ios::binary);
    if (!cmdline) return false;
    std::string value((std::istreambuf_iterator<char>(cmdline)),
                      std::istreambuf_iterator<char>());
    return value.find(kCriticalOpsPackage) != std::string::npos;
}

static const char* critical_ops_init_kind_name(int kind) {
    static constexpr const char* names[] = {
        "RVA hexadecimal",
        "RVA decimal",
        "Endereco runtime",
        "Offset de arquivo",
        "String / simbolo",
        "Bytes hex",
    };
    kind = std::clamp(kind, 0, static_cast<int>(std::size(names)) - 1);
    return names[kind];
}

static std::optional<uintptr_t> critical_ops_file_offset_to_rva(
    int pid, uintptr_t load_bias, uintptr_t file_offset) {
    int fd = open_mem(pid, O_RDONLY);
    if (fd < 0) return std::nullopt;
    Elf64_Ehdr header{};
    bool valid = read_exact_fd(fd, load_bias, &header, sizeof(header)) &&
        std::memcmp(header.e_ident, ELFMAG, SELFMAG) == 0 &&
        header.e_ident[EI_CLASS] == ELFCLASS64 && header.e_machine == EM_X86_64 &&
        header.e_phentsize == sizeof(Elf64_Phdr) && header.e_phnum > 0 &&
        header.e_phnum <= 128;
    std::vector<Elf64_Phdr> program_headers;
    if (valid) {
        program_headers.resize(header.e_phnum);
        valid = read_exact_fd(fd, load_bias + header.e_phoff, program_headers.data(),
                              program_headers.size() * sizeof(Elf64_Phdr));
    }
    ::close(fd);
    if (!valid) return std::nullopt;
    for (const auto& segment : program_headers) {
        if (segment.p_type != PT_LOAD || file_offset < segment.p_offset) continue;
        const uint64_t distance = static_cast<uint64_t>(file_offset) - segment.p_offset;
        if (distance < segment.p_filesz && segment.p_vaddr <=
            std::numeric_limits<uintptr_t>::max() - distance) {
            return static_cast<uintptr_t>(segment.p_vaddr + distance);
        }
    }
    return std::nullopt;
}

static std::optional<uintptr_t> critical_ops_find_init_bytes(
    State& state, const std::vector<uint8_t>& pattern, std::string& error_out) {
    if (pattern.empty() || pattern.size() > 256) {
        error_out = "Bytes hex deve conter entre 1 e 256 bytes";
        return std::nullopt;
    }
    int fd = open_mem(state.pid, O_RDONLY);
    if (fd < 0) {
        error_out = "Falha abrindo /proc/<pid>/mem para procurar os bytes";
        return std::nullopt;
    }
    std::optional<uintptr_t> match;
    std::vector<uint8_t> buffer(kChunkSize);
    for (const auto& region : state.maps) {
        if (!region.readable() || !region.executable() ||
            region.path.find("libil2cpp.so") == std::string::npos) continue;
        uintptr_t cursor = region.start;
        while (cursor < region.end) {
            const size_t amount = static_cast<size_t>(
                std::min<uintptr_t>(buffer.size(), region.end - cursor));
            if (!read_exact_fd(fd, cursor, buffer.data(), amount)) break;
            for (size_t index = 0; index + pattern.size() <= amount; ++index) {
                if (std::memcmp(buffer.data() + index, pattern.data(), pattern.size()) != 0) continue;
                const uintptr_t candidate = cursor + index;
                if (match && *match != candidate) {
                    ::close(fd);
                    error_out = "Assinatura de bytes ambigua: mais de uma ocorrencia";
                    return std::nullopt;
                }
                match = candidate;
            }
            const size_t overlap = pattern.size() - 1;
            if (amount <= overlap) break;
            cursor += amount - overlap;
        }
    }
    ::close(fd);
    if (!match) error_out = "Assinatura de bytes nao encontrada em libil2cpp.so";
    return match;
}

static bool resolve_critical_ops_init(State& state) {
    auto& input = state.critical_ops_init;
    input.resolved_rva = 0;
    input.resolved_address = 0;
    if (!state.unity_runtime.il2cpp_base) {
        input.status = "libil2cpp.so ainda nao foi resolvida";
        return false;
    }

    std::string value(input.value);
    const auto first = value.find_first_not_of(" \t\r\n");
    const auto last = value.find_last_not_of(" \t\r\n");
    if (first == std::string::npos) {
        input.status = "Informe o il2cpp_init";
        return false;
    }
    value = value.substr(first, last - first + 1);
    input.kind = std::clamp(input.kind, 0,
        static_cast<int>(CriticalOpsInitKind::BytesHex));

    std::optional<uintptr_t> resolved_address;
    std::optional<uintptr_t> resolved_rva;
    switch (static_cast<CriticalOpsInitKind>(input.kind)) {
        case CriticalOpsInitKind::RvaHex: {
            resolved_rva = parse_address(value);
            break;
        }
        case CriticalOpsInitKind::RvaDecimal: {
            try {
                size_t used = 0;
                const auto parsed = std::stoull(value, &used, 10);
                if (used == value.size() && parsed <= std::numeric_limits<uintptr_t>::max()) {
                    resolved_rva = static_cast<uintptr_t>(parsed);
                }
            } catch (...) {
            }
            break;
        }
        case CriticalOpsInitKind::RuntimeAddressHex: {
            resolved_address = parse_address(value);
            if (resolved_address && *resolved_address >= state.unity_runtime.il2cpp_base) {
                resolved_rva = *resolved_address - state.unity_runtime.il2cpp_base;
            }
            break;
        }
        case CriticalOpsInitKind::FileOffsetHex: {
            const auto file_offset = parse_address(value);
            if (file_offset) resolved_rva = critical_ops_file_offset_to_rva(
                state.pid, state.unity_runtime.il2cpp_base, *file_offset);
            break;
        }
        case CriticalOpsInitKind::SymbolString: {
            if (value == kExpectedIl2CppInitSymbol && state.unity_runtime.slot_value) {
                resolved_address = state.unity_runtime.slot_value;
                if (*resolved_address >= state.unity_runtime.il2cpp_base) {
                    resolved_rva = *resolved_address - state.unity_runtime.il2cpp_base;
                }
            }
            break;
        }
        case CriticalOpsInitKind::BytesHex: {
            const auto bytes = parse_hex(value);
            std::string error;
            if (bytes) resolved_address = critical_ops_find_init_bytes(state, *bytes, error);
            else error = "Bytes hex invalidos; use pares como 55 48 89 E5";
            if (!resolved_address) {
                input.status = error;
                return false;
            }
            if (*resolved_address >= state.unity_runtime.il2cpp_base) {
                resolved_rva = *resolved_address - state.unity_runtime.il2cpp_base;
            }
            break;
        }
    }

    if (!resolved_rva) {
        input.status = "Entrada invalida para o tipo selecionado";
        return false;
    }
    if (!resolved_address) {
        if (*resolved_rva > std::numeric_limits<uintptr_t>::max() -
                            state.unity_runtime.il2cpp_base) {
            input.status = "RVA excede o espaco de enderecos";
            return false;
        }
        resolved_address = state.unity_runtime.il2cpp_base + *resolved_rva;
    }
    const bool executable = std::any_of(state.maps.begin(), state.maps.end(),
        [&](const Region& region) {
            return region.executable() && region.path.find("libil2cpp.so") != std::string::npos &&
                   *resolved_address >= region.start && *resolved_address < region.end;
        });
    if (!executable) {
        input.status = "Entrada nao aponta para uma regiao executavel de libil2cpp.so";
        return false;
    }
    input.resolved_rva = *resolved_rva;
    input.resolved_address = *resolved_address;
    std::ostringstream status;
    status << "Resolvido: RVA 0x" << std::hex << std::uppercase << *resolved_rva
           << " -> runtime 0x" << *resolved_address;
    input.status = status.str();
    return true;
}

static bool critical_ops_profile_matches(const UnityRuntimeInfo& runtime,
                                         uintptr_t selected_init) {
    return runtime.il2cpp_base != 0 && runtime.unity_base != 0 &&
           runtime.il2cpp_sha256 == kExpectedIl2CppSha256 &&
           runtime.unity_sha256 == kExpectedUnitySha256 &&
           runtime.callsite_is_call_rax && selected_init != 0 &&
           runtime.slot_value == selected_init;
}

static bool metadata_layout(int fd, uintptr_t address, size_t available,
                            size_t& size_out, uint32_t& version_out,
                            bool allow_protected_header = false,
                            bool* header_repaired_out = nullptr) {
    constexpr uint32_t kMetadataMagic = 0xfab11baf;
    constexpr size_t kMaximumMetadata = 512ULL * 1024 * 1024;
    std::array<uint8_t, 0x400> header{};
    const size_t amount = std::min(header.size(), available);
    if (amount < 0x40 || !read_exact_fd(fd, address, header.data(), amount)) return false;

    uint32_t magic = 0;
    uint32_t version = 0;
    uint32_t first_data_offset = 0;
    std::memcpy(&magic, header.data(), sizeof(magic));
    std::memcpy(&version, header.data() + 4, sizeof(version));
    std::memcpy(&first_data_offset, header.data() + 8, sizeof(first_data_offset));
    bool header_repaired = false;
    if (magic != kMetadataMagic) {
        if (!allow_protected_header) return false;
        header_repaired = true;
    }
    if (version < 16 || version > 40) {
        if (!allow_protected_header) return false;
        version = kCriticalOpsMetadataVersion;
        header_repaired = true;
    }
    if (first_data_offset < 0x40 || first_data_offset > header.size() ||
        first_data_offset > available) {
        return false;
    }

    size_t maximum_end = first_data_offset;
    for (size_t offset = 8; offset + 8 <= first_data_offset; offset += 8) {
        uint32_t table_offset = 0;
        uint32_t table_size = 0;
        std::memcpy(&table_offset, header.data() + offset, sizeof(table_offset));
        std::memcpy(&table_size, header.data() + offset + 4, sizeof(table_size));
        if (table_offset == 0 && table_size == 0) continue;
        const uint64_t end = static_cast<uint64_t>(table_offset) + table_size;
        if (table_offset < first_data_offset || end > available || end > kMaximumMetadata) {
            return false;
        }
        maximum_end = std::max(maximum_end, static_cast<size_t>(end));
    }
    if (maximum_end <= first_data_offset) return false;
    size_out = maximum_end;
    version_out = version;
    if (header_repaired_out) *header_repaired_out = header_repaired;
    return true;
}

static bool metadata_from_pointer_slot(
    int fd, const std::vector<Region>& maps, uintptr_t slot_address,
    uintptr_t& address_out, size_t& size_out, uint32_t& version_out,
    bool& header_repaired_out) {
    uintptr_t metadata = 0;
    if (!read_exact_fd(fd, slot_address, &metadata, sizeof(metadata)) || !metadata) return false;
    const auto region = std::find_if(maps.begin(), maps.end(), [&](const Region& candidate) {
        return candidate.readable() && metadata >= candidate.start && metadata < candidate.end;
    });
    if (region == maps.end()) return false;
    size_t metadata_size = 0;
    uint32_t metadata_version = 0;
    bool header_repaired = false;
    if (!metadata_layout(fd, metadata, region->end - metadata,
                         metadata_size, metadata_version, true,
                         &header_repaired)) return false;
    address_out = metadata;
    size_out = metadata_size;
    version_out = metadata_version;
    header_repaired_out = header_repaired;
    return true;
}

static bool metadata_candidate(
    int fd, const Region& region, uintptr_t address,
    uintptr_t& address_out, size_t& size_out, uint32_t& version_out,
    bool& header_repaired_out) {
    if (!region.readable() || address < region.start || address >= region.end) return false;
    size_t metadata_size = 0;
    uint32_t metadata_version = 0;
    bool header_repaired = false;
    if (!metadata_layout(fd, address, region.end - address,
                         metadata_size, metadata_version, true,
                         &header_repaired)) return false;
    address_out = address;
    size_out = metadata_size;
    version_out = metadata_version;
    header_repaired_out = header_repaired;
    return true;
}

static bool find_pattern_in_region(int fd, const Region& region,
                                   const std::vector<uint8_t>& pattern) {
    if (pattern.empty() || !region.readable() || region.end <= region.start) return false;
    std::vector<uint8_t> buffer(kChunkSize);
    uintptr_t cursor = region.start;
    while (cursor < region.end) {
        const size_t amount = static_cast<size_t>(
            std::min<uintptr_t>(buffer.size(), region.end - cursor));
        if (!read_exact_fd(fd, cursor, buffer.data(), amount)) return false;
        for (size_t index = 0; index + pattern.size() <= amount; ++index) {
            if (std::memcmp(buffer.data() + index, pattern.data(), pattern.size()) == 0) {
                return true;
            }
        }
        const size_t overlap = pattern.size() - 1;
        if (amount <= overlap) break;
        cursor += amount - overlap;
    }
    return false;
}

// Port of Metadata_Searcher_v-4.lua by Lover1500: named range, mscorlib.dll
// at stringOffset (+0x18), then the \0get_fieldOfView\0 signature.
static bool find_metadata_like_gameguardian(
    int fd, const std::vector<Region>& maps,
    uintptr_t& address_out, size_t& size_out, uint32_t& version_out,
    std::string& source_out, bool& header_repaired_out) {
    for (const auto& region : maps) {
        if (region.path.find("global-metadata.dat") == std::string::npos) continue;
        if (metadata_candidate(fd, region, region.start, address_out, size_out,
                               version_out, header_repaired_out)) {
            source_out = "Metadata_Searcher v4: range global-metadata.dat";
            return true;
        }
    }

    constexpr uint32_t kMscorlibPrefix = 0x6f63736d;
    for (const auto& region : maps) {
        if (!region.readable() || region.executable() || region.end - region.start < 0x400) continue;
        uint32_t string_offset = 0;
        if (!read_exact_fd(fd, region.start + 0x18,
                           &string_offset, sizeof(string_offset)) ||
            string_offset < 0x40 || string_offset > region.end - region.start - sizeof(uint32_t)) {
            continue;
        }
        uint32_t prefix = 0;
        if (!read_exact_fd(fd, region.start + string_offset, &prefix, sizeof(prefix)) ||
            prefix != kMscorlibPrefix) continue;
        if (metadata_candidate(fd, region, region.start, address_out, size_out,
                               version_out, header_repaired_out)) {
            source_out = "Metadata_Searcher v4: mscorlib.dll em stringOffset +0x18";
            return true;
        }
    }

    static const std::vector<uint8_t> kFieldOfViewSignature = {
        0x00, 0x67, 0x65, 0x74, 0x5f, 0x66, 0x69, 0x65, 0x6c,
        0x64, 0x4f, 0x66, 0x56, 0x69, 0x65, 0x77, 0x00,
    };
    for (const auto& region : maps) {
        if (!region.readable() || region.executable() || region.end - region.start < 0x400) continue;
        if (!find_pattern_in_region(fd, region, kFieldOfViewSignature)) continue;
        if (metadata_candidate(fd, region, region.start, address_out, size_out,
                               version_out, header_repaired_out)) {
            source_out = "Metadata_Searcher v4: assinatura get_fieldOfView";
            return true;
        }
    }
    return false;
}

[[maybe_unused]] static bool find_critical_ops_metadata(State& state, uintptr_t& address_out,
                                       size_t& size_out, uint32_t& version_out,
                                       std::string& source_out,
                                       bool& header_repaired_out) {
    constexpr std::array<uint8_t, 4> kMetadataMagic = {0xaf, 0x1b, 0xb1, 0xfa};
    constexpr size_t kMaximumRegion = 512ULL * 1024 * 1024;
    state.refresh_maps();
    int fd = open_mem(state.pid, O_RDONLY);
    if (fd < 0) return false;
    read_exact_fd(fd, state.unity_runtime.il2cpp_base + kMetadataPointerRva,
                  &state.critical_ops_dump.metadata_pointer_primary,
                  sizeof(state.critical_ops_dump.metadata_pointer_primary));
    read_exact_fd(fd, state.unity_runtime.il2cpp_base + kMetadataPointerMirrorRva,
                  &state.critical_ops_dump.metadata_pointer_mirror,
                  sizeof(state.critical_ops_dump.metadata_pointer_mirror));
    const uintptr_t preview_address = state.critical_ops_dump.metadata_pointer_primary
        ? state.critical_ops_dump.metadata_pointer_primary
        : state.critical_ops_dump.metadata_pointer_mirror;
    if (preview_address) {
        std::vector<uint8_t> preview(32);
        if (read_exact_fd(fd, preview_address, preview.data(), preview.size())) {
            state.critical_ops_dump.metadata_header_preview = bytes_to_hex(preview);
        }
    }
    if (metadata_from_pointer_slot(fd, state.maps,
            state.unity_runtime.il2cpp_base + kMetadataPointerRva,
            address_out, size_out, version_out, header_repaired_out)) {
        ::close(fd);
        source_out = header_repaired_out
            ? "MetadataCache: libil2cpp + 0x323B8F0 (header protegido restaurado)"
            : "MetadataCache: libil2cpp + 0x323B8F0";
        return true;
    }
    if (metadata_from_pointer_slot(fd, state.maps,
            state.unity_runtime.il2cpp_base + kMetadataPointerMirrorRva,
            address_out, size_out, version_out, header_repaired_out)) {
        ::close(fd);
        source_out = header_repaired_out
            ? "MetadataCache espelho: libil2cpp + 0x323B8F8 (header protegido restaurado)"
            : "MetadataCache espelho: libil2cpp + 0x323B8F8";
        return true;
    }

    if (find_metadata_like_gameguardian(fd, state.maps, address_out, size_out,
            version_out, source_out, header_repaired_out)) {
        ::close(fd);
        if (header_repaired_out) source_out += " (header protegido restaurado)";
        return true;
    }

    std::vector<Region> candidates;
    for (const auto& region : state.maps) {
        const size_t length = region.end - region.start;
        if (!region.readable() || region.executable() || length < 0x1000 || length > kMaximumRegion) continue;
        candidates.push_back(region);
    }
    std::stable_sort(candidates.begin(), candidates.end(), [](const Region& left, const Region& right) {
        auto score = [](const Region& region) {
            if (region.path.find("global-metadata") != std::string::npos) return 0;
            if (region.writable()) return 1;
            return 2;
        };
        return score(left) < score(right);
    });

    std::vector<uint8_t> buffer(kChunkSize);
    for (const auto& region : candidates) {
        uintptr_t cursor = region.start;
        while (cursor < region.end) {
            const size_t amount = static_cast<size_t>(
                std::min<uintptr_t>(buffer.size(), region.end - cursor));
            if (!read_exact_fd(fd, cursor, buffer.data(), amount)) break;
            for (size_t index = 0; index + kMetadataMagic.size() <= amount; ++index) {
                if (std::memcmp(buffer.data() + index, kMetadataMagic.data(),
                                kMetadataMagic.size()) != 0) continue;
                const uintptr_t candidate = cursor + index;
                size_t metadata_size = 0;
                uint32_t metadata_version = 0;
                if (metadata_layout(fd, candidate, region.end - candidate,
                                    metadata_size, metadata_version)) {
                    ::close(fd);
                    address_out = candidate;
                    size_out = metadata_size;
                    version_out = metadata_version;
                    source_out = "Busca pelo magic AF 1B B1 FA";
                    header_repaired_out = false;
                    return true;
                }
            }
            if (amount <= kMetadataMagic.size() - 1) break;
            cursor += amount - (kMetadataMagic.size() - 1);
        }
    }
    ::close(fd);
    return false;
}

[[maybe_unused]] static bool dump_memory_to_file(int fd, uintptr_t address, size_t size,
                                const fs::path& output_path) {
    std::ofstream output(output_path, std::ios::binary);
    if (!output) return false;
    std::vector<uint8_t> buffer(kChunkSize);
    size_t done = 0;
    while (done < size) {
        const size_t amount = std::min(buffer.size(), size - done);
        if (!read_exact_fd(fd, address + done, buffer.data(), amount)) return false;
        output.write(reinterpret_cast<const char*>(buffer.data()),
                     static_cast<std::streamsize>(amount));
        if (!output) return false;
        done += amount;
    }
    return true;
}

static bool repair_metadata_file_header(const fs::path& path, uint32_t version) {
    constexpr uint32_t kMetadataMagic = 0xfab11baf;
    std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
    if (!file) return false;
    file.seekp(0);
    file.write(reinterpret_cast<const char*>(&kMetadataMagic), sizeof(kMetadataMagic));
    file.write(reinterpret_cast<const char*>(&version), sizeof(version));
    file.flush();
    return static_cast<bool>(file);
}

static bool matches_protected_critical_ops_metadata(
    size_t file_size, const std::string& sha256, uint32_t magic, uint32_t version) {
    return file_size == kExpectedApkMetadataSize &&
           sha256 == kExpectedApkMetadataSha256 && magic == 0xfab11baf &&
           version == kProtectedApkMetadataVersion;
}

static bool matches_bypassed_critical_ops_metadata(
    size_t file_size, const std::string& sha256, uint32_t magic, uint32_t version) {
    return file_size == kExpectedApkMetadataSize &&
           sha256 == kExpectedBypassedMetadataSha256 && magic == 0xfab11baf &&
           version == kCriticalOpsMetadataVersion;
}

static bool analyze_critical_ops_metadata_file(State& state) {
    state.critical_ops_metadata_file = CriticalOpsMetadataFileInfo{};
    auto& info = state.critical_ops_metadata_file;
    const fs::path path(state.critical_ops_metadata_path);
    std::error_code error;
    if (!fs::is_regular_file(path, error)) {
        info.status = "Arquivo metadata nao existe ou nao e regular";
        return false;
    }
    const uintmax_t file_size = fs::file_size(path, error);
    if (error || file_size < 0x400 || file_size > 512ULL * 1024 * 1024) {
        info.status = "Tamanho do metadata invalido";
        return false;
    }
    info.file_size = static_cast<size_t>(file_size);
    int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        info.status = "Falha abrindo o metadata selecionado";
        return false;
    }
    std::array<uint32_t, 2> raw_header{};
    const bool header_read = read_exact_fd(fd, 0, raw_header.data(), sizeof(raw_header));
    ::close(fd);
    info.raw_magic = raw_header[0];
    info.raw_version = raw_header[1];
    info.sha256 = sha256_file(path);
    if (!header_read || info.sha256.empty()) {
        info.status = "Falha lendo header ou calculando SHA-256 do metadata";
        return false;
    }

    const bool exact_protected_build = matches_protected_critical_ops_metadata(
        info.file_size, info.sha256, info.raw_magic, info.raw_version);
    const bool exact_bypassed_build = matches_bypassed_critical_ops_metadata(
        info.file_size, info.sha256, info.raw_magic, info.raw_version);
    if (exact_protected_build || exact_bypassed_build) {
        info.valid_layout = true;
        info.protected_header = exact_protected_build;
        info.output_version = kCriticalOpsMetadataVersion;
        info.status = exact_protected_build
            ? "PROTECAO CONFIRMADA PELO SHA-256: versao 0xFFFFFFE2; a copia sera restaurada para v31"
            : "Metadata Critical Ops ja esta com bypass v31 e SHA-256 reconhecido";
        return true;
    }

    fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        info.status = "Falha reabrindo o metadata para validar layout generico";
        return false;
    }
    size_t parsed_size = 0;
    bool header_repaired = false;
    const bool layout_ok = header_read && metadata_layout(
        fd, 0, info.file_size, parsed_size, info.output_version,
        false, &header_repaired);
    ::close(fd);
    info.valid_layout = layout_ok;
    info.protected_header = false;
    if (!layout_ok) {
        info.status = "Arquivo recusado: nao corresponde ao metadata protegido conhecido nem a um layout generico";
        return false;
    }
    info.status = "Metadata IL2CPP generico valido, sem bypass especifico necessario";
    return true;
}

static bool files_equal_after_header(const fs::path& left, const fs::path& right) {
    std::ifstream first(left, std::ios::binary);
    std::ifstream second(right, std::ios::binary);
    if (!first || !second) return false;
    first.seekg(8);
    second.seekg(8);
    std::array<char, 1024 * 1024> first_buffer{};
    std::array<char, 1024 * 1024> second_buffer{};
    while (first && second) {
        first.read(first_buffer.data(), static_cast<std::streamsize>(first_buffer.size()));
        second.read(second_buffer.data(), static_cast<std::streamsize>(second_buffer.size()));
        const auto first_size = first.gcount();
        const auto second_size = second.gcount();
        if (first_size != second_size ||
            std::memcmp(first_buffer.data(), second_buffer.data(),
                        static_cast<size_t>(first_size)) != 0) return false;
        if (first_size == 0) break;
    }
    return true;
}

static bool copy_metadata_with_bypass(State& state, const fs::path& output_path) {
    if (!analyze_critical_ops_metadata_file(state)) return false;
    std::error_code error;
    fs::copy_file(fs::path(state.critical_ops_metadata_path), output_path,
                  fs::copy_options::overwrite_existing, error);
    if (error) return false;
    const auto& info = state.critical_ops_metadata_file;
    if (info.protected_header &&
        !repair_metadata_file_header(output_path, info.output_version)) return false;

    int fd = ::open(output_path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    std::array<uint32_t, 2> output_header{};
    const bool header_ok = read_exact_fd(fd, 0, output_header.data(), sizeof(output_header));
    ::close(fd);
    std::error_code size_error;
    const bool size_ok = fs::file_size(output_path, size_error) == info.file_size && !size_error;
    const bool unchanged_payload = files_equal_after_header(
        fs::path(state.critical_ops_metadata_path), output_path);
    const bool known_hash_ok = info.sha256 != kExpectedApkMetadataSha256 ||
        sha256_file(output_path) == kExpectedBypassedMetadataSha256;
    return header_ok && output_header[0] == 0xfab11baf &&
           output_header[1] == info.output_version && size_ok &&
           unchanged_payload && known_hash_ok;
}

static bool dump_runtime_elf(int fd, uintptr_t load_bias, const fs::path& output_path,
                             size_t& size_out) {
    constexpr size_t kMaximumElf = 512ULL * 1024 * 1024;
    Elf64_Ehdr header{};
    if (!read_exact_fd(fd, load_bias, &header, sizeof(header)) ||
        std::memcmp(header.e_ident, ELFMAG, SELFMAG) != 0 ||
        header.e_ident[EI_CLASS] != ELFCLASS64 || header.e_machine != EM_X86_64 ||
        header.e_phentsize != sizeof(Elf64_Phdr) || header.e_phnum == 0 ||
        header.e_phnum > 128) {
        return false;
    }

    std::vector<Elf64_Phdr> program_headers(header.e_phnum);
    if (!read_exact_fd(fd, load_bias + header.e_phoff, program_headers.data(),
                       program_headers.size() * sizeof(Elf64_Phdr))) return false;

    size_t image_size = sizeof(Elf64_Ehdr);
    for (const auto& segment : program_headers) {
        if (segment.p_type != PT_LOAD || segment.p_filesz == 0) continue;
        const uint64_t end = segment.p_offset + segment.p_filesz;
        if (end > kMaximumElf) return false;
        image_size = std::max(image_size, static_cast<size_t>(end));
    }

    std::vector<uint8_t> image(image_size, 0);
    for (const auto& segment : program_headers) {
        if (segment.p_type != PT_LOAD || segment.p_filesz == 0) continue;
        if (!read_exact_fd(fd, load_bias + segment.p_vaddr,
                           image.data() + segment.p_offset,
                           static_cast<size_t>(segment.p_filesz))) return false;
    }

    auto* dumped_header = reinterpret_cast<Elf64_Ehdr*>(image.data());
    dumped_header->e_shoff = 0;
    dumped_header->e_shnum = 0;
    dumped_header->e_shstrndx = SHN_UNDEF;
    std::ofstream output(output_path, std::ios::binary);
    if (!output) return false;
    output.write(reinterpret_cast<const char*>(image.data()),
                 static_cast<std::streamsize>(image.size()));
    if (!output) return false;
    size_out = image.size();
    return true;
}

static std::string critical_ops_timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t value = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_r(&value, &tm);
    std::ostringstream output;
    output << std::put_time(&tm, "%Y%m%d-%H%M%S");
    return output.str();
}

static bool run_critical_ops_dump(State& state) {
    state.critical_ops_dump = CriticalOpsDumpInfo{};
    if (state.pid <= 0 || !process_is_critical_ops(state.pid)) {
        state.critical_ops_dump.status = "O PID anexado nao pertence ao Critical Ops";
        return false;
    }

    refresh_unity_runtime(state, true);
    if (!resolve_critical_ops_init(state)) {
        state.critical_ops_dump.status = "il2cpp_init invalido: " + state.critical_ops_init.status;
        return false;
    }
    if (!critical_ops_profile_matches(state.unity_runtime,
                                      state.critical_ops_init.resolved_address)) {
        state.critical_ops_dump.status =
            "Build/runtime recusado: SHA-256, call [rax] ou il2cpp_init informado nao confere";
        return false;
    }

    if (!analyze_critical_ops_metadata_file(state)) {
        state.critical_ops_dump.status = state.critical_ops_metadata_file.status;
        return false;
    }
    state.critical_ops_dump.metadata_size = state.critical_ops_metadata_file.file_size;
    state.critical_ops_dump.metadata_version = state.critical_ops_metadata_file.output_version;
    state.critical_ops_dump.metadata_header_repaired =
        state.critical_ops_metadata_file.protected_header;
    state.critical_ops_dump.metadata_source =
        "Arquivo extraido do APK: " + std::string(state.critical_ops_metadata_path);

    const fs::path output_directory = fs::path(state.critical_ops_output) /
        (critical_ops_timestamp() + "-pid" + std::to_string(state.pid) +
         "-criticalops-x86_64-runtime");
    const fs::path staging_directory = output_directory.string() + ".part";
    std::error_code error;
    if (fs::exists(output_directory, error) || fs::exists(staging_directory, error)) {
        state.critical_ops_dump.status = "Diretorio de dump desta sessao ja existe";
        return false;
    }
    fs::create_directories(staging_directory, error);
    if (error) {
        state.critical_ops_dump.status = "Falha criando diretorio: " + error.message();
        return false;
    }

    const fs::path metadata_path = staging_directory / "global-metadata.dat";
    const fs::path il2cpp_path = staging_directory / "libil2cpp-runtime.so";
    const bool metadata_ok = copy_metadata_with_bypass(state, metadata_path);
    if (!metadata_ok) {
        fs::remove_all(staging_directory, error);
        state.critical_ops_dump.status =
            "Falha copiando/validando o metadata selecionado com bypass";
        return false;
    }
    int fd = open_mem(state.pid, O_RDONLY);
    if (fd < 0) {
        fs::remove_all(staging_directory, error);
        state.critical_ops_dump.status = "Falha abrindo /proc/<pid>/mem";
        return false;
    }
    const bool il2cpp_ok = metadata_ok && dump_runtime_elf(fd,
        state.unity_runtime.il2cpp_base, il2cpp_path,
        state.critical_ops_dump.il2cpp_dump_size);
    ::close(fd);
    if (!metadata_ok || !il2cpp_ok) {
        fs::remove_all(staging_directory, error);
        state.critical_ops_dump.status = "Falha lendo os segmentos runtime de libil2cpp.so";
        return false;
    }

    std::ofstream manifest(staging_directory / "dump-info.txt");
    manifest << "package=" << kCriticalOpsPackage << '\n'
             << "pid=" << state.pid << '\n'
             << "il2cpp_init_input_type="
             << critical_ops_init_kind_name(state.critical_ops_init.kind) << '\n'
             << "il2cpp_init_input=" << state.critical_ops_init.value << '\n'
             << std::hex << std::showbase
             << "libil2cpp_base=" << state.unity_runtime.il2cpp_base << '\n'
             << "il2cpp_init_rva=" << state.critical_ops_init.resolved_rva << '\n'
             << "il2cpp_init_runtime=" << state.critical_ops_init.resolved_address << '\n'
             << "runtime_init_rva=" << kRuntimeInitRva << '\n'
             << "metadata_runtime=" << state.critical_ops_dump.metadata_address << '\n'
             << "metadata_pointer_primary="
             << state.critical_ops_dump.metadata_pointer_primary << '\n'
             << "metadata_pointer_mirror="
             << state.critical_ops_dump.metadata_pointer_mirror << '\n'
             << std::dec
             << "metadata_source=" << state.critical_ops_dump.metadata_source << '\n'
             << "metadata_source_sha256=" << state.critical_ops_metadata_file.sha256 << '\n'
             << std::hex << std::showbase
             << "metadata_raw_magic=" << state.critical_ops_metadata_file.raw_magic << '\n'
             << "metadata_raw_version=" << state.critical_ops_metadata_file.raw_version << '\n'
             << std::dec
             << "metadata_header_repaired="
             << (state.critical_ops_dump.metadata_header_repaired ? "yes" : "no") << '\n'
             << "metadata_version=" << state.critical_ops_dump.metadata_version << '\n'
             << "metadata_size=" << state.critical_ops_dump.metadata_size << '\n'
             << "libil2cpp_size=" << state.critical_ops_dump.il2cpp_dump_size << '\n'
             << "source_libil2cpp_sha256=" << state.unity_runtime.il2cpp_sha256 << '\n'
             << "source_libunity_sha256=" << state.unity_runtime.unity_sha256 << '\n'
             << "dump_libil2cpp_sha256=" << sha256_file(il2cpp_path) << '\n'
             << "dump_metadata_sha256=" << sha256_file(metadata_path) << '\n';
    manifest.close();
    if (!manifest) {
        fs::remove_all(staging_directory, error);
        state.critical_ops_dump.status = "Falha escrevendo dump-info.txt";
        return false;
    }

    fs::rename(staging_directory, output_directory, error);
    if (error) {
        const std::string rename_error = error.message();
        fs::remove_all(staging_directory, error);
        state.critical_ops_dump.status = "Falha publicando diretorio do dump: " + rename_error;
        return false;
    }

    state.critical_ops_dump.output_directory = output_directory.string();
    state.critical_ops_dump.status = "Dump runtime concluido";
    return true;
}

static std::optional<uintptr_t> resolve_patch_address(State& state, const std::string& module,
                                                       const std::string& offset_text,
                                                       const std::string& address_text) {
    if (!module.empty()) {
        auto base = module_base(state.maps, module);
        auto offset = parse_address(offset_text);
        if (!base || !offset) return std::nullopt;
        return *base + *offset;
    }
    return parse_address(address_text);
}

static bool set_patch(State& state, size_t index, bool enabled) {
    if (index >= state.patches.size() || state.pid <= 0) return false;
    auto& patch = state.patches[index];
    if (enabled && !patch.enabled) {
        state.refresh_maps();
        if (!patch.module.empty()) {
            auto base = module_base(state.maps, patch.module);
            if (!base) return false;
            patch.address = *base + patch.offset;
        }
        patch.original.resize(patch.replacement.size());
        if (!read_memory(state.pid, patch.address, patch.original.data(), patch.original.size())) return false;
    }
    const auto& bytes = enabled ? patch.replacement : patch.original;
    if (bytes.empty() || !write_memory(state.pid, patch.address, bytes.data(), bytes.size())) return false;
    patch.enabled = enabled;
    return true;
}

static std::string sanitize_filename(std::string value) {
    for (char& c : value) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '-' && c != '_') c = '_';
    }
    return value.empty() ? "default" : value;
}

static fs::path profile_path(const State& state) {
    return fs::path("modding_profiles") / (sanitize_filename(state.package) + ".patches");
}

static bool save_patches(State& state) {
    std::error_code ec;
    fs::create_directories(profile_path(state).parent_path(), ec);
    std::ofstream out(profile_path(state), std::ios::trunc);
    if (!out) return false;
    out << "# waydroid-overlay-patches-v1\n";
    for (const auto& patch : state.patches) {
        out << std::quoted(patch.label) << '\t' << std::quoted(patch.module) << '\t'
            << std::hex << patch.offset << '\t' << patch.address << '\t'
            << std::quoted(bytes_to_hex(patch.original)) << '\t'
            << std::quoted(bytes_to_hex(patch.replacement)) << '\t'
            << std::dec << patch.enabled << '\n';
    }
    return out.good();
}

static bool load_patches(State& state) {
    std::ifstream in(profile_path(state));
    if (!in) return false;
    std::vector<PatchEntry> loaded;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        PatchEntry patch;
        std::string original, replacement;
        int enabled = 0;
        if (!(row >> std::quoted(patch.label) >> std::quoted(patch.module) >> std::hex
                  >> patch.offset >> patch.address >> std::quoted(original) >> std::quoted(replacement)
                  >> std::dec >> enabled)) continue;
        auto original_bytes = parse_hex(original);
        auto replacement_bytes = parse_hex(replacement);
        if (!original_bytes || !replacement_bytes || original_bytes->size() != replacement_bytes->size()) continue;
        patch.original = std::move(*original_bytes);
        patch.replacement = std::move(*replacement_bytes);
        (void)enabled;
        patch.enabled = false;
        loaded.push_back(std::move(patch));
    }
    state.patches = std::move(loaded);
    return true;
}

static std::vector<uint8_t> patch_template(int arch, int kind) {
    if (arch == 1) { // AArch64
        switch (kind) {
            case 0: return {0x1f, 0x20, 0x03, 0xd5}; // nop
            case 1: return {0xc0, 0x03, 0x5f, 0xd6}; // ret
            case 2: return {0x00, 0x00, 0x80, 0x52, 0xc0, 0x03, 0x5f, 0xd6}; // false
            case 3: return {0x20, 0x00, 0x80, 0x52, 0xc0, 0x03, 0x5f, 0xd6}; // true
        }
    } else if (arch == 2) { // ARM32
        switch (kind) {
            case 0: return {0x00, 0xf0, 0x20, 0xe3};
            case 1: return {0x1e, 0xff, 0x2f, 0xe1};
            case 2: return {0x00, 0x00, 0xa0, 0xe3, 0x1e, 0xff, 0x2f, 0xe1};
            case 3: return {0x01, 0x00, 0xa0, 0xe3, 0x1e, 0xff, 0x2f, 0xe1};
        }
    } else { // x86_64
        switch (kind) {
            case 0: return {0x90};
            case 1: return {0xc3};
            case 2: return {0x31, 0xc0, 0xc3};
            case 3: return {0xb8, 0x01, 0x00, 0x00, 0x00, 0xc3};
        }
    }
    return {};
}

static void append_u32_le(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value));
    out.push_back(static_cast<uint8_t>(value >> 8));
    out.push_back(static_cast<uint8_t>(value >> 16));
    out.push_back(static_cast<uint8_t>(value >> 24));
}

static void append_u64_le(std::vector<uint8_t>& out, uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8) out.push_back(static_cast<uint8_t>(value >> shift));
}

static uint64_t bytes_as_u64(const std::vector<uint8_t>& bytes) {
    uint64_t value = 0;
    std::memcpy(&value, bytes.data(), std::min(bytes.size(), sizeof(value)));
    return value;
}

static std::optional<std::vector<uint8_t>> return_value_patch(int arch, ValueType type,
                                                               const std::string& text) {
    auto parsed = parse_value(type, text);
    if (!parsed) return std::nullopt;
    const uint64_t bits = bytes_as_u64(*parsed);
    std::vector<uint8_t> out;
    if (arch == 0) { // x86_64 SysV
        if (type == ValueType::F32) {
            out.push_back(0xb8); append_u32_le(out, static_cast<uint32_t>(bits));
            out.insert(out.end(), {0x66, 0x0f, 0x6e, 0xc0, 0xc3}); // movd xmm0,eax; ret
        } else if (type == ValueType::F64) {
            out.insert(out.end(), {0x48, 0xb8}); append_u64_le(out, bits);
            out.insert(out.end(), {0x66, 0x48, 0x0f, 0x6e, 0xc0, 0xc3}); // movq xmm0,rax; ret
        } else if (type_size(type) <= 4) {
            out.push_back(0xb8); append_u32_le(out, static_cast<uint32_t>(bits)); out.push_back(0xc3);
        } else {
            out.insert(out.end(), {0x48, 0xb8}); append_u64_le(out, bits); out.push_back(0xc3);
        }
        return out;
    }
    if (arch == 1) { // AArch64 AAPCS64
        const bool fp32 = type == ValueType::F32;
        const bool fp64 = type == ValueType::F64;
        if (fp32) {
            append_u32_le(out, 0x52800000u | ((static_cast<uint32_t>(bits) & 0xffffu) << 5));
            append_u32_le(out, 0x72a00000u | (((static_cast<uint32_t>(bits) >> 16) & 0xffffu) << 5));
            append_u32_le(out, 0x1e270000u); // fmov s0, w0
        } else {
            append_u32_le(out, 0xd2800000u | ((bits & 0xffffu) << 5));
            append_u32_le(out, 0xf2a00000u | (((bits >> 16) & 0xffffu) << 5));
            append_u32_le(out, 0xf2c00000u | (((bits >> 32) & 0xffffu) << 5));
            append_u32_le(out, 0xf2e00000u | (((bits >> 48) & 0xffffu) << 5));
            if (fp64) append_u32_le(out, 0x9e670000u); // fmov d0, x0
        }
        append_u32_le(out, 0xd65f03c0u); // ret
        return out;
    }
    if (arch == 2 && type != ValueType::F32 && type != ValueType::F64) { // ARM32 ARM mode
        auto emit_mov16 = [&](unsigned reg, uint16_t imm, bool top) {
            const uint32_t instruction = (top ? 0xe3400000u : 0xe3000000u) |
                (reg << 12) | ((static_cast<uint32_t>(imm) & 0xf000u) << 4) | (imm & 0x0fffu);
            append_u32_le(out, instruction);
        };
        emit_mov16(0, static_cast<uint16_t>(bits), false);
        emit_mov16(0, static_cast<uint16_t>(bits >> 16), true);
        if (type_size(type) == 8) {
            emit_mov16(1, static_cast<uint16_t>(bits >> 32), false);
            emit_mov16(1, static_cast<uint16_t>(bits >> 48), true);
        }
        append_u32_le(out, 0xe12fff1eu); // bx lr
        return out;
    }
    return std::nullopt;
}

static std::string trim(std::string value) {
    const auto first = std::find_if(value.begin(), value.end(), [](unsigned char c) { return !std::isspace(c); });
    const auto last = std::find_if(value.rbegin(), value.rend(), [](unsigned char c) { return !std::isspace(c); }).base();
    if (first >= last) return {};
    return std::string(first, last);
}

static bool wildcard_match(std::string text, std::string pattern, bool case_sensitive) {
    if (!case_sensitive) {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
        std::transform(pattern.begin(), pattern.end(), pattern.begin(), [](unsigned char c) { return std::tolower(c); });
    }
    size_t text_pos = 0, pattern_pos = 0, star = std::string::npos, retry = 0;
    while (text_pos < text.size()) {
        if (pattern_pos < pattern.size() && (pattern[pattern_pos] == '?' || pattern[pattern_pos] == text[text_pos])) {
            ++text_pos;
            ++pattern_pos;
        } else if (pattern_pos < pattern.size() && pattern[pattern_pos] == '*') {
            star = pattern_pos++;
            retry = text_pos;
        } else if (star != std::string::npos) {
            pattern_pos = star + 1;
            text_pos = ++retry;
        } else {
            return false;
        }
    }
    while (pattern_pos < pattern.size() && pattern[pattern_pos] == '*') ++pattern_pos;
    return pattern_pos == pattern.size();
}

static std::optional<uintptr_t> parse_dump_offset(const std::string& line) {
    const std::string marker = "Offset: 0x";
    const auto position = line.find(marker);
    if (position == std::string::npos) return std::nullopt;
    size_t end = position + marker.size();
    while (end < line.size() && std::isxdigit(static_cast<unsigned char>(line[end]))) ++end;
    try {
        return static_cast<uintptr_t>(std::stoull(line.substr(position + marker.size(), end - position - marker.size()), nullptr, 16));
    } catch (...) {
        return std::nullopt;
    }
}

static std::string class_name_from_declaration(const std::string& line) {
    static const char* tokens[] = {" class ", " struct ", " enum ", " interface "};
    for (const char* token : tokens) {
        const auto pos = line.find(token);
        if (pos == std::string::npos) continue;
        size_t begin = pos + std::strlen(token);
        size_t end = begin;
        while (end < line.size() && !std::isspace(static_cast<unsigned char>(line[end])) &&
               line[end] != ':' && line[end] != '{') ++end;
        return line.substr(begin, end - begin);
    }
    return {};
}

static bool load_catalog(State& state, const fs::path& path) {
    std::ifstream input(path);
    if (!input) {
        state.catalog_status = "Nao foi possivel abrir " + path.string();
        return false;
    }
    state.catalog.clear();
    state.catalog_results.clear();
    std::string namespc;
    std::string class_name;
    std::optional<uintptr_t> pending_method_offset;
    std::string line;
    while (std::getline(input, line)) {
        const std::string clean = trim(line);
        if (clean.rfind("// Namespace:", 0) == 0) {
            namespc = trim(clean.substr(std::strlen("// Namespace:")));
            class_name.clear();
            continue;
        }
        const std::string declared_class = class_name_from_declaration(" " + clean);
        if (!declared_class.empty() && clean.find('(') == std::string::npos) {
            class_name = declared_class;
            state.catalog.push_back({CatalogKind::Class, namespc, class_name, clean, 0, false});
            continue;
        }
        if (clean.rfind("// RVA:", 0) == 0) {
            pending_method_offset = parse_dump_offset(clean);
            continue;
        }
        if (pending_method_offset && !clean.empty() && clean.rfind("//", 0) != 0) {
            if (clean.find('(') != std::string::npos) {
                state.catalog.push_back({CatalogKind::Method, namespc, class_name, clean,
                                         *pending_method_offset, true});
            }
            pending_method_offset.reset();
            continue;
        }
        const auto field_comment = clean.find("; // 0x");
        if (field_comment != std::string::npos && !class_name.empty()) {
            uintptr_t offset = 0;
            bool has_offset = false;
            try {
                offset = std::stoull(clean.substr(field_comment + 7), nullptr, 16);
                has_offset = true;
            } catch (...) {
            }
            state.catalog.push_back({CatalogKind::Field, namespc, class_name,
                                     clean.substr(0, field_comment + 1), offset, has_offset});
        }
    }
    std::snprintf(state.dump_path, sizeof(state.dump_path), "%s", path.c_str());
    state.catalog_status = std::to_string(state.catalog.size()) + " simbolos carregados de " + path.string();
    return !state.catalog.empty();
}

static std::optional<fs::path> newest_dump_cs() {
    const fs::path root("/home/gullin/cops");
    std::error_code ec;
    if (!fs::exists(root, ec)) return std::nullopt;
    fs::path newest;
    fs::file_time_type newest_time{};
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
        if (ec) {
            ec.clear();
            continue;
        }
        if (!it->is_regular_file(ec) || it->path().filename() != "dump.cs") continue;
        const auto time = it->last_write_time(ec);
        if (newest.empty() || (!ec && time > newest_time)) {
            newest = it->path();
            newest_time = time;
        }
    }
    if (newest.empty()) return std::nullopt;
    return newest;
}

static void search_catalog(State& state) {
    state.catalog_results.clear();
    std::string pattern = state.catalog_query;
    if (pattern.empty()) pattern = "*";
    if (pattern.find('*') == std::string::npos && pattern.find('?') == std::string::npos) pattern = "*" + pattern + "*";
    for (size_t i = 0; i < state.catalog.size(); ++i) {
        const auto& entry = state.catalog[i];
        if ((entry.kind == CatalogKind::Class && !state.catalog_classes) ||
            (entry.kind == CatalogKind::Method && !state.catalog_methods) ||
            (entry.kind == CatalogKind::Field && !state.catalog_fields)) continue;
        const std::string full = entry.namespc + "." + entry.class_name + "::" + entry.signature;
        if (wildcard_match(full, pattern, state.catalog_case_sensitive)) state.catalog_results.push_back(i);
        if (state.catalog_results.size() >= 5000) break;
    }
    state.catalog_status = std::to_string(state.catalog_results.size()) + " resultados (limite 5000)";
}

static bool is_unity_namespace(const std::string& namespc) {
    return namespc == "Unity" || namespc.rfind("Unity.", 0) == 0 ||
           namespc == "UnityEngine" || namespc.rfind("UnityEngine.", 0) == 0;
}

static bool is_system_namespace(const std::string& namespc) {
    return namespc == "System" || namespc.rfind("System.", 0) == 0;
}

static void rebuild_unity_classes(State& state) {
    state.unity_classes.clear();
    std::string pattern = state.unity_query;
    if (pattern.empty()) pattern = "*";
    if (pattern.find('*') == std::string::npos && pattern.find('?') == std::string::npos) pattern = "*" + pattern + "*";
    for (size_t i = 0; i < state.catalog.size(); ++i) {
        const auto& entry = state.catalog[i];
        if (entry.kind != CatalogKind::Class) continue;
        const bool namespace_allowed = (state.unity_namespaces && is_unity_namespace(entry.namespc)) ||
                                       (state.system_namespaces && is_system_namespace(entry.namespc)) ||
                                       state.unity_include_other;
        if (!namespace_allowed) continue;
        const std::string full_name = entry.namespc.empty() ? entry.class_name : entry.namespc + "." + entry.class_name;
        if (wildcard_match(full_name, pattern, false) || wildcard_match(entry.signature, pattern, false)) {
            state.unity_classes.push_back(i);
        }
    }
    if (state.unity_selected_class >= static_cast<int>(state.catalog.size())) state.unity_selected_class = -1;
}

static void send_method_to_patcher(State& state, const CatalogEntry& method) {
    if (!method.has_offset) return;
    std::snprintf(state.patch_module, sizeof(state.patch_module), "libil2cpp.so");
    std::snprintf(state.patch_offset, sizeof(state.patch_offset), "0x%lx", method.offset);
    std::snprintf(state.patch_label, sizeof(state.patch_label), "%s::%s",
                  method.class_name.c_str(), method.signature.c_str());
    if (state.unity_runtime.il2cpp_base) {
        std::snprintf(state.disasm_address, sizeof(state.disasm_address), "0x%lx",
                      state.unity_runtime.il2cpp_base + method.offset);
    }
    state.emit("Unity Explorer: metodo enviado para Patches");
}

static bool disassemble(State& state) {
    auto address = parse_address(state.disasm_address);
    if (!address || state.pid <= 0 || state.disasm_size <= 0) return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(state.disasm_size));
    if (!read_memory(state.pid, *address, bytes.data(), bytes.size())) return false;

    cs_arch arch = CS_ARCH_X86;
    cs_mode mode = CS_MODE_64;
    if (state.disasm_arch == 1) {
        arch = CS_ARCH_ARM64;
        mode = CS_MODE_LITTLE_ENDIAN;
    } else if (state.disasm_arch == 2) {
        arch = CS_ARCH_ARM;
        mode = CS_MODE_ARM;
    }
    csh handle = 0;
    if (cs_open(arch, mode, &handle) != CS_ERR_OK) return false;
    cs_option(handle, CS_OPT_SYNTAX, CS_OPT_SYNTAX_INTEL);
    cs_insn* instructions = nullptr;
    const size_t count = cs_disasm(handle, bytes.data(), bytes.size(), *address, 0, &instructions);
    std::ostringstream out;
    if (count == 0) {
        cs_close(&handle);
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        out << "0x" << std::hex << instructions[i].address << "  ";
        for (size_t b = 0; b < instructions[i].size; ++b) {
            out << std::setw(2) << std::setfill('0') << static_cast<unsigned>(instructions[i].bytes[b]) << ' ';
        }
        out << "\t" << instructions[i].mnemonic << "\t" << instructions[i].op_str << '\n';
    }
    cs_free(instructions, count);
    cs_close(&handle);
    state.disassembly = out.str();
    return true;
}

static State* lua_state_context(lua_State* lua) {
    lua_getfield(lua, LUA_REGISTRYINDEX, "waydroid_modding_state");
    State* state = static_cast<State*>(lua_touserdata(lua, -1));
    lua_pop(lua, 1);
    return state;
}

static std::optional<ValueType> lua_value_type(lua_State* lua, int index) {
    const std::string type = luaL_checkstring(lua, index);
    static const std::pair<const char*, ValueType> names[] = {
        {"bool", ValueType::Bool}, {"int8", ValueType::I8}, {"uint8", ValueType::U8},
        {"int16", ValueType::I16}, {"uint16", ValueType::U16}, {"int32", ValueType::I32},
        {"uint32", ValueType::U32}, {"int64", ValueType::I64}, {"uint64", ValueType::U64},
        {"float", ValueType::F32}, {"double", ValueType::F64}, {"pointer", ValueType::Pointer},
    };
    for (const auto& item : names) if (type == item.first) return item.second;
    return std::nullopt;
}

static int lua_print(lua_State* lua) {
    State* state = lua_state_context(lua);
    std::ostringstream out;
    const int count = lua_gettop(lua);
    for (int i = 1; i <= count; ++i) {
        size_t length = 0;
        const char* value = luaL_tolstring(lua, i, &length);
        if (i > 1) out << '\t';
        if (value) out.write(value, static_cast<std::streamsize>(length));
        lua_pop(lua, 1);
    }
    if (state) state->lua_output.push_back(out.str());
    return 0;
}

static int lua_module(lua_State* lua) {
    State* state = lua_state_context(lua);
    const char* name = luaL_checkstring(lua, 1);
    if (!state) return 0;
    state->refresh_maps();
    auto base = module_base(state->maps, name);
    if (!base) {
        lua_pushnil(lua);
    } else {
        lua_pushinteger(lua, static_cast<lua_Integer>(*base));
    }
    return 1;
}

static int lua_read(lua_State* lua) {
    State* state = lua_state_context(lua);
    const uintptr_t address = static_cast<uintptr_t>(luaL_checkinteger(lua, 1));
    auto type = lua_value_type(lua, 2);
    if (!state || !type) return luaL_error(lua, "tipo invalido");
    std::vector<uint8_t> bytes(type_size(*type));
    if (!read_memory(state->pid, address, bytes.data(), bytes.size())) {
        lua_pushnil(lua);
        lua_pushstring(lua, "falha de leitura");
        return 2;
    }
    if (*type == ValueType::F32 || *type == ValueType::F64) {
        lua_pushnumber(lua, static_cast<lua_Number>(numeric_value(*type, bytes)));
    } else if (*type == ValueType::Bool) {
        lua_pushboolean(lua, load_value<uint8_t>(bytes) != 0);
    } else {
        lua_pushinteger(lua, static_cast<lua_Integer>(numeric_value(*type, bytes)));
    }
    return 1;
}

static int lua_write(lua_State* lua) {
    State* state = lua_state_context(lua);
    const uintptr_t address = static_cast<uintptr_t>(luaL_checkinteger(lua, 1));
    auto type = lua_value_type(lua, 2);
    const char* value = luaL_checkstring(lua, 3);
    if (!state || !type) return luaL_error(lua, "tipo invalido");
    auto bytes = parse_value(*type, value);
    lua_pushboolean(lua, bytes && write_memory(state->pid, address, bytes->data(), bytes->size()));
    return 1;
}

static int lua_scan(lua_State* lua) {
    State* state = lua_state_context(lua);
    const char* value = luaL_checkstring(lua, 1);
    auto type = lua_value_type(lua, 2);
    const int max_results = static_cast<int>(luaL_optinteger(lua, 3, 10000));
    if (!state || !type) return luaL_error(lua, "tipo invalido");
    auto bytes = parse_value(*type, value);
    if (!bytes) return luaL_error(lua, "valor invalido");
    state->scanner.pid = state->pid;
    state->scanner.type = *type;
    if (!state->scanner.first_scan(*bytes, true, true, 0, 0, std::clamp(max_results, 1, 500000))) {
        return luaL_error(lua, "%s", state->scanner.last_error.c_str());
    }
    lua_createtable(lua, static_cast<int>(state->scanner.results.size()), 0);
    for (size_t i = 0; i < state->scanner.results.size(); ++i) {
        lua_pushinteger(lua, static_cast<lua_Integer>(state->scanner.results[i].address));
        lua_rawseti(lua, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

static int lua_refine(lua_State* lua) {
    State* state = lua_state_context(lua);
    const std::string mode_name = luaL_checkstring(lua, 1);
    if (!state) return 0;
    static const std::pair<const char*, CompareMode> modes[] = {
        {"equal", CompareMode::Equal}, {"not_equal", CompareMode::NotEqual},
        {"changed", CompareMode::Changed}, {"unchanged", CompareMode::Unchanged},
        {"increased", CompareMode::Increased}, {"decreased", CompareMode::Decreased},
    };
    std::optional<CompareMode> mode;
    for (const auto& item : modes) if (mode_name == item.first) mode = item.second;
    if (!mode) return luaL_error(lua, "modo de refinamento invalido");
    std::optional<std::vector<uint8_t>> wanted;
    if (*mode == CompareMode::Equal || *mode == CompareMode::NotEqual) {
        const char* value = luaL_checkstring(lua, 2);
        wanted = parse_value(state->scanner.type, value);
        if (!wanted) return luaL_error(lua, "valor invalido");
    }
    if (!state->scanner.refine(*mode, wanted)) return luaL_error(lua, "%s", state->scanner.last_error.c_str());
    lua_pushinteger(lua, static_cast<lua_Integer>(state->scanner.results.size()));
    return 1;
}

static int lua_results(lua_State* lua) {
    State* state = lua_state_context(lua);
    if (!state) return 0;
    state->scanner.refresh(state->scanner.results.size());
    lua_createtable(lua, static_cast<int>(state->scanner.results.size()), 0);
    for (size_t i = 0; i < state->scanner.results.size(); ++i) {
        const auto& result = state->scanner.results[i];
        lua_createtable(lua, 0, 2);
        lua_pushinteger(lua, static_cast<lua_Integer>(result.address));
        lua_setfield(lua, -2, "address");
        lua_pushstring(lua, format_value(state->scanner.type, result.current).c_str());
        lua_setfield(lua, -2, "value");
        lua_rawseti(lua, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

static int lua_patch(lua_State* lua) {
    State* state = lua_state_context(lua);
    const uintptr_t address = static_cast<uintptr_t>(luaL_checkinteger(lua, 1));
    const char* hex = luaL_checkstring(lua, 2);
    const char* label = luaL_optstring(lua, 3, "Lua patch");
    if (!state) return 0;
    auto replacement = parse_hex(hex);
    if (!replacement) return luaL_error(lua, "hex invalido");
    PatchEntry patch;
    patch.address = address;
    patch.label = label;
    patch.replacement = *replacement;
    patch.original.resize(replacement->size());
    if (!read_memory(state->pid, address, patch.original.data(), patch.original.size()) ||
        !write_memory(state->pid, address, replacement->data(), replacement->size())) {
        lua_pushnil(lua);
        lua_pushstring(lua, "falha ao criar/aplicar patch");
        return 2;
    }
    patch.enabled = true;
    state->patches.push_back(std::move(patch));
    lua_pushinteger(lua, static_cast<lua_Integer>(state->patches.size()));
    return 1;
}

static int lua_restore(lua_State* lua) {
    State* state = lua_state_context(lua);
    const int index = static_cast<int>(luaL_checkinteger(lua, 1));
    lua_pushboolean(lua, state && index > 0 && set_patch(*state, static_cast<size_t>(index - 1), false));
    return 1;
}

static int lua_freeze(lua_State* lua) {
    State* state = lua_state_context(lua);
    const uintptr_t address = static_cast<uintptr_t>(luaL_checkinteger(lua, 1));
    auto type = lua_value_type(lua, 2);
    const char* value = luaL_checkstring(lua, 3);
    const char* label = luaL_optstring(lua, 4, "Lua freeze");
    if (!state || !type) return luaL_error(lua, "tipo invalido");
    auto bytes = parse_value(*type, value);
    if (!bytes) return luaL_error(lua, "valor invalido");
    lua_pushinteger(lua, state->freezes.add(address, *type, std::move(*bytes), label));
    return 1;
}

static int lua_unfreeze(lua_State* lua) {
    State* state = lua_state_context(lua);
    if (state) state->freezes.remove(static_cast<int>(luaL_checkinteger(lua, 1)));
    return 0;
}

static void run_lua(State& state) {
    state.lua_output.clear();
    lua_State* lua = luaL_newstate();
    if (!lua) {
        state.lua_output.push_back("Falha ao criar estado Lua");
        return;
    }
    luaL_openlibs(lua);
    lua_pushlightuserdata(lua, &state);
    lua_setfield(lua, LUA_REGISTRYINDEX, "waydroid_modding_state");

    lua_pushcfunction(lua, lua_print);
    lua_setglobal(lua, "print");
    static const luaL_Reg functions[] = {
        {"module", lua_module}, {"read", lua_read}, {"write", lua_write},
        {"scan", lua_scan}, {"refine", lua_refine}, {"results", lua_results},
        {"patch", lua_patch}, {"restore", lua_restore},
        {"freeze", lua_freeze}, {"unfreeze", lua_unfreeze}, {nullptr, nullptr},
    };
    luaL_newlib(lua, functions);
    lua_setglobal(lua, "mod");
    if (luaL_loadbuffer(lua, state.lua_script, std::strlen(state.lua_script), "overlay_script") != LUA_OK ||
        lua_pcall(lua, 0, LUA_MULTRET, 0) != LUA_OK) {
        const char* error = lua_tostring(lua, -1);
        state.lua_output.push_back(std::string("ERRO: ") + (error ? error : "erro Lua desconhecido"));
    } else {
        state.lua_output.push_back("Script concluido.");
    }
    lua_close(lua);
}

static void draw_type_combo(State& state, const char* label) {
    static const char* labels[] = {
        "bool", "int8", "uint8", "int16", "uint16", "int32", "uint32",
        "int64", "uint64", "float", "double", "pointer",
    };
    ImGui::Combo(label, &state.type_index, labels, static_cast<int>(std::size(labels)));
}

static void draw_scanner(State& state) {
    draw_type_combo(state, "Tipo");
    ImGui::InputText("Valor", state.value, sizeof(state.value));
    ImGui::Checkbox("Alinhado ao tipo", &state.aligned);
    ImGui::SameLine();
    ImGui::Checkbox("Somente regioes gravaveis", &state.writable_only);
    ImGui::InputText("Inicio (0=todos)", state.range_start, sizeof(state.range_start), ImGuiInputTextFlags_CharsHexadecimal);
    ImGui::SameLine();
    ImGui::InputText("Fim (0=todos)", state.range_end, sizeof(state.range_end), ImGuiInputTextFlags_CharsHexadecimal);
    ImGui::InputInt("Limite de resultados", &state.max_results);
    state.max_results = std::clamp(state.max_results, 1, 500000);

    if (ImGui::Button("Nova busca")) {
        const auto type = selected_type(state);
        auto wanted = parse_value(type, state.value);
        const auto start = parse_address(state.range_start).value_or(0);
        const auto end = parse_address(state.range_end).value_or(0);
        state.scanner.pid = state.pid;
        state.scanner.type = type;
        if (!wanted) {
            state.emit("Scanner: valor invalido para " + std::string(type_name(type)));
        } else if (state.scanner.first_scan(*wanted, state.aligned, state.writable_only, start, end,
                                            static_cast<size_t>(state.max_results))) {
            state.selected_result = -1;
            state.emit("Scanner: " + std::to_string(state.scanner.results.size()) + " resultados" +
                       (state.scanner.truncated ? " (limite atingido)" : ""));
        } else {
            state.emit("Scanner: " + state.scanner.last_error);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Atualizar valores")) state.scanner.refresh();
    ImGui::SameLine();
    if (ImGui::Button("Limpar")) {
        state.scanner.results.clear();
        state.selected_result = -1;
    }

    static const char* comparisons[] = {"Igual", "Diferente", "Alterado", "Inalterado", "Aumentou", "Diminuiu"};
    ImGui::Combo("Filtro seguinte", &state.compare_index, comparisons, static_cast<int>(std::size(comparisons)));
    ImGui::SameLine();
    if (ImGui::Button("Refinar")) {
        const auto mode = static_cast<CompareMode>(state.compare_index);
        std::optional<std::vector<uint8_t>> wanted;
        if (mode == CompareMode::Equal || mode == CompareMode::NotEqual) wanted = parse_value(state.scanner.type, state.value);
        if (state.scanner.refine(mode, wanted)) {
            state.selected_result = -1;
            state.emit("Refinamento: " + std::to_string(state.scanner.results.size()) + " resultados restantes");
        } else {
            state.emit("Refinamento: " + state.scanner.last_error);
        }
    }

    ImGui::Text("Resultados: %zu", state.scanner.results.size());
    const float footer = 120.0f;
    ImGui::BeginChild("typed_results", ImVec2(0, -footer), true, ImGuiWindowFlags_HorizontalScrollbar);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(state.scanner.results.size()));
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const auto& item = state.scanner.results[static_cast<size_t>(i)];
            std::ostringstream label;
            label << "0x" << std::hex << item.address << " = " << format_value(state.scanner.type, item.current);
            if (ImGui::Selectable(label.str().c_str(), state.selected_result == i)) {
                state.selected_result = i;
                std::snprintf(state.write_value, sizeof(state.write_value), "%s",
                              format_value(state.scanner.type, item.current).c_str());
            }
        }
    }
    ImGui::EndChild();

    ImGui::InputText("Novo valor", state.write_value, sizeof(state.write_value));
    const bool valid_selection = state.selected_result >= 0 &&
        state.selected_result < static_cast<int>(state.scanner.results.size());
    ImGui::BeginDisabled(!valid_selection);
    if (ImGui::Button("Escrever selecionado") && valid_selection) {
        auto bytes = parse_value(state.scanner.type, state.write_value);
        auto& item = state.scanner.results[static_cast<size_t>(state.selected_result)];
        if (bytes && write_memory(state.pid, item.address, bytes->data(), bytes->size())) {
            item.previous = item.current;
            item.current = *bytes;
            state.emit("Editor tipado: escrita concluida");
        } else state.emit("Editor tipado: falha na escrita");
    }
    ImGui::SameLine();
    if (ImGui::Button("Freeze selecionado") && valid_selection) {
        auto bytes = parse_value(state.scanner.type, state.write_value);
        const auto& item = state.scanner.results[static_cast<size_t>(state.selected_result)];
        if (bytes) {
            state.freezes.add(item.address, state.scanner.type, std::move(*bytes), "Scanner");
            state.emit("Freeze adicionado");
        }
    }
    ImGui::EndDisabled();
}

static void draw_freezes(State& state) {
    auto entries = state.freezes.snapshot();
    ImGui::TextWrapped("Freeze reaplica o valor a cada 80 ms enquanto estiver ativo.");
    if (ImGui::Button("Remover todos")) state.freezes.clear();
    ImGui::Separator();
    for (const auto& item : entries) {
        ImGui::PushID(item.id);
        bool enabled = item.enabled;
        if (ImGui::Checkbox("##enabled", &enabled)) state.freezes.set_enabled(item.id, enabled);
        ImGui::SameLine();
        ImGui::Text("#%d 0x%lx %s = %s (%s)", item.id, item.address, type_name(item.type),
                    format_value(item.type, item.value).c_str(), item.label.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Remover")) state.freezes.remove(item.id);
        ImGui::PopID();
    }
}

static void draw_patches(State& state) {
    if (state.maps.empty() && state.pid > 0) state.refresh_maps();
    ImGui::InputText("Nome", state.patch_label, sizeof(state.patch_label));
    ImGui::InputText("Modulo (vazio=absoluto)", state.patch_module, sizeof(state.patch_module));
    ImGui::InputText("Offset", state.patch_offset, sizeof(state.patch_offset));
    ImGui::InputText("Endereco absoluto", state.patch_address, sizeof(state.patch_address));
    ImGui::InputText("Bytes hex", state.patch_hex, sizeof(state.patch_hex));
    static const char* archs[] = {"x86_64", "arm64-v8a", "armeabi-v7a (ARM mode)"};
    ImGui::Combo("ABI do alvo", &state.patch_arch, archs, static_cast<int>(std::size(archs)));
    if (ImGui::Button("Template NOP")) {
        const auto bytes = patch_template(state.patch_arch, 0);
        std::snprintf(state.patch_hex, sizeof(state.patch_hex), "%s", bytes_to_hex(bytes).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("RET")) {
        const auto bytes = patch_template(state.patch_arch, 1);
        std::snprintf(state.patch_hex, sizeof(state.patch_hex), "%s", bytes_to_hex(bytes).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("return false")) {
        const auto bytes = patch_template(state.patch_arch, 2);
        std::snprintf(state.patch_hex, sizeof(state.patch_hex), "%s", bytes_to_hex(bytes).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("return true")) {
        const auto bytes = patch_template(state.patch_arch, 3);
        std::snprintf(state.patch_hex, sizeof(state.patch_hex), "%s", bytes_to_hex(bytes).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("return valor tipado")) {
        auto bytes = return_value_patch(state.patch_arch, selected_type(state), state.value);
        if (bytes) {
            std::snprintf(state.patch_hex, sizeof(state.patch_hex), "%s", bytes_to_hex(*bytes).c_str());
        } else {
            state.emit("Patch: esse retorno tipado nao e suportado para a ABI escolhida");
        }
    }
    ImGui::TextDisabled("'return valor tipado' usa o Tipo/Valor atual da aba Typed Scanner.");

    if (ImGui::Button("Criar e aplicar patch")) {
        state.refresh_maps();
        auto address = resolve_patch_address(state, state.patch_module, state.patch_offset, state.patch_address);
        auto replacement = parse_hex(state.patch_hex);
        if (!address || !replacement || replacement->empty()) {
            state.emit("Patch: endereco/modulo/bytes invalidos");
        } else {
            PatchEntry patch;
            patch.label = state.patch_label;
            patch.module = state.patch_module;
            patch.offset = parse_address(state.patch_offset).value_or(0);
            patch.address = *address;
            patch.replacement = *replacement;
            patch.original.resize(replacement->size());
            if (!read_memory(state.pid, patch.address, patch.original.data(), patch.original.size())) {
                state.emit("Patch: nao foi possivel criar o backup original");
            } else if (!write_memory(state.pid, patch.address, patch.replacement.data(), patch.replacement.size())) {
                state.emit("Patch: backup criado, mas a escrita falhou");
            } else {
                patch.enabled = true;
                state.patches.push_back(std::move(patch));
                state.selected_patch = static_cast<int>(state.patches.size()) - 1;
                state.emit("Patch aplicado com backup automatico");
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Salvar perfil")) state.emit(save_patches(state) ? "Perfil de patches salvo" : "Falha ao salvar perfil");
    ImGui::SameLine();
    if (ImGui::Button("Carregar perfil")) state.emit(load_patches(state) ? "Perfil de patches carregado" : "Perfil nao encontrado/invalido");

    ImGui::BeginChild("patch_list", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    for (size_t i = 0; i < state.patches.size(); ++i) {
        auto& patch = state.patches[i];
        ImGui::PushID(static_cast<int>(i));
        bool enabled = patch.enabled;
        if (ImGui::Checkbox("##patch_enabled", &enabled)) {
            if (!set_patch(state, i, enabled)) state.emit("Patch: falha ao alternar " + patch.label);
        }
        ImGui::SameLine();
        ImGui::Text("%s | 0x%lx | %s -> %s", patch.label.c_str(), patch.address,
                    bytes_to_hex(patch.original).c_str(), bytes_to_hex(patch.replacement).c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Excluir")) {
            if (patch.enabled) set_patch(state, i, false);
            state.patches.erase(state.patches.begin() + static_cast<long>(i));
            ImGui::PopID();
            break;
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
}

static void draw_modules(State& state) {
    if (ImGui::Button("Atualizar mapas")) state.refresh_maps();
    ImGui::SameLine();
    ImGui::Text("%zu modulos", state.modules.size());
    ImGui::BeginChild("module_list", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    for (const auto& module : state.modules) {
        std::ostringstream label;
        label << "0x" << std::hex << module.start << "-0x" << module.end << " " << module.perms << " " << module.path;
        if (ImGui::Selectable(label.str().c_str())) {
            const auto name = fs::path(module.path).filename().string();
            std::snprintf(state.patch_module, sizeof(state.patch_module), "%s", name.c_str());
            std::snprintf(state.disasm_address, sizeof(state.disasm_address), "0x%lx", module.start);
            ImGui::SetClipboardText(label.str().c_str());
        }
    }
    ImGui::EndChild();
}

static void draw_disassembler(State& state) {
    ImGui::InputText("Endereco", state.disasm_address, sizeof(state.disasm_address));
    ImGui::InputInt("Bytes", &state.disasm_size);
    state.disasm_size = std::clamp(state.disasm_size, 1, 4096);
    static const char* archs[] = {"x86_64", "ARM64", "ARM32"};
    ImGui::Combo("Arquitetura", &state.disasm_arch, archs, static_cast<int>(std::size(archs)));
    if (ImGui::Button("Disassemblar")) {
        state.emit(disassemble(state) ? "Disassembly concluido" : "Falha no disassembly");
    }
    ImGui::SameLine();
    if (ImGui::Button("Copiar")) ImGui::SetClipboardText(state.disassembly.c_str());
    ImGui::BeginChild("disassembly", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::TextUnformatted(state.disassembly.c_str());
    ImGui::EndChild();
}

static void draw_runtime_address_button(State& state, const char* label, uintptr_t address) {
    ImGui::PushID(label);
    ImGui::Text("%s: 0x%lx", label, address);
    ImGui::SameLine();
    if (ImGui::SmallButton("Disasm")) {
        std::snprintf(state.disasm_address, sizeof(state.disasm_address), "0x%lx", address);
        state.disasm_arch = 0;
        state.emit(std::string("Unity Explorer: ") + label + " enviado ao Disassembler");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Copiar")) {
        char value[32];
        std::snprintf(value, sizeof(value), "0x%lx", address);
        ImGui::SetClipboardText(value);
    }
    ImGui::PopID();
}

static void draw_critical_ops_metadata_picker(State& state) {
    ImGui::TextUnformatted("global-metadata.dat extraido do APK");
    const float row_width = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(std::max(240.0f, row_width - 180.0f));
    if (ImGui::InputText("##critical_ops_metadata_path",
                         state.critical_ops_metadata_path,
                         sizeof(state.critical_ops_metadata_path))) {
        state.critical_ops_metadata_file = CriticalOpsMetadataFileInfo{};
    }
    ImGui::SameLine();
    if (ImGui::Button("Selecionar arquivo...")) {
        const fs::path current(state.critical_ops_metadata_path);
        const fs::path directory = current.has_parent_path()
            ? current.parent_path() : fs::path(state.critical_ops_browser_directory);
        std::snprintf(state.critical_ops_browser_directory,
                      sizeof(state.critical_ops_browser_directory), "%s",
                      directory.string().c_str());
        ImGui::OpenPopup("Selecionar global-metadata.dat");
    }
    if (ImGui::Button("Analisar metadata")) {
        const bool valid = analyze_critical_ops_metadata_file(state);
        state.emit("Critical Ops metadata: " + state.critical_ops_metadata_file.status);
        if (!valid) state.critical_ops_dump.status = state.critical_ops_metadata_file.status;
    }

    ImGui::SetNextWindowSize(ImVec2(760, 520), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Selecionar global-metadata.dat", nullptr,
                               ImGuiWindowFlags_NoCollapse)) {
        ImGui::InputText("Diretorio", state.critical_ops_browser_directory,
                         sizeof(state.critical_ops_browser_directory));
        if (ImGui::Button("Subir")) {
            const fs::path parent = fs::path(state.critical_ops_browser_directory).parent_path();
            if (!parent.empty()) {
                std::snprintf(state.critical_ops_browser_directory,
                              sizeof(state.critical_ops_browser_directory), "%s",
                              parent.string().c_str());
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Fechar")) ImGui::CloseCurrentPopup();
        ImGui::Separator();

        std::vector<fs::directory_entry> directories;
        std::vector<fs::directory_entry> files;
        std::error_code error;
        fs::directory_iterator iterator(state.critical_ops_browser_directory, error);
        const fs::directory_iterator end;
        while (!error && iterator != end) {
            const auto entry = *iterator;
            if (entry.is_directory(error)) directories.push_back(entry);
            else if (!error && entry.is_regular_file(error) &&
                     (entry.path().extension() == ".dat" ||
                      entry.path().filename() == "global-metadata.dat")) {
                files.push_back(entry);
            }
            iterator.increment(error);
        }
        auto by_name = [](const fs::directory_entry& left,
                          const fs::directory_entry& right) {
            return left.path().filename().string() < right.path().filename().string();
        };
        std::sort(directories.begin(), directories.end(), by_name);
        std::sort(files.begin(), files.end(), by_name);

        if (error) ImGui::TextWrapped("Falha lendo diretorio: %s", error.message().c_str());
        ImGui::BeginChild("critical_ops_metadata_files", ImVec2(0, 0), true);
        bool directory_changed = false;
        for (const auto& entry : directories) {
            const std::string label = "[DIR] " + entry.path().filename().string();
            if (ImGui::Selectable(label.c_str())) {
                std::snprintf(state.critical_ops_browser_directory,
                              sizeof(state.critical_ops_browser_directory), "%s",
                              entry.path().string().c_str());
                directory_changed = true;
                break;
            }
        }
        for (const auto& entry : files) {
            if (directory_changed) break;
            std::error_code size_error;
            const uintmax_t size = entry.file_size(size_error);
            std::ostringstream label;
            label << entry.path().filename().string();
            if (!size_error) label << "  (" << size << " bytes)";
            if (ImGui::Selectable(label.str().c_str())) {
                std::snprintf(state.critical_ops_metadata_path,
                              sizeof(state.critical_ops_metadata_path), "%s",
                              entry.path().string().c_str());
                analyze_critical_ops_metadata_file(state);
                ImGui::CloseCurrentPopup();
                break;
            }
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }

    const auto& metadata = state.critical_ops_metadata_file;
    ImGui::TextWrapped("Analise: %s", metadata.status.c_str());
    if (metadata.valid_layout) {
        ImGui::Text("Tamanho: %zu | magic: 0x%08X | versao original: 0x%08X | saida: %u",
                    metadata.file_size, metadata.raw_magic,
                    metadata.raw_version, metadata.output_version);
        if (!metadata.sha256.empty()) {
            ImGui::TextWrapped("SHA-256 metadata original: %s", metadata.sha256.c_str());
        }
    }
}

static void draw_critical_ops_dump(State& state) {
    ImGui::TextWrapped(
        "Perfil x86_64 para %s. Informe il2cpp_init no formato escolhido ao lado. O app ja "
        "executou a funcao; esta rotina nao chama a inicializacao novamente. O endereco "
        "resolvido precisa coincidir com o slot usado por call [rax].",
        kCriticalOpsPackage);
    ImGui::SeparatorText("Entrada il2cpp_init");
    ImGui::TextUnformatted("il2cpp_init");
    const float input_row_width = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(std::max(180.0f, input_row_width * 0.58f));
    const bool init_value_changed = ImGui::InputText(
        "##critical_ops_init_value", state.critical_ops_init.value,
        sizeof(state.critical_ops_init.value));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(150.0f, input_row_width * 0.38f));
    bool init_kind_changed = false;
    if (ImGui::BeginCombo("##critical_ops_init_kind",
                          critical_ops_init_kind_name(state.critical_ops_init.kind))) {
        for (int kind = 0; kind <= static_cast<int>(CriticalOpsInitKind::BytesHex); ++kind) {
            const bool selected = state.critical_ops_init.kind == kind;
            if (ImGui::Selectable(critical_ops_init_kind_name(kind), selected)) {
                state.critical_ops_init.kind = kind;
                init_kind_changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (init_value_changed || init_kind_changed) {
        state.critical_ops_init.resolved_rva = 0;
        state.critical_ops_init.resolved_address = 0;
        state.critical_ops_init.status = "Entrada alterada; valide novamente";
    }
    switch (static_cast<CriticalOpsInitKind>(state.critical_ops_init.kind)) {
        case CriticalOpsInitKind::RvaHex:
            ImGui::TextDisabled("Exemplo: 0x13481CA");
            break;
        case CriticalOpsInitKind::RvaDecimal:
            ImGui::TextDisabled("Exemplo: 20218314");
            break;
        case CriticalOpsInitKind::RuntimeAddressHex:
            ImGui::TextDisabled("Endereco absoluto depois do ASLR, em hexadecimal");
            break;
        case CriticalOpsInitKind::FileOffsetHex:
            ImGui::TextDisabled("Exemplo: 0x13441CA; convertido pelo PT_LOAD do ELF");
            break;
        case CriticalOpsInitKind::SymbolString:
            ImGui::TextDisabled("Exemplo: %s", kExpectedIl2CppInitSymbol);
            break;
        case CriticalOpsInitKind::BytesHex:
            ImGui::TextDisabled("Exemplo: 53 48 89 FB 48 8D 35 B1 BD 50 FF BF 06 00 00 00");
            break;
    }
    ImGui::TextWrapped("Entrada: %s", state.critical_ops_init.status.c_str());

    ImGui::SeparatorText("Perfil conhecido");
    ImGui::Text("Runtime::Init RVA:     0x%lx", kRuntimeInitRva);
    ImGui::Text("Unity init RVA:        0x%lx", kUnityInitRva);
    ImGui::Text("call [rax] RVA:        0x%lx", kUnityCallsiteRva);
    ImGui::Text("slot resolvido RVA:    0x%lx", kFunctionSlotRva);

    if (ImGui::Button("Validar build + runtime")) {
        refresh_unity_runtime(state, true);
        const bool input_ok = resolve_critical_ops_init(state);
        const bool profile_ok = input_ok && critical_ops_profile_matches(
            state.unity_runtime, state.critical_ops_init.resolved_address);
        state.emit("Critical Ops Dump: " +
            (profile_ok ? state.critical_ops_init.status
                        : input_ok ? "entrada resolvida, mas nao coincide com o slot runtime"
                                   : state.critical_ops_init.status));
    }
    ImGui::SameLine();
    const bool profile_matches = critical_ops_profile_matches(
        state.unity_runtime, state.critical_ops_init.resolved_address);
    ImGui::TextColored(profile_matches ? ImVec4(0.3f, 1.0f, 0.45f, 1.0f)
                                       : ImVec4(1.0f, 0.72f, 0.2f, 1.0f),
                       "%s", profile_matches ? "PERFIL CONFERE" : "NAO VALIDADO");
    ImGui::TextWrapped("Runtime: %s", state.unity_runtime.status.c_str());
    if (state.unity_runtime.il2cpp_base || state.unity_runtime.unity_base) {
        ImGui::Text("libil2cpp base: 0x%lx | libunity base: 0x%lx",
                    state.unity_runtime.il2cpp_base, state.unity_runtime.unity_base);
        ImGui::Text("il2cpp_init resolvido: 0x%lx | RVA: 0x%lx | slot: 0x%lx",
                    state.critical_ops_init.resolved_address,
                    state.critical_ops_init.resolved_rva,
                    state.unity_runtime.slot_value);
        ImGui::Text("call site: %s | slot: %s",
                    state.unity_runtime.callsite_is_call_rax ? "call [rax]" : "mismatch",
                    state.critical_ops_init.resolved_address &&
                        state.unity_runtime.slot_value == state.critical_ops_init.resolved_address
                        ? "match" : "mismatch");
    }
    if (!state.unity_runtime.il2cpp_sha256.empty()) {
        ImGui::TextWrapped("libil2cpp SHA-256: %s", state.unity_runtime.il2cpp_sha256.c_str());
        ImGui::TextWrapped("libunity SHA-256: %s", state.unity_runtime.unity_sha256.c_str());
    }

    ImGui::SeparatorText("Metadata extraido do APK");
    draw_critical_ops_metadata_picker(state);

    ImGui::SeparatorText("Extracao runtime");
    ImGui::InputText("Diretorio de saida", state.critical_ops_output,
                     sizeof(state.critical_ops_output));
    if (ImGui::Button("Bypass metadata selecionado + dump libil2cpp runtime")) {
        const bool completed = run_critical_ops_dump(state);
        state.emit(std::string("Critical Ops Dump: ") +
                   (completed ? "concluido: " + state.critical_ops_dump.output_directory
                              : state.critical_ops_dump.status));
    }
    ImGui::TextWrapped("Estado: %s", state.critical_ops_dump.status.c_str());
    if (state.critical_ops_dump.metadata_pointer_primary ||
        state.critical_ops_dump.metadata_pointer_mirror) {
        ImGui::Text("MetadataCache ptr: 0x%lx | espelho: 0x%lx",
                    state.critical_ops_dump.metadata_pointer_primary,
                    state.critical_ops_dump.metadata_pointer_mirror);
        if (!state.critical_ops_dump.metadata_header_preview.empty()) {
            ImGui::TextWrapped("Header runtime[0..31]: %s",
                               state.critical_ops_dump.metadata_header_preview.c_str());
        }
    }
    if (state.critical_ops_dump.metadata_size) {
        ImGui::Text("metadata versao: %u | tamanho: %zu bytes",
                    state.critical_ops_dump.metadata_version,
                    state.critical_ops_dump.metadata_size);
        ImGui::TextWrapped("Fonte metadata: %s",
                           state.critical_ops_dump.metadata_source.c_str());
        ImGui::Text("libil2cpp runtime: %zu bytes", state.critical_ops_dump.il2cpp_dump_size);
    }
    if (!state.critical_ops_dump.output_directory.empty()) {
        ImGui::TextWrapped("Saida: %s", state.critical_ops_dump.output_directory.c_str());
    }
    ImGui::TextWrapped(
        "Arquivos publicados somente quando todos concluem: global-metadata.dat, "
        "libil2cpp-runtime.so e dump-info.txt. Esta subtab nao promete gerar dump.cs.");
}

static void draw_unity_explorer(State& state) {
    if (state.pid > 0 && state.unity_runtime.status == "Nao verificado") refresh_unity_runtime(state, false);
    if (ImGui::CollapsingHeader("Perfil runtime validado", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextWrapped("Perfil x86_64: il2cpp_init RVA 0x%lx, Runtime::Init RVA 0x%lx, call site libunity RVA 0x%lx.",
                           kIl2CppInitRva, kRuntimeInitRva, kUnityCallsiteRva);
        if (ImGui::Button("Atualizar enderecos")) {
            refresh_unity_runtime(state, false);
            state.emit("Unity Explorer: " + state.unity_runtime.status);
        }
        ImGui::SameLine();
        if (ImGui::Button("Validar SHA-256 + cadeia")) {
            refresh_unity_runtime(state, true);
            state.emit("Unity Explorer: " + state.unity_runtime.status);
        }

        const auto& runtime = state.unity_runtime;
        const bool validated = runtime.callsite_is_call_rax && runtime.slot_matches_init &&
            (runtime.il2cpp_sha256.empty() || runtime.il2cpp_sha256 == kExpectedIl2CppSha256) &&
            (runtime.unity_sha256.empty() || runtime.unity_sha256 == kExpectedUnitySha256);
        ImGui::TextColored(validated ? ImVec4(0.3f, 1.0f, 0.45f, 1.0f) : ImVec4(1.0f, 0.72f, 0.2f, 1.0f),
                           "%s", runtime.status.c_str());
        if (runtime.il2cpp_base && runtime.unity_base) {
            ImGui::SeparatorText("Bases ASLR e cadeia");
            ImGui::Text("libil2cpp base: 0x%lx", runtime.il2cpp_base);
            ImGui::Text("libunity base:   0x%lx", runtime.unity_base);
            draw_runtime_address_button(state, "il2cpp_init", runtime.il2cpp_init);
            draw_runtime_address_button(state, "Runtime::Init", runtime.runtime_init);
            draw_runtime_address_button(state, "Unity init", runtime.unity_init);
            draw_runtime_address_button(state, "call [rax]", runtime.unity_callsite);
            ImGui::Text("resolver nome: 0x%lx | resolver call: 0x%lx | store: 0x%lx",
                        runtime.resolver_name, runtime.resolver_call, runtime.resolver_store);
            ImGui::Text("slot libunity+0x%lx: 0x%lx %s", kFunctionSlotRva, runtime.slot_value,
                        runtime.slot_matches_init ? "(MATCH)" : "(diferente/nao inicializado)");
            ImGui::Text("call site bytes: %s %s", bytes_to_hex(runtime.callsite_bytes).c_str(),
                        runtime.callsite_is_call_rax ? "(call [rax])" : "(nao validado)");
            if (!runtime.resolver_string.empty()) ImGui::Text("string no resolver: %s", runtime.resolver_string.c_str());
        }
        if (!runtime.il2cpp_sha256.empty() || !runtime.unity_sha256.empty()) {
            ImGui::SeparatorText("Hashes dos ELF mapeados");
            ImGui::TextWrapped("libil2cpp: %s %s", runtime.il2cpp_sha256.c_str(),
                               runtime.il2cpp_sha256 == kExpectedIl2CppSha256 ? "(MATCH)" : "(MISMATCH)");
            ImGui::TextWrapped("libunity:  %s %s", runtime.unity_sha256.c_str(),
                               runtime.unity_sha256 == kExpectedUnitySha256 ? "(MATCH)" : "(MISMATCH)");
        }
    }

    ImGui::SeparatorText("Catalogo de classes");
    ImGui::InputText("dump.cs##unity", state.dump_path, sizeof(state.dump_path));
    if (ImGui::Button("Carregar dump.cs##unity")) {
        if (load_catalog(state, state.dump_path)) {
            rebuild_unity_classes(state);
            state.emit("Unity Explorer: " + state.catalog_status);
        } else {
            state.emit("Unity Explorer: " + state.catalog_status);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Mais recente##unity")) {
        auto path = newest_dump_cs();
        if (path && load_catalog(state, *path)) {
            rebuild_unity_classes(state);
            state.emit("Unity Explorer: " + state.catalog_status);
        } else {
            state.emit("Unity Explorer: o dump.cs mais recente esta ausente, vazio ou invalido");
        }
    }
    ImGui::InputText("Filtro de classe", state.unity_query, sizeof(state.unity_query));
    bool filters_changed = false;
    filters_changed |= ImGui::Checkbox("Unity/UnityEngine", &state.unity_namespaces);
    ImGui::SameLine(); filters_changed |= ImGui::Checkbox("System", &state.system_namespaces);
    ImGui::SameLine(); filters_changed |= ImGui::Checkbox("Outros namespaces", &state.unity_include_other);
    ImGui::SameLine();
    if (ImGui::Button("Pesquisar classes") || filters_changed) rebuild_unity_classes(state);
    ImGui::Text("%zu classes visiveis | %s", state.unity_classes.size(), state.catalog_status.c_str());

    const float available_width = ImGui::GetContentRegionAvail().x;
    ImGui::BeginChild("unity_class_tree", ImVec2(available_width * 0.42f, 0), true,
                      ImGuiWindowFlags_HorizontalScrollbar);
    std::map<std::string, std::vector<size_t>> by_namespace;
    for (const size_t index : state.unity_classes) {
        by_namespace[state.catalog[index].namespc].push_back(index);
    }
    for (const auto& [namespc, classes] : by_namespace) {
        const std::string namespace_label = namespc.empty() ? "<global>" : namespc;
        if (!ImGui::TreeNode(namespace_label.c_str())) continue;
        for (const size_t index : classes) {
            const auto& entry = state.catalog[index];
            ImGui::PushID(static_cast<int>(index));
            if (ImGui::Selectable(entry.class_name.c_str(), state.unity_selected_class == static_cast<int>(index))) {
                state.unity_selected_class = static_cast<int>(index);
            }
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("unity_class_details", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    if (state.unity_selected_class < 0 || state.unity_selected_class >= static_cast<int>(state.catalog.size())) {
        ImGui::TextDisabled("Selecione uma classe para listar campos e metodos.");
    } else {
        const auto& selected = state.catalog[static_cast<size_t>(state.unity_selected_class)];
        ImGui::Text("%s.%s", selected.namespc.c_str(), selected.class_name.c_str());
        ImGui::TextWrapped("%s", selected.signature.c_str());
        ImGui::SeparatorText("Campos");
        bool found_fields = false;
        for (size_t i = 0; i < state.catalog.size(); ++i) {
            const auto& entry = state.catalog[i];
            if (entry.kind != CatalogKind::Field || entry.namespc != selected.namespc ||
                entry.class_name != selected.class_name) continue;
            found_fields = true;
            ImGui::PushID(static_cast<int>(i));
            std::ostringstream field_label;
            field_label << entry.signature;
            if (entry.has_offset) field_label << " | object+0x" << std::hex << entry.offset;
            ImGui::TextWrapped("%s", field_label.str().c_str());
            ImGui::PopID();
        }
        if (!found_fields) ImGui::TextDisabled("Nenhum campo no catalogo.");
        ImGui::SeparatorText("Metodos");
        bool found_methods = false;
        for (size_t i = 0; i < state.catalog.size(); ++i) {
            const auto& entry = state.catalog[i];
            if (entry.kind != CatalogKind::Method || entry.namespc != selected.namespc ||
                entry.class_name != selected.class_name) continue;
            found_methods = true;
            ImGui::PushID(static_cast<int>(i));
            ImGui::TextWrapped("%s", entry.signature.c_str());
            if (entry.has_offset) {
                const uintptr_t runtime_address = state.unity_runtime.il2cpp_base ?
                    state.unity_runtime.il2cpp_base + entry.offset : 0;
                if (runtime_address) ImGui::Text("RVA 0x%lx | runtime 0x%lx", entry.offset, runtime_address);
                else ImGui::Text("RVA 0x%lx | runtime indisponivel", entry.offset);
                if (ImGui::SmallButton("Enviar ao Patcher")) send_method_to_patcher(state, entry);
                ImGui::SameLine();
                if (ImGui::SmallButton("Disassemblar") && runtime_address) {
                    std::snprintf(state.disasm_address, sizeof(state.disasm_address), "0x%lx", runtime_address);
                    state.disasm_arch = 0;
                    state.emit("Unity Explorer: metodo enviado ao Disassembler");
                }
            } else {
                ImGui::TextDisabled("Metodo sem Offset no dump.cs");
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (!found_methods) ImGui::TextDisabled("Nenhum metodo no catalogo.");
    }
    ImGui::EndChild();
}

static void draw_catalog(State& state) {
    ImGui::InputText("dump.cs", state.dump_path, sizeof(state.dump_path));
    if (ImGui::Button("Carregar")) {
        state.emit(load_catalog(state, state.dump_path) ? state.catalog_status : "By Name: " + state.catalog_status);
    }
    ImGui::SameLine();
    if (ImGui::Button("Usar dump.cs mais recente")) {
        auto path = newest_dump_cs();
        if (path && load_catalog(state, *path)) state.emit(state.catalog_status);
        else state.emit("By Name: nenhum dump.cs valido encontrado em /home/gullin/cops");
    }
    ImGui::InputText("Nome/padrao (* e ?)", state.catalog_query, sizeof(state.catalog_query));
    ImGui::Checkbox("Classes", &state.catalog_classes);
    ImGui::SameLine(); ImGui::Checkbox("Metodos", &state.catalog_methods);
    ImGui::SameLine(); ImGui::Checkbox("Campos", &state.catalog_fields);
    ImGui::SameLine(); ImGui::Checkbox("Case sensitive", &state.catalog_case_sensitive);
    if (ImGui::Button("Buscar por nome")) search_catalog(state);
    ImGui::SameLine();
    ImGui::TextUnformatted(state.catalog_status.c_str());
    ImGui::TextDisabled("Selecionar um metodo copia seu Offset para a aba Patches (libil2cpp.so + offset). Campos exibem offset no objeto, nao endereco absoluto.");
    ImGui::BeginChild("catalog_results", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(state.catalog_results.size()));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const auto& entry = state.catalog[state.catalog_results[static_cast<size_t>(row)]];
            const char* kind = entry.kind == CatalogKind::Class ? "CLASS" :
                               entry.kind == CatalogKind::Method ? "METHOD" : "FIELD";
            std::ostringstream label;
            label << '[' << kind << "] " << entry.namespc << '.' << entry.class_name;
            if (entry.kind != CatalogKind::Class) label << " :: " << entry.signature;
            if (entry.has_offset) label << " | offset 0x" << std::hex << entry.offset;
            if (ImGui::Selectable(label.str().c_str()) && entry.kind == CatalogKind::Method && entry.has_offset) {
                send_method_to_patcher(state, entry);
            }
        }
    }
    ImGui::EndChild();
}

static void draw_lua(State& state) {
    ImGui::TextWrapped("API: mod.module, mod.read, mod.write, mod.scan, mod.refine, mod.results, mod.patch, mod.restore, mod.freeze e mod.unfreeze.");
    if (ImGui::Button("Executar script")) run_lua(state);
    ImGui::SameLine();
    if (ImGui::Button("Limpar saida")) state.lua_output.clear();
    ImGui::InputTextMultiline("##lua_script", state.lua_script, sizeof(state.lua_script), ImVec2(-1, 260),
                              ImGuiInputTextFlags_AllowTabInput);
    ImGui::BeginChild("lua_output", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
    for (const auto& line : state.lua_output) ImGui::TextUnformatted(line.c_str());
    ImGui::EndChild();
}

} // namespace

void draw(int target_pid, const std::string& package_name, const LogCallback& log) {
    if (!g_state) g_state = std::make_unique<State>();
    State& state = *g_state;
    state.log = log;
    if (state.pid != target_pid) {
        if (state.pid > 0) {
            for (size_t i = 0; i < state.patches.size(); ++i) {
                if (state.patches[i].enabled) set_patch(state, i, false);
            }
        }
        state.freezes.clear();
        state.patches.clear();
        state.pid = target_pid;
        state.scanner.pid = target_pid;
        state.freezes.set_pid(target_pid);
        state.maps.clear();
        state.modules.clear();
        state.unity_runtime = UnityRuntimeInfo{};
        state.critical_ops_init.resolved_rva = 0;
        state.critical_ops_init.resolved_address = 0;
        state.critical_ops_init.status = "PID alterado; valide novamente";
        state.critical_ops_dump = CriticalOpsDumpInfo{};
        state.scanner.results.clear();
        state.selected_result = -1;
    }
    state.package = package_name;

    ImGui::Text("PID externo: %d | Package: %s", state.pid, state.package.c_str());
    if (state.pid <= 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f), "Anexe um PID na aba Alvo antes de usar estas funcoes.");
    }
    if (ImGui::BeginTabBar("modding_tabs")) {
        if (ImGui::BeginTabItem("Typed Scanner")) { draw_scanner(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Freeze")) { draw_freezes(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Patches")) { draw_patches(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Modulos")) { draw_modules(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Disassembler")) { draw_disassembler(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Critical ops Dump")) { draw_critical_ops_dump(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Unity Classes")) { draw_unity_explorer(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("IL2CPP By Name")) { draw_catalog(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Lua")) { draw_lua(state); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
}

void shutdown() {
    if (g_state) {
        for (size_t i = 0; i < g_state->patches.size(); ++i) {
            if (g_state->patches[i].enabled) set_patch(*g_state, i, false);
        }
        g_state->freezes.stop();
        g_state.reset();
    }
}

bool unity_runtime_report(int target_pid, std::string& report) {
    State state;
    state.pid = target_pid;
    state.scanner.pid = target_pid;
    state.freezes.set_pid(target_pid);
    refresh_unity_runtime(state, true);
    const auto& runtime = state.unity_runtime;
    std::ostringstream out;
    out << runtime.status << '\n'
        << "libil2cpp base: 0x" << std::hex << runtime.il2cpp_base << '\n'
        << "libunity base:  0x" << runtime.unity_base << '\n'
        << "il2cpp_init:    0x" << runtime.il2cpp_init << '\n'
        << "Runtime::Init:  0x" << runtime.runtime_init << '\n'
        << "Unity init:     0x" << runtime.unity_init << '\n'
        << "call [rax]:     0x" << runtime.unity_callsite << " bytes="
        << bytes_to_hex(runtime.callsite_bytes) << '\n'
        << "function slot:  0x" << runtime.function_slot << " -> 0x" << runtime.slot_value << '\n'
        << std::dec
        << "libil2cpp sha256: " << runtime.il2cpp_sha256 << '\n'
        << "libunity sha256:  " << runtime.unity_sha256 << '\n';
    const bool ok = runtime.il2cpp_sha256 == kExpectedIl2CppSha256 &&
                    runtime.unity_sha256 == kExpectedUnitySha256 &&
                    runtime.callsite_is_call_rax && runtime.slot_matches_init;
    out << "profile_match: " << (ok ? "YES" : "NO") << '\n';
    report = out.str();
    state.freezes.stop();
    return ok;
}

bool self_test(std::string& report) {
    std::ostringstream out;
    bool ok = true;
    auto check = [&](bool condition, const char* name) {
        out << (condition ? "PASS" : "FAIL") << "  " << name << '\n';
        ok = ok && condition;
    };

    const std::pair<ValueType, const char*> values[] = {
        {ValueType::Bool, "true"}, {ValueType::I8, "-12"}, {ValueType::U8, "240"},
        {ValueType::I16, "-1234"}, {ValueType::U16, "54321"}, {ValueType::I32, "-1234567"},
        {ValueType::U32, "3456789012"}, {ValueType::I64, "-1234567890123"},
        {ValueType::U64, "123456789012345"}, {ValueType::F32, "12.5"},
        {ValueType::F64, "-99.125"}, {ValueType::Pointer, "0x12345678"},
    };
    bool conversions = true;
    for (const auto& [type, text] : values) {
        auto bytes = parse_value(type, text);
        conversions = conversions && bytes && bytes->size() == type_size(type) && !format_value(type, *bytes).empty();
    }
    check(conversions, "conversao de todos os tipos");
    check(parse_hex("00 7f A5 ff").value_or(std::vector<uint8_t>{}).size() == 4,
          "parser hexadecimal");
    const std::vector<Region> synthetic_maps = {
        {0x5000, 0x6000, 0x1000, "r-xp", "/data/libunity.so"},
    };
    check(module_base(synthetic_maps, "libunity.so").value_or(0) == 0x4000,
          "load bias ELF com file offset");
    const fs::path load_bias_fixture = fs::temp_directory_path() /
        ("libunity-fixture-" + std::to_string(getpid()) + ".so");
    {
        Elf64_Ehdr header{};
        std::memcpy(header.e_ident, ELFMAG, SELFMAG);
        header.e_ident[EI_CLASS] = ELFCLASS64;
        header.e_phoff = sizeof(Elf64_Ehdr);
        header.e_phentsize = sizeof(Elf64_Phdr);
        header.e_phnum = 1;
        Elf64_Phdr segment{};
        segment.p_type = PT_LOAD;
        segment.p_flags = PF_R | PF_X;
        segment.p_offset = 0x59e930;
        segment.p_vaddr = 0x5a2930;
        segment.p_align = 0x4000;
        std::ofstream fixture(load_bias_fixture, std::ios::binary);
        fixture.write(reinterpret_cast<const char*>(&header), sizeof(header));
        fixture.write(reinterpret_cast<const char*>(&segment), sizeof(segment));
    }
    const std::vector<Region> aligned_maps = {{
        0x705a0000, 0x70600000, 0x59c000, "r-xp", load_bias_fixture.string(),
    }};
    check(elf_module_load_bias(getpid(), aligned_maps, "libunity-fixture",
                               load_bias_fixture.string()).value_or(0) == 0x70000000,
          "load bias ELF por PT_LOAD alinhado");
    std::error_code load_bias_error;
    fs::remove(load_bias_fixture, load_bias_error);
    check(patch_template(0, 3) == std::vector<uint8_t>({0xb8, 1, 0, 0, 0, 0xc3}) &&
          patch_template(1, 1) == std::vector<uint8_t>({0xc0, 0x03, 0x5f, 0xd6}),
          "templates de patch por ABI");
    const auto x64_return = return_value_patch(0, ValueType::I32, "-7");
    const auto arm64_return = return_value_patch(1, ValueType::F32, "1.5");
    check(x64_return && x64_return->size() == 6 && x64_return->back() == 0xc3 &&
          arm64_return && arm64_return->size() == 16,
          "gerador de retorno tipado");

    alignas(8) volatile uint64_t sentinel = 0x51a7c0de1234abcdULL;
    const uintptr_t address = reinterpret_cast<uintptr_t>(const_cast<uint64_t*>(&sentinel));
    uint64_t read_back = 0;
    check(read_memory(getpid(), address, &read_back, sizeof(read_back)) && read_back == sentinel,
          "leitura de /proc/self/mem");

    Scanner scanner;
    scanner.pid = getpid();
    scanner.type = ValueType::U64;
    auto initial = bytes_of<uint64_t>(sentinel);
    check(scanner.first_scan(initial, true, true, address, address + sizeof(sentinel), 8) &&
          scanner.results.size() == 1 && scanner.results[0].address == address,
          "scanner tipado com range");

    const uint64_t changed = 0x73b9e2f0456789abULL;
    check(write_memory(getpid(), address, &changed, sizeof(changed)) && sentinel == changed,
          "escrita de memoria");
    check(scanner.refine(CompareMode::Changed, std::nullopt) && scanner.results.size() == 1,
          "busca seguinte por valor alterado");

    {
        FreezeManager manager;
        manager.set_pid(getpid());
        manager.add(address, ValueType::U64, bytes_of<uint64_t>(initial.empty() ? 0 : load_value<uint64_t>(initial)),
                    "self-test");
        sentinel = 0;
        std::this_thread::sleep_for(std::chrono::milliseconds(180));
        check(sentinel == load_value<uint64_t>(initial), "freeze em thread dedicada");
        manager.clear();
        manager.stop();
    }

    State state;
    state.pid = getpid();
    state.freezes.set_pid(getpid());
    const fs::path catalog_fixture = fs::temp_directory_path() /
        ("waydroid-overlay-dump-" + std::to_string(getpid()) + ".cs");
    {
        std::ofstream fixture(catalog_fixture);
        fixture << "// Namespace: UnityEngine.Test\n"
                   "public class PlayerController\n{\n"
                   "    public int health; // 0x20\n"
                   "    // RVA: 0x1234 Offset: 0x1234 VA: 0x1234\n"
                   "    public bool IsAlive() { }\n}\n";
    }
    const bool catalog_loaded = load_catalog(state, catalog_fixture);
    std::snprintf(state.catalog_query, sizeof(state.catalog_query), "*Player*IsAlive*");
    search_catalog(state);
    check(catalog_loaded && state.catalog.size() == 3 && state.catalog_results.size() == 1 &&
          state.catalog[state.catalog_results[0]].offset == 0x1234,
          "catalogo IL2CPP por nome");
    rebuild_unity_classes(state);
    check(state.unity_classes.size() == 1 &&
          state.catalog[state.unity_classes[0]].class_name == "PlayerController",
          "filtro hierarquico Unity/System");
    const fs::path hash_fixture = fs::temp_directory_path() /
        ("waydroid-overlay-hash-" + std::to_string(getpid()) + ".bin");
    {
        std::ofstream fixture(hash_fixture, std::ios::binary);
        fixture << "abc";
    }
    check(sha256_file(hash_fixture) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA-256 dos binarios mapeados");

    std::vector<uint8_t> metadata_fixture(0x1000, 0);
    const uint32_t metadata_magic = 0xfab11baf;
    const uint32_t metadata_version = 29;
    const uint32_t first_table_offset = 0x100;
    const uint32_t first_table_size = 0x200;
    const uint32_t second_table_offset = 0x300;
    const uint32_t second_table_size = 0x180;
    std::memcpy(metadata_fixture.data(), &metadata_magic, sizeof(metadata_magic));
    std::memcpy(metadata_fixture.data() + 4, &metadata_version, sizeof(metadata_version));
    std::memcpy(metadata_fixture.data() + 8, &first_table_offset, sizeof(first_table_offset));
    std::memcpy(metadata_fixture.data() + 12, &first_table_size, sizeof(first_table_size));
    std::memcpy(metadata_fixture.data() + 16, &second_table_offset, sizeof(second_table_offset));
    std::memcpy(metadata_fixture.data() + 20, &second_table_size, sizeof(second_table_size));
    int self_mem = open_mem(getpid(), O_RDONLY);
    size_t parsed_metadata_size = 0;
    uint32_t parsed_metadata_version = 0;
    const bool metadata_parsed = self_mem >= 0 && metadata_layout(
        self_mem, reinterpret_cast<uintptr_t>(metadata_fixture.data()),
        metadata_fixture.size(), parsed_metadata_size, parsed_metadata_version);
    const uint32_t truncated_table_offset = 0xf00;
    const uint32_t truncated_table_size = 0x200;
    std::memcpy(metadata_fixture.data() + 16, &truncated_table_offset,
                sizeof(truncated_table_offset));
    std::memcpy(metadata_fixture.data() + 20, &truncated_table_size,
                sizeof(truncated_table_size));
    size_t rejected_metadata_size = 0;
    uint32_t rejected_metadata_version = 0;
    const bool truncated_metadata_rejected = self_mem >= 0 && !metadata_layout(
        self_mem, reinterpret_cast<uintptr_t>(metadata_fixture.data()),
        metadata_fixture.size(), rejected_metadata_size, rejected_metadata_version);
    std::memcpy(metadata_fixture.data() + 16, &second_table_offset,
                sizeof(second_table_offset));
    std::memcpy(metadata_fixture.data() + 20, &second_table_size,
                sizeof(second_table_size));
    uintptr_t metadata_pointer = reinterpret_cast<uintptr_t>(metadata_fixture.data());
    uintptr_t pointer_metadata_address = 0;
    size_t pointer_metadata_size = 0;
    uint32_t pointer_metadata_version = 0;
    bool pointer_header_repaired = false;
    const std::vector<Region> metadata_maps = {{
        metadata_pointer, metadata_pointer + metadata_fixture.size(), 0,
        "rw-p", "[metadata-fixture]",
    }};
    const bool metadata_pointer_resolved = self_mem >= 0 && metadata_from_pointer_slot(
        self_mem, metadata_maps, reinterpret_cast<uintptr_t>(&metadata_pointer),
        pointer_metadata_address, pointer_metadata_size, pointer_metadata_version,
        pointer_header_repaired);
    const uint32_t protected_header_value = 0;
    std::memcpy(metadata_fixture.data(), &protected_header_value,
                sizeof(protected_header_value));
    std::memcpy(metadata_fixture.data() + 4, &protected_header_value,
                sizeof(protected_header_value));
    uintptr_t protected_metadata_address = 0;
    size_t protected_metadata_size = 0;
    uint32_t protected_metadata_version = 0;
    bool protected_header_repaired = false;
    const bool protected_metadata_resolved = self_mem >= 0 && metadata_from_pointer_slot(
        self_mem, metadata_maps, reinterpret_cast<uintptr_t>(&metadata_pointer),
        protected_metadata_address, protected_metadata_size, protected_metadata_version,
        protected_header_repaired);
    if (self_mem >= 0) ::close(self_mem);
    check(metadata_parsed && parsed_metadata_size == 0x480 && parsed_metadata_version == 29,
          "layout do global-metadata.dat runtime");
    check(truncated_metadata_rejected, "rejeicao de metadata runtime truncado");
    check(metadata_pointer_resolved && pointer_metadata_address == metadata_pointer &&
          pointer_metadata_size == 0x480 && pointer_metadata_version == 29 &&
          !pointer_header_repaired,
          "metadata pelo ponteiro do MetadataCache");
    check(protected_metadata_resolved && protected_metadata_address == metadata_pointer &&
          protected_metadata_size == 0x480 &&
          protected_metadata_version == kCriticalOpsMetadataVersion &&
          protected_header_repaired,
          "restauracao do header metadata protegido");
    const fs::path repaired_metadata_fixture = fs::temp_directory_path() /
        ("critical-ops-metadata-" + std::to_string(getpid()) + ".dat");
    {
        std::ofstream fixture(repaired_metadata_fixture, std::ios::binary);
        fixture.write(reinterpret_cast<const char*>(metadata_fixture.data()),
                      static_cast<std::streamsize>(metadata_fixture.size()));
    }
    const bool metadata_file_repaired = repair_metadata_file_header(
        repaired_metadata_fixture, kCriticalOpsMetadataVersion);
    std::array<uint32_t, 2> repaired_header{};
    {
        std::ifstream fixture(repaired_metadata_fixture, std::ios::binary);
        fixture.read(reinterpret_cast<char*>(repaired_header.data()),
                     static_cast<std::streamsize>(sizeof(repaired_header)));
    }
    check(metadata_file_repaired && repaired_header[0] == 0xfab11baf &&
          repaired_header[1] == kCriticalOpsMetadataVersion,
          "arquivo metadata com sanity e versao restaurados");
    std::error_code repaired_metadata_error;
    fs::remove(repaired_metadata_fixture, repaired_metadata_error);

    std::vector<uint8_t> gameguardian_metadata(0x1000, 0);
    const uint32_t gg_first_offset = 0x100;
    const uint32_t gg_first_size = 0x100;
    const uint32_t gg_string_offset = 0x300;
    const uint32_t gg_string_size = 0x100;
    std::memcpy(gameguardian_metadata.data() + 4, &metadata_version,
                sizeof(metadata_version));
    std::memcpy(gameguardian_metadata.data() + 8, &gg_first_offset,
                sizeof(gg_first_offset));
    std::memcpy(gameguardian_metadata.data() + 12, &gg_first_size,
                sizeof(gg_first_size));
    std::memcpy(gameguardian_metadata.data() + 0x18, &gg_string_offset,
                sizeof(gg_string_offset));
    std::memcpy(gameguardian_metadata.data() + 0x1c, &gg_string_size,
                sizeof(gg_string_size));
    std::memcpy(gameguardian_metadata.data() + gg_string_offset,
                "mscorlib.dll", sizeof("mscorlib.dll"));
    const uintptr_t gg_metadata_start =
        reinterpret_cast<uintptr_t>(gameguardian_metadata.data());
    int gg_self_mem = open_mem(getpid(), O_RDONLY);
    auto run_gg_fixture = [&](const std::string& path, const std::string& expected_source) {
        const std::vector<Region> ranges = {{
            gg_metadata_start, gg_metadata_start + gameguardian_metadata.size(),
            0, "rw-p", path,
        }};
        uintptr_t found_address = 0;
        size_t found_size = 0;
        uint32_t found_version = 0;
        std::string found_source;
        bool found_repaired = false;
        return gg_self_mem >= 0 && find_metadata_like_gameguardian(
            gg_self_mem, ranges, found_address, found_size, found_version,
            found_source, found_repaired) && found_address == gg_metadata_start &&
            found_size == 0x400 && found_version == metadata_version && found_repaired &&
            found_source.find(expected_source) != std::string::npos;
    };
    check(run_gg_fixture("/fixture/global-metadata.dat", "range global-metadata.dat"),
          "Metadata_Searcher v4 por range nomeado");
    check(run_gg_fixture("", "mscorlib.dll"),
          "Metadata_Searcher v4 por stringOffset");
    std::memset(gameguardian_metadata.data() + gg_string_offset, 0, gg_string_size);
    const std::array<uint8_t, 17> field_of_view_signature = {
        0x00, 0x67, 0x65, 0x74, 0x5f, 0x66, 0x69, 0x65, 0x6c,
        0x64, 0x4f, 0x66, 0x56, 0x69, 0x65, 0x77, 0x00,
    };
    std::memcpy(gameguardian_metadata.data() + 0x380,
                field_of_view_signature.data(), field_of_view_signature.size());
    check(run_gg_fixture("", "get_fieldOfView"),
          "Metadata_Searcher v4 por assinatura");
    if (gg_self_mem >= 0) ::close(gg_self_mem);

    check(matches_protected_critical_ops_metadata(
              kExpectedApkMetadataSize, kExpectedApkMetadataSha256,
              0xfab11baf, kProtectedApkMetadataVersion) &&
          matches_bypassed_critical_ops_metadata(
              kExpectedApkMetadataSize, kExpectedBypassedMetadataSha256,
              0xfab11baf, kCriticalOpsMetadataVersion),
          "perfil e bypass do metadata extraido do APK");
    const fs::path real_apk_metadata =
        "/home/gullin/cops/lib/base/assets/bin/Data/Managed/Metadata/global-metadata.dat";
    if (fs::is_regular_file(real_apk_metadata)) {
        State real_metadata_state;
        std::snprintf(real_metadata_state.critical_ops_metadata_path,
                      sizeof(real_metadata_state.critical_ops_metadata_path), "%s",
                      real_apk_metadata.string().c_str());
        const fs::path real_bypass_fixture = fs::temp_directory_path() /
            ("critical-ops-real-metadata-" + std::to_string(getpid()) + ".dat");
        const bool real_metadata_ok = analyze_critical_ops_metadata_file(real_metadata_state) &&
            copy_metadata_with_bypass(real_metadata_state, real_bypass_fixture) &&
            sha256_file(real_bypass_fixture) == kExpectedBypassedMetadataSha256;
        check(real_metadata_ok, "bypass byte-a-byte do metadata real do APK");
        real_metadata_state.freezes.stop();
        std::error_code real_metadata_error;
        fs::remove(real_bypass_fixture, real_metadata_error);
    }

    std::vector<uint8_t> init_image(0x4000, 0);
    auto* init_elf = reinterpret_cast<Elf64_Ehdr*>(init_image.data());
    std::memcpy(init_elf->e_ident, ELFMAG, SELFMAG);
    init_elf->e_ident[EI_CLASS] = ELFCLASS64;
    init_elf->e_machine = EM_X86_64;
    init_elf->e_phoff = sizeof(Elf64_Ehdr);
    init_elf->e_phentsize = sizeof(Elf64_Phdr);
    init_elf->e_phnum = 1;
    auto* init_segment = reinterpret_cast<Elf64_Phdr*>(
        init_image.data() + init_elf->e_phoff);
    init_segment->p_type = PT_LOAD;
    init_segment->p_offset = 0x1000;
    init_segment->p_vaddr = 0x2000;
    init_segment->p_filesz = 0x2000;
    const std::array<uint8_t, 16> init_signature = {
        0x53, 0x48, 0x89, 0xfb, 0x48, 0x8d, 0x35, 0xb1,
        0xbd, 0x50, 0xff, 0xbf, 0x06, 0x00, 0x00, 0x00,
    };
    std::memcpy(init_image.data() + 0x2800, init_signature.data(), init_signature.size());
    State init_input_state;
    init_input_state.pid = getpid();
    init_input_state.unity_runtime.il2cpp_base =
        reinterpret_cast<uintptr_t>(init_image.data());
    init_input_state.unity_runtime.slot_value =
        init_input_state.unity_runtime.il2cpp_base + 0x2100;
    init_input_state.maps = {{
        init_input_state.unity_runtime.il2cpp_base,
        init_input_state.unity_runtime.il2cpp_base + init_image.size(),
        0, "r-xp", "/fixture/libil2cpp.so",
    }};
    auto resolve_fixture = [&](CriticalOpsInitKind kind, const std::string& value,
                               uintptr_t expected_rva) {
        init_input_state.critical_ops_init.kind = static_cast<int>(kind);
        std::snprintf(init_input_state.critical_ops_init.value,
                      sizeof(init_input_state.critical_ops_init.value), "%s", value.c_str());
        return resolve_critical_ops_init(init_input_state) &&
               init_input_state.critical_ops_init.resolved_rva == expected_rva;
    };
    std::ostringstream runtime_fixture_address;
    runtime_fixture_address << std::hex <<
        init_input_state.unity_runtime.il2cpp_base + 0x2100;
    bool init_input_kinds = resolve_fixture(CriticalOpsInitKind::RvaHex, "0x2100", 0x2100) &&
        resolve_fixture(CriticalOpsInitKind::RvaDecimal, "8448", 0x2100) &&
        resolve_fixture(CriticalOpsInitKind::RuntimeAddressHex,
                        runtime_fixture_address.str(), 0x2100) &&
        resolve_fixture(CriticalOpsInitKind::FileOffsetHex, "0x1100", 0x2100) &&
        resolve_fixture(CriticalOpsInitKind::SymbolString,
                        kExpectedIl2CppInitSymbol, 0x2100) &&
        resolve_fixture(CriticalOpsInitKind::BytesHex,
                        "53 48 89 FB 48 8D 35 B1 BD 50 FF BF 06 00 00 00", 0x2800);
    check(init_input_kinds, "seletores de entrada il2cpp_init");
    init_input_state.freezes.stop();

    UnityRuntimeInfo critical_ops_fixture;
    critical_ops_fixture.il2cpp_base = 0x10000000;
    critical_ops_fixture.unity_base = 0x20000000;
    critical_ops_fixture.il2cpp_init = critical_ops_fixture.il2cpp_base + kIl2CppInitRva;
    critical_ops_fixture.il2cpp_sha256 = kExpectedIl2CppSha256;
    critical_ops_fixture.unity_sha256 = kExpectedUnitySha256;
    critical_ops_fixture.callsite_is_call_rax = true;
    critical_ops_fixture.slot_matches_init = true;
    critical_ops_fixture.slot_value = critical_ops_fixture.il2cpp_init;
    check(critical_ops_profile_matches(critical_ops_fixture,
                                       critical_ops_fixture.il2cpp_init),
          "trava de versao Critical Ops");
    std::error_code fixture_error;
    fs::remove(catalog_fixture, fixture_error);
    fs::remove(hash_fixture, fixture_error);
    std::snprintf(state.disasm_address, sizeof(state.disasm_address), "0x%lx",
                  reinterpret_cast<uintptr_t>(&self_test));
#if defined(__x86_64__)
    state.disasm_arch = 0;
#elif defined(__aarch64__)
    state.disasm_arch = 1;
#else
    state.disasm_arch = 2;
#endif
    state.disasm_size = 64;
    check(disassemble(state) && !state.disassembly.empty(), "Capstone no codigo do proprio processo");

    std::snprintf(state.lua_script, sizeof(state.lua_script),
                  "local v, err = mod.read(0x%lx, 'uint64')\n"
                  "assert(v ~= nil, err)\n"
                  "assert(mod.write(0x%lx, 'uint64', '123456789'))\n"
                  "print('lua-ok', v)\n", address, address);
    run_lua(state);
    bool lua_ok = sentinel == 123456789ULL;
    for (const auto& line : state.lua_output) lua_ok = lua_ok && line.find("ERRO:") == std::string::npos;
    check(lua_ok, "bindings Lua read/write/print");
    state.freezes.stop();

    const uint64_t restore = 0x51a7c0de1234abcdULL;
    write_memory(getpid(), address, &restore, sizeof(restore));
    report = out.str();
    return ok;
}

} // namespace Modding
