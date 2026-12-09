#define WAYDROID_RUNTIME_HOST_SIM 1
#include "../android_runtime/v25_runtime.cpp"


#include <cassert>
#include <cstring>
#include <iostream>

int main(){
    using namespace V25Port;
    static_assert(kRuntimeVersion==19u);
    static_assert(kRuntimeLogSlots==2048u);
    static_assert(kRuntimeLogText==768u);
    for(std::uint64_t i=1;i<=kRuntimeLogSlots+37u;++i){
        runtime_eventf(RLC_BREADCRUMB,i,0,0,0,"verbose-event-%llu",static_cast<unsigned long long>(i));
    }
    assert(g_waydroid_v25_shared.log_write_seq==kRuntimeLogSlots+37u);
    const std::uint64_t last=g_waydroid_v25_shared.log_write_seq;
    const auto& ev=g_waydroid_v25_shared.log_events[(last-1u)%kRuntimeLogSlots];
    assert(ev.seq==last);
    assert(ev.code==RLC_BREADCRUMB);
    assert(std::strstr(ev.text,"verbose-event-")!=nullptr);
    assert(diagnostic_sample(1));
    assert(diagnostic_sample(8));
    assert(diagnostic_sample(16));
    assert(diagnostic_sample(512));
    assert(!diagnostic_sample(513));
    std::cout<<"VERBOSE_RING_V26=PASS slots="<<kRuntimeLogSlots<<" last_seq="<<last<<"\n";
}
