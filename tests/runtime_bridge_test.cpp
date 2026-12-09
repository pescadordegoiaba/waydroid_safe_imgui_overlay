#include "../v25_port/runtime_bridge.hpp"
#include <cassert>
#include <cstring>
#include <dlfcn.h>
#include <iostream>
#include <unistd.h>
using namespace V25Port;
int main(int argc,char**argv){
    assert(argc==2); void*h=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL); if(!h){std::cerr<<dlerror()<<"\n";return 2;}
    RuntimeBridge b; BridgeAccess a; a.pid=getpid();
    a.read=[](std::uintptr_t x,void*out,std::size_t n){std::memcpy(out,reinterpret_cast<void*>(x),n);return true;};
    a.write=[](std::uintptr_t x,const void*in,std::size_t n){std::memcpy(reinterpret_cast<void*>(x),in,n);return true;};
    b.set_access(std::move(a)); FeatureState s{};s.esp_v2=true;s.hitbox=true;s.hitbox_base=2;s.hitbox_multiplier=1.5f;
    assert(b.sync_control(s)); assert(b.connected());
    auto* shared=reinterpret_cast<RuntimeSharedBlock*>(dlsym(h,"g_waydroid_v25_shared"));assert(shared);
    assert((shared->control.flags&RF_ESP)!=0);assert((shared->control.flags&RF_HITBOX_HEAD)!=0);
    assert(shared->control.head_scale==3.0f);
    s.hitbox_diag_mode=1;
    assert(b.sync_control(s));
    assert((shared->control.flags&RF_ESP)!=0);
    assert((shared->control.flags&(RF_HITBOX_HEAD|RF_HITBOX_CHEST|RF_HITBOX_LEGS))==0);
    assert(shared->control.hitbox_mode==1u);
    RuntimeSnapshot snap{};assert(b.read_snapshot(snap));assert(snap.actor_count==1&&snap.actors[0].player_id==42);
    RuntimeStatus st{};assert(b.read_status(st));assert((st.hook_bits&HB_FRAME)!=0);assert((st.hook_bits&0x3FFu)==0x3FFu);assert(st.manager_source==4&&st.calls_late_update==12&&st.policy_entries==3);
    RuntimeMatchCommand cmd{}; cmd.type=RuntimeMatchCommandType::StartCurrent; cmd.game_mode=MatchGameMode::Defuse;
    assert(b.send_match_command(cmd)); assert(shared->match_command.type==RuntimeMatchCommandType::StartCurrent); assert(shared->match_command_revision==1);
    shared->match_result.state=RuntimeMatchCommandState::Dispatched; shared->match_result.command_type=RuntimeMatchCommandType::StartCurrent;
    shared->match_result.command_revision=1; std::snprintf(shared->match_result.message,sizeof(shared->match_result.message),"fixture dispatched");
    shared->match_result_revision=2;
    RuntimeMatchResult mr{}; assert(b.read_match_result(mr)); assert(mr.state==RuntimeMatchCommandState::Dispatched&&mr.command_revision==1);
    std::uint64_t cursor=0;std::vector<RuntimeLogEvent> events;assert(b.read_log_events(cursor,events));
    assert(cursor==2&&events.size()==2&&events[0].seq==1&&events[1].code==RLC_ERROR8720_ARMED);
    std::cout<<"runtime-log-ring-ok events="<<events.size()<<"\n";
    std::cout<<"runtime-bridge-ok shared=0x"<<std::hex<<b.shared_address()<<"\n"; dlclose(h);
}
