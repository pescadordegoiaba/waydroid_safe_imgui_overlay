#include "runtime_bridge.hpp"
#include "hitbox_math.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <vector>

namespace V25Port {
namespace {
struct MapRegion {
    std::uintptr_t start{}, end{}, file_offset{};
    bool readable{}, writable{};
    std::string path;
};

std::vector<MapRegion> read_maps(int pid) {
    std::vector<MapRegion> result;
    std::ifstream f("/proc/" + std::to_string(pid) + "/maps");
    std::string line;
    while (std::getline(f, line)) {
        unsigned long long a=0,b=0,o=0; char perms[5]{}; int consumed=0;
        if (std::sscanf(line.c_str(), "%llx-%llx %4s %llx %*s %*s %n", &a,&b,perms,&o,&consumed) >= 4) {
            MapRegion r; r.start=a; r.end=b; r.file_offset=o;
            r.readable=perms[0]=='r'; r.writable=perms[1]=='w';
            if (consumed > 0 && static_cast<std::size_t>(consumed) < line.size()) {
                r.path=line.substr(static_cast<std::size_t>(consumed));
                while (!r.path.empty() && r.path.front()==' ') r.path.erase(r.path.begin());
            }
            result.push_back(std::move(r));
        }
    }
    return result;
}

bool likely_runtime_mapping(const MapRegion& r) {
    return r.path.find("libwaydroid_v25_runtime.so") != std::string::npos;
}

bool region_near_runtime(const MapRegion& r, std::uintptr_t lo, std::uintptr_t hi) {
    constexpr std::uintptr_t kPad = 0x40000; // cobre .bss anonimo adjacente
    if (!r.readable || !r.writable) return false;
    const std::uintptr_t padded_lo = lo > kPad ? lo-kPad : 0;
    const std::uintptr_t padded_hi = hi > std::numeric_limits<std::uintptr_t>::max()-kPad ? hi : hi+kPad;
    return r.end >= padded_lo && r.start <= padded_hi;
}

} // namespace

void RuntimeBridge::set_access(BridgeAccess access) {
    if (access.pid != access_.pid) reset();
    access_ = std::move(access);
}

void RuntimeBridge::reset() {
    shared_address_ = 0;
    control_revision_ = 0;
    last_control_ = RuntimeControl{};
    have_last_control_ = false;
    match_command_revision_ = 0;
    detail_ = "runtime nao localizado";
}

bool RuntimeBridge::locate() {
    if (shared_address_ || access_.pid <= 0 || !access_.read) return shared_address_ != 0;
    const auto maps = read_maps(access_.pid);
    if (maps.empty()) { detail_="maps do processo indisponiveis"; return false; }

    std::uintptr_t runtime_lo=std::numeric_limits<std::uintptr_t>::max(), runtime_hi=0;
    bool runtime_map_seen=false;
    for (const auto& r:maps) {
        if (!likely_runtime_mapping(r)) continue;
        runtime_map_seen=true;
        runtime_lo=std::min(runtime_lo,r.start);
        runtime_hi=std::max(runtime_hi,r.end);
    }

    auto scan_region = [&](const MapRegion& r) -> bool {
        if (!r.readable || !r.writable || r.end <= r.start) return false;
        constexpr std::size_t kChunk=4096;
        constexpr std::size_t kOverlap=sizeof(RuntimeSharedBlock) < 256 ? sizeof(RuntimeSharedBlock) : 256;
        std::array<std::uint8_t,kChunk+kOverlap> buf{};
        std::size_t carry=0;
        for (std::uintptr_t addr=r.start; addr<r.end;) {
            const std::size_t want=static_cast<std::size_t>(std::min<std::uintptr_t>(kChunk,r.end-addr));
            if (!access_.read(addr,buf.data()+carry,want)) { carry=0; addr+=want; continue; }
            const std::size_t total=carry+want;
            const std::uintptr_t base=addr-carry;
            for (std::size_t i=0;i+16<=total;i+=4) {
                std::uint32_t magic=0,version=0,size=0;
                std::memcpy(&magic,buf.data()+i,4);
                std::memcpy(&version,buf.data()+i+4,4);
                std::memcpy(&size,buf.data()+i+8,4);
                if (magic!=kRuntimeMagic || version!=kRuntimeVersion || size!=sizeof(RuntimeSharedBlock)) continue;
                const auto candidate=base+i;
                RuntimeSharedBlock probe{};
                if (access_.read(candidate,&probe,sizeof(probe)) &&
                    probe.magic==kRuntimeMagic && probe.version==kRuntimeVersion &&
                    probe.size==sizeof(RuntimeSharedBlock) &&
                    probe.status.magic==kRuntimeMagic && probe.status.version==kRuntimeVersion) {
                    shared_address_=candidate;
                    detail_="runtime x86_64 conectado";
                    return true;
                }
            }
            carry=std::min<std::size_t>(kOverlap,total);
            if (carry) std::memmove(buf.data(),buf.data()+total-carry,carry);
            addr+=want;
        }
        return false;
    };

    // 1) segmentos nomeados da propria .so.
    for (const auto& r:maps) if (likely_runtime_mapping(r) && scan_region(r)) return true;

    // 2) .bss/anonimos imediatamente adjacentes ao ELF carregado.
    if (runtime_map_seen) {
        for (const auto& r:maps) {
            if (!likely_runtime_mapping(r) && region_near_runtime(r,runtime_lo,runtime_hi) && scan_region(r)) {
                detail_="runtime x86_64 conectado (bss adjacente)";
                return true;
            }
        }
    }

    // 3) fallback controlado: mappings RW pequenos/medios. O magic+version+size
    // tornam falso positivo extremamente improvavel. Limita bytes para evitar
    // travar o overlay em heaps gigantes do Unity.
    std::size_t scanned=0;
    constexpr std::size_t kFallbackBudget=96u*1024u*1024u;
    constexpr std::size_t kRegionCap=24u*1024u*1024u;
    for (const auto& r:maps) {
        if (!r.readable || !r.writable || likely_runtime_mapping(r)) continue;
        const auto span=static_cast<std::size_t>(r.end-r.start);
        if (!span || span>kRegionCap || scanned+span>kFallbackBudget) continue;
        scanned+=span;
        if (scan_region(r)) { detail_="runtime x86_64 conectado (scan RW fallback)"; return true; }
    }

    detail_=runtime_map_seen ? "payload mapeado, bloco compartilhado nao localizado" :
                              "libwaydroid_v25_runtime.so nao injetada/localizada";
    return false;
}

RuntimeControl RuntimeBridge::make_control(const FeatureState& s) const {
    RuntimeControl c{};
    c.hitbox_mode=static_cast<std::uint32_t>(std::clamp(s.hitbox_diag_mode,0,1));
    auto set=[&](bool on,std::uint64_t f){ if(on)c.flags|=f; };
    set(s.esp_v2,RF_ESP); set(s.esp_v2_box,RF_ESP_BOX); set(s.esp_v2_line,RF_ESP_LINE);
    set(s.esp_v2_name,RF_ESP_NAME); set(s.esp_v2_health,RF_ESP_HEALTH); set(s.esp_v2_team,RF_ESP_TEAM);
    set(s.esp_v2_ignore_team,RF_ESP_IGNORETEAM); set(s.esp_v2_distance,RF_ESP_DISTANCE);
    set(s.esp_v2_c4,RF_ESP_C4); set(s.esp_v2_player_c4,RF_ESP_PLAYER_C4); set(s.esp_v2_sound,RF_ESP_SOUND);
    set(s.vsync_off,RF_VSYNC_OFF);
    set(s.no_spread,RF_NO_SPREAD);
    set(s.camera_recoil_reduction,RF_RECOIL_REDUCE);
    // Native-only e um controle realmente neutro: nao publica bits de hitbox.
    // Assim o runtime nao constroi policy nem percorre Geometry por causa do
    // hitbox quando o usuario seleciona o modo de diagnostico nativo.
    if(c.hitbox_mode==0u){
        set(s.hitbox,RF_HITBOX_HEAD); set(s.chest_hitbox,RF_HITBOX_CHEST); set(s.leg_hitbox,RF_HITBOX_LEGS);
    }
    c.head_scale=std::min(14.0f,HitboxMath::sanitize_scale(s.hitbox_base,s.hitbox_multiplier));
    c.chest_scale=std::min(14.0f,HitboxMath::sanitize_scale(s.chest_hitbox_base,s.chest_hitbox_multiplier));
    c.leg_scale=std::min(14.0f,HitboxMath::sanitize_scale(s.leg_hitbox_base,s.leg_hitbox_multiplier));
    c.max_distance=s.esp_v2_max_distance;
    c.team_mode=s.esp_team_mode;
    c.show_unknown=s.esp_show_unknown?1u:0u;
    return c;
}

bool RuntimeBridge::sync_control(const FeatureState& state) {
    if (!locate() || !access_.write) return false;
    RuntimeControl c=make_control(state);
    if (have_last_control_ && std::memcmp(&c,&last_control_,sizeof(c))==0) return true;
    const auto control_addr=shared_address_+offsetof(RuntimeSharedBlock,control);
    const auto rev_addr=shared_address_+offsetof(RuntimeSharedBlock,control_revision);
    if (!access_.write(control_addr,&c,sizeof(c))) { reset(); return false; }
    ++control_revision_;
    if (!access_.write(rev_addr,&control_revision_,sizeof(control_revision_))) { reset(); return false; }
    last_control_=c;
    have_last_control_=true;
    return true;
}

bool RuntimeBridge::read_snapshot(RuntimeSnapshot& out) {
    if (!locate() || !access_.read) return false;
    const auto rev_addr=shared_address_+offsetof(RuntimeSharedBlock,snapshot_revision);
    const auto snap_addr=shared_address_+offsetof(RuntimeSharedBlock,snapshot);
    for (int attempt=0;attempt<3;++attempt) {
        std::uint64_t a=0,b=0;
        if (!access_.read(rev_addr,&a,sizeof(a)) || (a&1u)) continue;
        if (!access_.read(snap_addr,&out,sizeof(out))) { reset(); return false; }
        if (!access_.read(rev_addr,&b,sizeof(b))) { reset(); return false; }
        if (a==b && !(b&1u) && out.magic==kRuntimeMagic && out.version==kRuntimeVersion) return true;
    }
    return false;
}

bool RuntimeBridge::read_status(RuntimeStatus& out) {
    if (!locate() || !access_.read) return false;
    const auto addr=shared_address_+offsetof(RuntimeSharedBlock,status);
    return access_.read(addr,&out,sizeof(out)) && out.magic==kRuntimeMagic && out.version==kRuntimeVersion;
}


bool RuntimeBridge::read_log_events(std::uint64_t& cursor, std::vector<RuntimeLogEvent>& out, std::size_t max_events) {
    out.clear();
    if (!locate() || !access_.read) return false;
    const auto seq_addr=shared_address_+offsetof(RuntimeSharedBlock,log_write_seq);
    std::uint64_t current=0;
    if(!access_.read(seq_addr,&current,sizeof(current))){ reset(); return false; }
    if(current==0){ cursor=0; return true; }
    std::uint64_t first=cursor+1;
    if(cursor==0) first=current>kRuntimeLogSlots?current-kRuntimeLogSlots+1:1;
    else if(current>cursor+kRuntimeLogSlots) first=current-kRuntimeLogSlots+1;
    const std::uint64_t available=current>=first?current-first+1:0;
    if(max_events && available>max_events) first=current-static_cast<std::uint64_t>(max_events)+1;
    for(std::uint64_t seq=first; seq<=current; ++seq){
        const std::size_t idx=static_cast<std::size_t>((seq-1)%kRuntimeLogSlots);
        const auto addr=shared_address_+offsetof(RuntimeSharedBlock,log_events)+idx*sizeof(RuntimeLogEvent);
        RuntimeLogEvent ev{};
        if(!access_.read(addr,&ev,sizeof(ev))){ reset(); return false; }
        if(ev.seq!=seq) continue; // slot ainda sendo publicado ou ja sobrescrito
        out.push_back(ev);
    }
    cursor=current;
    return true;
}


bool RuntimeBridge::send_match_command(const RuntimeMatchCommand& command) {
    if (!locate() || !access_.write) return false;
    RuntimeMatchCommand c = command;
    c.magic = kRuntimeMagic;
    c.version = kRuntimeVersion;
    c.size = sizeof(RuntimeMatchCommand);
    const auto command_addr = shared_address_ + offsetof(RuntimeSharedBlock, match_command);
    const auto revision_addr = shared_address_ + offsetof(RuntimeSharedBlock, match_command_revision);
    if (!access_.write(command_addr, &c, sizeof(c))) { reset(); return false; }
    ++match_command_revision_;
    if (!match_command_revision_) ++match_command_revision_;
    if (!access_.write(revision_addr, &match_command_revision_, sizeof(match_command_revision_))) { reset(); return false; }
    return true;
}

bool RuntimeBridge::read_match_result(RuntimeMatchResult& out) {
    if (!locate() || !access_.read) return false;
    const auto revision_addr = shared_address_ + offsetof(RuntimeSharedBlock, match_result_revision);
    const auto result_addr = shared_address_ + offsetof(RuntimeSharedBlock, match_result);
    for (int attempt = 0; attempt < 3; ++attempt) {
        std::uint64_t a = 0, b = 0;
        if (!access_.read(revision_addr, &a, sizeof(a)) || (a & 1u)) continue;
        if (!access_.read(result_addr, &out, sizeof(out))) { reset(); return false; }
        if (!access_.read(revision_addr, &b, sizeof(b))) { reset(); return false; }
        if (a == b && !(b & 1u) && out.magic == kRuntimeMagic && out.version == kRuntimeVersion && out.size == sizeof(RuntimeMatchResult)) return true;
    }
    return false;
}

} // namespace V25Port
