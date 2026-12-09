#pragma once
#include "feature_state.hpp"
#include "runtime_protocol.hpp"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace V25Port {

struct BridgeAccess {
    int pid = -1;
    std::function<bool(std::uintptr_t, void*, std::size_t)> read;
    std::function<bool(std::uintptr_t, const void*, std::size_t)> write;
};

class RuntimeBridge {
public:
    void set_access(BridgeAccess access);
    void reset();
    bool sync_control(const FeatureState& state);
    bool read_snapshot(RuntimeSnapshot& out);
    bool read_status(RuntimeStatus& out);
    bool read_log_events(std::uint64_t& cursor, std::vector<RuntimeLogEvent>& out, std::size_t max_events = kRuntimeLogSlots);
    bool send_match_command(const RuntimeMatchCommand& command);
    bool read_match_result(RuntimeMatchResult& out);
    bool connected() const noexcept { return shared_address_ != 0; }
    std::uintptr_t shared_address() const noexcept { return shared_address_; }
    const std::string& detail() const noexcept { return detail_; }

private:
    bool locate();
    RuntimeControl make_control(const FeatureState& state) const;
    BridgeAccess access_{};
    std::uintptr_t shared_address_ = 0;
    std::uint64_t control_revision_ = 0;
    RuntimeControl last_control_{};
    bool have_last_control_ = false;
    std::uint64_t match_command_revision_ = 0;
    std::string detail_ = "runtime nao localizado";
};

} // namespace V25Port
