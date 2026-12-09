#pragma once

#include "feature_state.hpp"
#include "offset_registry.hpp"
#include "runtime_bridge.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace V25Port {

struct RuntimeAccess {
    int pid = -1;
    std::function<std::optional<std::uintptr_t>(const std::string& module)> module_base;
    std::function<bool(std::uintptr_t address, void* data, std::size_t size)> read;
    std::function<bool(std::uintptr_t address, const void* data, std::size_t size)> write;
    std::function<void(const std::string&)> log;
};

enum class ApplyState { Staged, MissingOffset, NeedsRuntimeHook, ReadyForBinding, RuntimeActive };

struct FeatureStatus {
    std::string name;
    std::string category;
    std::vector<std::string> required_offsets;
    ApplyState state = ApplyState::Staged;
    std::string detail;
};

class FeatureController {
public:
    FeatureController();
    FeatureState& state() noexcept { return state_; }
    const FeatureState& state() const noexcept { return state_; }
    OffsetRegistry& offsets() noexcept { return offsets_; }
    const OffsetRegistry& offsets() const noexcept { return offsets_; }
    void set_runtime(RuntimeAccess access);
    void mark_dirty(const std::string& feature_name);
    void clear_dirty();
    std::size_t dirty_count() const noexcept { return dirty_.size(); }
    std::vector<FeatureStatus> statuses() const;
    std::string summary() const;
    bool runtime_attached() const noexcept { return runtime_.pid > 0; }
    void apply_pending();
    bool sync_runtime();
    bool runtime_snapshot(RuntimeSnapshot& out);
    bool runtime_status(RuntimeStatus& out);
    bool runtime_log_events(std::uint64_t& cursor, std::vector<RuntimeLogEvent>& out, std::size_t max_events = kRuntimeLogSlots);
    bool send_match_command(const RuntimeMatchCommand& command);
    bool runtime_match_result(RuntimeMatchResult& out);
    const std::string& runtime_detail() const noexcept { return bridge_.detail(); }

private:
    FeatureState state_;
    OffsetRegistry offsets_;
    RuntimeAccess runtime_;
    RuntimeBridge bridge_;
    std::vector<std::string> dirty_;
};

const char* apply_state_name(ApplyState state);
} // namespace V25Port
