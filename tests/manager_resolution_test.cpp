#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>

int main(){
    alignas(16) std::uint8_t klass[0xC0]{};
    alignas(16) std::uint8_t static_fields[0x20]{};
    alignas(16) std::uint8_t provider[0x40]{};
    alignas(16) std::uint8_t manager[0x100]{};
    void* sf=static_fields; std::memcpy(klass+0xB8,&sf,sizeof(sf));
    void* prov=provider; std::memcpy(static_fields,&prov,sizeof(prov));
    void* mgr=manager; std::memcpy(provider+0x30,&mgr,sizeof(mgr));
    void* got_sf=nullptr; std::memcpy(&got_sf,klass+0xB8,sizeof(got_sf));
    void* got_provider=nullptr; std::memcpy(&got_provider,got_sf,sizeof(got_provider));
    void* got_manager=nullptr; std::memcpy(&got_manager,static_cast<std::uint8_t*>(got_provider)+0x30,sizeof(got_manager));
    assert(got_manager==manager);
    std::cout << "manager-resolution-chain-ok\n";
}
