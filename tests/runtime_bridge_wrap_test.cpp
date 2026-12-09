#include "../v25_port/runtime_bridge.hpp"
#include <cassert>
#include <cstring>
#include <dlfcn.h>
#include <iostream>
#include <unistd.h>
int main(int argc,char**argv){
    using namespace V25Port;assert(argc==2);
    void*h=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);assert(h);
    RuntimeBridge b;BridgeAccess a;a.pid=getpid();
    a.read=[](std::uintptr_t x,void*out,std::size_t n){std::memcpy(out,reinterpret_cast<void*>(x),n);return true;};
    a.write=[](std::uintptr_t x,const void*in,std::size_t n){std::memcpy(reinterpret_cast<void*>(x),in,n);return true;};
    b.set_access(std::move(a));
    std::uint64_t cursor=0;std::vector<RuntimeLogEvent> events;
    assert(b.read_log_events(cursor,events,kRuntimeLogSlots));
    assert(events.size()==kRuntimeLogSlots);
    assert(events.front().seq==8u);
    assert(events.back().seq==kRuntimeLogSlots+7u);
    std::cout<<"BRIDGE_WRAP_V18=PASS events="<<events.size()<<" first="<<events.front().seq<<" last="<<events.back().seq<<"\n";
    dlclose(h);
}
