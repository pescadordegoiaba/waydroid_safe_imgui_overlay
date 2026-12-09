#include "../v25_port/runtime_protocol.hpp"
#include <cstdio>
extern "C" { __attribute__((visibility("default"))) V25Port::RuntimeSharedBlock g_waydroid_v25_shared{}; }
__attribute__((constructor)) static void init_fixture(){
    g_waydroid_v25_shared.status.hook_bits=V25Port::HB_ROSTER|V25Port::HB_FRAME|V25Port::HB_HITBOX_A|V25Port::HB_HITBOX_B|V25Port::HB_AUDIO|V25Port::HB_BOMB|V25Port::HB_CURRENT|V25Port::HB_REGISTER|V25Port::HB_ERROR8720_UPDATE|V25Port::HB_MATCH_MANAGER;
    g_waydroid_v25_shared.status.manager_source=4;
    g_waydroid_v25_shared.status.calls_late_update=12;
    g_waydroid_v25_shared.status.policy_entries=3;
    g_waydroid_v25_shared.status.match_manager=0x12345678;
    g_waydroid_v25_shared.status.match_manager_source=1;
    g_waydroid_v25_shared.snapshot.actor_count=1;
    g_waydroid_v25_shared.snapshot.actors[0].flags=V25Port::AF_VALID|V25Port::AF_ENEMY;
    g_waydroid_v25_shared.snapshot.actors[0].player_id=42;
    g_waydroid_v25_shared.log_write_seq=2;
    g_waydroid_v25_shared.log_events[0].timestamp_ms=100;
    g_waydroid_v25_shared.log_events[0].code=V25Port::RLC_RUNTIME;
    std::snprintf(g_waydroid_v25_shared.log_events[0].text,sizeof(g_waydroid_v25_shared.log_events[0].text),"fixture runtime");
    g_waydroid_v25_shared.log_events[0].seq=1;
    g_waydroid_v25_shared.log_events[1].timestamp_ms=120;
    g_waydroid_v25_shared.log_events[1].code=V25Port::RLC_ERROR8720_ARMED;
    std::snprintf(g_waydroid_v25_shared.log_events[1].text,sizeof(g_waydroid_v25_shared.log_events[1].text),"fixture error8720");
    g_waydroid_v25_shared.log_events[1].seq=2;
}
