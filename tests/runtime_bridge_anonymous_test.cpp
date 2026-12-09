#include "../v25_port/runtime_bridge.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <new>
#include <sys/mman.h>
#include <unistd.h>
using namespace V25Port;
int main(){
    const size_t page=(size_t)sysconf(_SC_PAGESIZE);
    const size_t bytes=((sizeof(RuntimeSharedBlock)+page-1)/page)*page;
    void* mem=mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(mem!=MAP_FAILED);
    auto* shared=new(mem) RuntimeSharedBlock{};
    shared->status.hook_bits=0x3FF;
    shared->snapshot.actor_count=3;
    RuntimeBridge b; BridgeAccess a; a.pid=getpid();
    a.read=[](std::uintptr_t x,void*out,std::size_t n){std::memcpy(out,reinterpret_cast<void*>(x),n);return true;};
    a.write=[](std::uintptr_t x,const void*in,std::size_t n){std::memcpy(reinterpret_cast<void*>(x),in,n);return true;};
    b.set_access(std::move(a));
    FeatureState st{}; st.esp_v2=true;
    assert(b.sync_control(st));
    assert(b.shared_address()==reinterpret_cast<std::uintptr_t>(shared));
    RuntimeSnapshot snap{}; assert(b.read_snapshot(snap)&&snap.actor_count==3);
    std::cout << "runtime-bridge-anonymous-ok\n";
    munmap(mem,bytes);
}
