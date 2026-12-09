#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace V25Port {

enum class BindingKind {
    Function,
    Field,
    StaticField,
    Patch,
    Metadata,
    Unknown,
};

struct OffsetBinding {
    std::string key;
    std::string module = "libil2cpp.so";
    std::uintptr_t offset = 0;
    BindingKind kind = BindingKind::Unknown;
    std::string note;

    bool resolved() const noexcept { return offset != 0; }
};

class OffsetRegistry {
public:
    OffsetRegistry();

    void reset();
    bool load_ini(const std::string& path, std::string& error);
    bool save_ini(const std::string& path, std::string& error) const;

    const OffsetBinding* find(const std::string& key) const;
    OffsetBinding* find(const std::string& key);
    bool set(const std::string& key, const std::string& module,
             std::uintptr_t offset, BindingKind kind = BindingKind::Unknown);

    std::vector<OffsetBinding> all() const;
    std::size_t resolved_count() const;
    std::size_t total_count() const noexcept { return bindings_.size(); }

private:
    std::unordered_map<std::string, OffsetBinding> bindings_;
};

const char* binding_kind_name(BindingKind kind);
BindingKind parse_binding_kind(const std::string& text);

} // namespace V25Port
