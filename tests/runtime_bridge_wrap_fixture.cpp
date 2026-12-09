#include "../v25_port/runtime_protocol.hpp"
#include <cstdio>
extern "C" { __attribute__((visibility("default"))) V25Port::RuntimeSharedBlock g_waydroid_v25_shared{}; }
__attribute__((constructor)) static void init_fixture(){
    using namespace V25Port;
    const std::uint64_t current=kRuntimeLogSlots+7u;
    g_waydroid_v25_shared.log_write_seq=current;
    const std::uint64_t first=current-kRuntimeLogSlots+1u;
    for(std::uint64_t seq=first;seq<=current;++seq){
        auto& ev=g_waydroid_v25_shared.log_events[(seq-1u)%kRuntimeLogSlots];
        ev.timestamp_ms=seq;ev.code=RLC_BREADCRUMB;ev.tid=7;
        std::snprintf(ev.text,sizeof(ev.text),"wrap-%llu",static_cast<unsigned long long>(seq));
        ev.seq=seq;
    }
}
