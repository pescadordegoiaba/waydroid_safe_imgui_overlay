#pragma once
#include "runtime_protocol.hpp"

namespace V25Port {

enum class MatchCommandDisposition : std::uint32_t {
    NeedManager = 0,
    DispatchStartCurrent = 1,
    BindingPending = 2,
};

inline MatchCommandDisposition decide_match_command(RuntimeMatchCommandType type, bool have_match_manager) {
    if (type == RuntimeMatchCommandType::StartCurrent)
        return have_match_manager ? MatchCommandDisposition::DispatchStartCurrent : MatchCommandDisposition::NeedManager;
    return MatchCommandDisposition::BindingPending;
}

} // namespace V25Port
