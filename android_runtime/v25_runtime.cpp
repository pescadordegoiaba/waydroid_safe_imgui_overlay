#include "../v25_port/runtime_protocol.hpp"
#include "../v25_port/hitbox_math.hpp"
#include "../v25_port/esp_policy.hpp"
#include "../v25_port/match_hub_policy.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <limits>
#include <link.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/prctl.h>
#include <sys/mman.h>
#include <cerrno>

#ifndef WAYDROID_RUNTIME_HOST_SIM
#include <android/log.h>
#include <jni.h>
#include <dobby.h>
#else
extern "C" int DobbyHook(void*, void*, void**) { return 0; }
#endif

extern "C" V25Port::RuntimeSharedBlock g_waydroid_v25_shared;

namespace {
using namespace V25Port;
using V25Port::HitboxMath::Ray;
using V25Port::HitboxMath::Matrix4x4;

// Unity 6000.3.29f1 x86_64. 0 = ainda nao reconfirmado nesta lib; nao chamar.
constexpr std::uintptr_t RVA_GET_ACTORS       = 0x1B44E30; // manager+0x70 -> ReadOnlySpan<actor>
constexpr std::uintptr_t RVA_GET_CURRENT      = 0x1B56016;
[[maybe_unused]] constexpr std::uintptr_t RVA_GET_CURRENT_ID   = 0x1B506E5; // manager+0x88 -> int (getter virtual)
// RVA_GET_CURRENT_PD nao e mais chamado no bloco local: o PlayerData do ator
// local vem de local+0x138, como para qualquer outro ator (sem getter de mapa).
[[maybe_unused]] constexpr std::uintptr_t RVA_GET_CURRENT_PD = 0x1B5313E;
constexpr std::uintptr_t RVA_REGISTER_ACTOR   = 0; // V28: funcao conhecida 0x1B53B52, assinatura do hook ainda nao validada (nao instalar)
constexpr std::uintptr_t RVA_ACTOR_POS        = 0x1B80044; // Vector3 em +0x2B8/+0x2C0
constexpr std::uintptr_t RVA_ACTOR_DEAD       = 0; // V28: 0x1B9ADD5 devolve Reactive<bool>, nao bool -> manter leitura via state+0xE8
constexpr std::uintptr_t RVA_ACTOR_PLAYER_ID  = 0; // ver actor_player_id(): PlayerData+0x30
constexpr std::uintptr_t RVA_CURRENT_PLAYER_ID = 0x1B506E5; // manager+0x88 state -> int
[[maybe_unused]] constexpr std::uintptr_t RVA_TEAM_PROPERTY    = 0x1B870A7; // NAO chamar: levanta NRE se pd+0xA8==0
constexpr std::uintptr_t RVA_REACTIVE_VALUE   = 0x1ECDE25;
constexpr std::uintptr_t RVA_HEALTH_VALUE     = 0; // V28: 0x1B9AB37 devolve Reactive<int>, nao int -> manter leitura via state+0x68
constexpr std::uintptr_t RVA_METADATA_INIT    = 0x13F3983;
constexpr std::uintptr_t RVA_CAMERA_MAIN      = 0x2B822F1;
constexpr std::uintptr_t RVA_CAMERA_W2S       = 0x2B81880;
constexpr std::uintptr_t RVA_CAMERA_WIDTH     = 0x2B80250;
constexpr std::uintptr_t RVA_CAMERA_HEIGHT    = 0x2B802E4;
constexpr std::uintptr_t RVA_TRANSFORM_POS    = 0x2BD059A;
constexpr std::uintptr_t RVA_WORLD_TO_LOCAL   = 0x2BD102F;
constexpr std::uintptr_t RVA_TRANSFORM_POINT  = 0x2BD1B67;
constexpr std::uintptr_t RVA_GAMEOBJ_TRANSFORM= 0x2BC30E8;
constexpr std::uintptr_t RVA_SPREAD_APPLY     = 0x1B4DB0C; // static V29: aplica cone de spread (3o arg em rdx -> r12)
constexpr std::uintptr_t RVA_SPREAD_SITE      = 0x1B4DE32; // movss xmm0,[r12+0x7C] (semi-angulo)
constexpr std::uintptr_t RVA_AIMCTRL_UPDATE   = 0x1AAB20B; // candidato (nao confirmado) do controlador de mira
constexpr std::uintptr_t RVA_AIMCTRL_LATE     = 0x1AA7BC8; // candidato (nao confirmado)
constexpr std::uintptr_t RVA_HITBOX_RAY       = 0x1A5D102;
constexpr std::uintptr_t RVA_HITBOX_THRESHOLD = 0x1A5CDC3;
constexpr std::uintptr_t RVA_FRAME_LATEUPDATE = 0x1AB06AC;
constexpr std::uintptr_t RVA_AUDIO_EVENT      = 0x1721FBB;
constexpr std::uintptr_t RVA_BOMB_UPDATE      = 0;
constexpr std::uintptr_t RVA_MATCH_MANAGER_GET_INSTANCE = 0;
constexpr std::uintptr_t RVA_MATCH_MANAGER_CTOR         = 0x17E8445; // V28 static: prologue 55 41 56 53 48 83 EC 10 48 89 FB
constexpr std::uintptr_t RVA_MATCH_START_MATCHMAKING    = 0x17E4425; // V28 static: literal 'MatchManager.StartMatchmaking() - continue' +0x11
constexpr std::uintptr_t RVA_APPLICATION_SET_TARGET_FRAMERATE = 0x2B7A2DB;
constexpr std::uintptr_t RVA_QUALITY_SET_VSYNC_COUNT = 0x2B92E53;
constexpr int kForcedRenderTargetFps = 90;
constexpr std::uintptr_t SLOT_TEAM_METHOD     = 0x31CB830; // Reactive<int>.get_Value
constexpr std::uintptr_t SLOT_STRING_METHOD   = 0x31CB870; // Reactive<string>.get_Value
constexpr std::uintptr_t SLOT_BOOL_METHOD     = 0x31CB7F8; // Reactive<bool>.get_Value
constexpr std::uintptr_t SLOT_HEALTH_METHOD   = 0x31CB830; // mesmo Reactive<int> do team
constexpr std::uintptr_t SLOT_MANAGER_PROVIDER_CLASS = 0x319F888;
// AppState/Error 8720 static diagnostics (confirmed by x86_64 disassembly).
constexpr std::uintptr_t SLOT_ERROR8720_SOURCE_CLASS = 0;
constexpr std::uintptr_t SLOT_ERROR8720_GLOBAL_CLASS = 0x319E1F8; // V28 static: lea em 0x15AE40E, cmpq $0,statics[0] confirmado; inerte ate SLOT_ERROR8720_SOURCE_CLASS existir (watcher exige os dois)

constexpr std::size_t FIELD_MANAGER_ROSTER = 0x70;
constexpr std::size_t FIELD_MANAGER_CURRENT_ID = 0x88; // objeto do id corrente (getter virtual)
constexpr std::size_t FIELD_MANAGER_HITBOX_OWNERS = 0x48;
constexpr std::size_t FIELD_IL2CPP_CLASS_STATIC_FIELDS = 0xB8;
constexpr std::size_t FIELD_PROVIDER_STATIC = 0x8;
constexpr std::size_t FIELD_PROVIDER_MANAGER = 0x30;
constexpr std::size_t FIELD_ACTOR_PLAYERDATA = 0x138;
constexpr std::size_t FIELD_ACTOR_ROOT_TRANSFORM = 0xE0;
constexpr std::size_t FIELD_ACTOR_HEAD_TRANSFORM = 0x170;
constexpr std::size_t FIELD_ACTOR_CACHED_POS = 0x2B8;
constexpr std::size_t FIELD_ACTOR_HITBOXES = 0x110;
constexpr std::size_t FIELD_PLAYERDATA_STATE = 0xA8;
constexpr std::size_t FIELD_PLAYERDATA_ID = 0x30;
constexpr std::size_t FIELD_STATE_NICKNAME = 0x30;
constexpr std::size_t FIELD_STATE_HEALTH = 0x68;
constexpr std::size_t FIELD_STATE_TEAM = 0xC8;
constexpr std::size_t FIELD_STATE_DEAD = 0xE8;
constexpr std::size_t FIELD_ACTOR_HEALTH = 0; // nao reconfirmado nesta build; actor_health fica em 0
constexpr std::size_t FIELD_HITBOX_BODYPART = 0x20;
constexpr std::size_t FIELD_HITBOX_GEOMETRY = 0x28;
constexpr std::size_t FIELD_GEOMETRY_CENTER = 0x20; // Vec3: x,y,z em 0x20/0x24/0x28
constexpr float kNativeHitboxRadius = 1.0f;        // esfera unit em espaco local (0x88f124)
constexpr std::size_t FIELD_GEOMETRY_CONFIG = 0x30;
constexpr std::size_t FIELD_GEOMETRY_TRANSFORM = 0x38;

constexpr int BODY_LOWER_LEG_L=0, BODY_LOWER_LEG_R=1, BODY_UPPER_LEG_L=2, BODY_UPPER_LEG_R=3;
constexpr int BODY_CHEST=5, BODY_HEAD=10;
constexpr std::size_t kPolicySlots=1024;
constexpr std::size_t kSoundSlots=32;
constexpr std::uint64_t kHitboxFlags=RF_HITBOX_HEAD|RF_HITBOX_CHEST|RF_HITBOX_LEGS;

bool shared_control_needs_rebuild(){
    const auto flags=__atomic_load_n(&g_waydroid_v25_shared.control.flags,__ATOMIC_RELAXED);
    const auto mode=__atomic_load_n(&g_waydroid_v25_shared.control.hitbox_mode,__ATOMIC_RELAXED);
    return (flags&RF_ESP)!=0 || (mode==0u && (flags&kHitboxFlags)!=0);
}

struct Span { void** data; std::uintptr_t length; };
struct HealthWire { std::uint64_t a; std::uint32_t b; };
struct BombUpdateWire {
    std::int32_t action; std::int32_t padding;
    std::int64_t time_a,time_b,time_c;
    std::int32_t value_a,value_b;
    Vec3 position;
    std::int32_t value_c;
    std::uint8_t flag; std::uint8_t tail[7];
};
static_assert(sizeof(BombUpdateWire)==64,"bomb wire ABI");

struct PolicyEntry { std::uintptr_t geometry=0; std::uintptr_t definition=0; float scale=1.0f; };
struct PolicyBank { PolicyEntry slots[kPolicySlots]{}; };
PolicyBank g_policy[2];
std::atomic<unsigned> g_policy_active{0};

struct SoundEvent { Vec3 world{}; std::uint64_t ms=0; };
struct SoundSlot {
    std::atomic_flag lock = ATOMIC_FLAG_INIT;
    Vec3 world{};
    std::uint64_t ms = 0;
};
SoundSlot g_sounds[kSoundSlots]{};
std::atomic<std::uint32_t> g_sound_write{0};

std::uintptr_t g_il2cpp=0;
std::atomic<void*> g_manager{nullptr};
std::atomic<void*> g_match_manager{nullptr};
std::atomic<std::int32_t> g_bomb_carrier{0};
Vec3 g_bomb_world{};
std::atomic<bool> g_bomb_planted{false};
std::atomic_flag g_rebuild_guard = ATOMIC_FLAG_INIT;
std::atomic<void**> g_error_source_field{nullptr};
std::atomic<void**> g_error_global_field{nullptr};
std::atomic_flag g_error_watch_lock = ATOMIC_FLAG_INIT;
std::atomic<bool> g_error_watch_started{false};

using GetActorsFn=Span(*)(void*,const void*);
using GetCurrentFn=void*(*)(void*,const void*);
using GetCurrentPlayerDataFn=void*(*)(void*,const void*);
using RegisterActorFn=void(*)(void*,void*,bool,const void*);
using ActorPosFn=Vec3(*)(void*,const void*);
using ActorDeadFn=bool(*)(void*,const void*);
using ActorIdFn=int(*)(void*,const void*);
using PropertyFn=void*(*)(void*,const void*);
using ReactiveIntFn=void(*)(void*,int*,const void*);
using ReactiveBoolFn=void(*)(void*,bool*,const void*);
using ReactiveObjFn=void(*)(void*,void**,const void*);
using HealthFn=void(*)(const HealthWire*,int*,const void*);
using MetadataInitFn=void(*)(void*);
using CameraMainFn=void*(*)(const void*);
using W2SFn=Vec3(*)(void*,Vec3,const void*);
using CameraIntFn=int(*)(void*,const void*);
using TransformPosFn=Vec3(*)(void*,const void*);
using WorldToLocalFn=Matrix4x4(*)(void*,const void*);
using TransformPointFn=Vec3(*)(void*,Vec3,const void*);
using GameObjectTransformFn=void*(*)(void*,const void*);
using LateUpdateFn=void(*)(void*,const void*);
using HitRayFn=bool(*)(void*,Ray,Vec3*,float*,const void*);
using HitThresholdFn=bool(*)(void*,Ray,float*,bool,const void*);
using AudioFn=void(*)(void*,void*,void*,int,const void*);
using BombFn=void(*)(void*,const BombUpdateWire*,const void*);
using UnityStaticIntSetterFn=void(*)(int);
using MatchManagerGetFn=void*(*)();
using MatchManagerCtorFn=void(*)(void*,const void*);
using MatchStartMatchmakingFn=void(*)(void*,bool,const void*);

GetActorsFn orig_get_actors=nullptr;
GetCurrentFn orig_get_current=nullptr;
RegisterActorFn orig_register_actor=nullptr;
LateUpdateFn orig_late_update=nullptr;
HitRayFn orig_hit_ray=nullptr;
HitThresholdFn orig_hit_threshold=nullptr;
AudioFn orig_audio=nullptr;
BombFn orig_bomb=nullptr;
MatchManagerCtorFn orig_match_manager_ctor=nullptr;

// Estado de partida: fora dela o runtime nao pode tocar em API gerenciada.
// A tela preta ao voltar para o lobby vinha da runtime continuar chamando
// get_actors/Transform/WorldToScreenPoint durante o teardown da cena.
std::atomic<bool> g_match_active{false};
std::atomic<std::uint64_t> g_match_last_seen_ms{0};

std::uint64_t now_ms(){ timespec ts{}; clock_gettime(CLOCK_MONOTONIC,&ts); return std::uint64_t(ts.tv_sec)*1000u+std::uint64_t(ts.tv_nsec/1000000u); }

// Varredura completa garantida a cada 3s: percorre o roster inteiro, ignora
// hint de roster, throttle, filtro de time e de distancia. Sem isso o ESP
// mostrava so os atores que apareciam no caminho do hook daquele frame.
std::uint64_t g_last_full_scan_ms=0;
bool full_scan_pending(){ return !g_last_full_scan_ms || now_ms()-g_last_full_scan_ms>=3000u; }
bool on_process_main_thread(){
    if(static_cast<pid_t>(syscall(SYS_gettid))==getpid())return true;
    char name[16]{};
    if(prctl(PR_GET_NAME,name,0,0,0)==0 && std::strstr(name,"UnityMain"))return true;
    return false;
}

template<class T> T fn(std::uintptr_t rva){ return reinterpret_cast<T>(g_il2cpp+rva); }
template<class T> T* field(void* obj,std::size_t off){ return reinterpret_cast<T*>(reinterpret_cast<std::uintptr_t>(obj)+off); }

bool plausible_ptr(const void* p){
    const auto v=reinterpret_cast<std::uintptr_t>(p);
    return v>=0x10000u && v<0x0000800000000000ull;
}
std::uint32_t current_tid(){ return static_cast<std::uint32_t>(syscall(SYS_gettid)); }
void current_thread_name(char out[16]){
    std::memset(out,0,16);
    if(prctl(PR_GET_NAME,out,0,0,0)!=0)std::snprintf(out,16,"tid-%u",current_tid());
}
std::uint64_t caller_rva_from_return(void* ret){
    const auto addr=reinterpret_cast<std::uintptr_t>(ret);
    if(!g_il2cpp||addr<g_il2cpp)return 0;
    const auto delta=addr-g_il2cpp;
    return delta<0x4000000ull?static_cast<std::uint64_t>(delta):0;
}
bool diagnostic_sample(std::uint32_t count){
    if(count<=8u)return true;
    if((count&(count-1u))==0u)return true;
    return (count%512u)==0u;
}
void status_inc(std::uint32_t& value){ __atomic_add_fetch(&value,1u,__ATOMIC_RELAXED); }
void runtime_eventf(std::uint32_t code,std::uint64_t a,std::uint64_t b,std::uint64_t c,std::uint64_t d,const char* fmt,...);
void capture_manager(void* manager,std::uint32_t source){
    if(!plausible_ptr(manager))return;
    g_manager.store(manager,std::memory_order_release);
    g_waydroid_v25_shared.status.manager=reinterpret_cast<std::uint64_t>(manager);
    g_waydroid_v25_shared.status.manager_source=source;
}

void capture_match_manager(void* manager,std::uint32_t source){
    if(!plausible_ptr(manager))return;
    void* previous=g_match_manager.exchange(manager,std::memory_order_acq_rel);
    auto& st=g_waydroid_v25_shared.status;
    st.match_manager=reinterpret_cast<std::uint64_t>(manager);
    st.match_manager_source=source;
    st.last_match_manager_ms=now_ms();
    if(previous!=manager){
        status_inc(st.match_manager_captures);
        runtime_eventf(RLC_MATCH_MANAGER,reinterpret_cast<std::uint64_t>(manager),source,st.match_manager_captures,0,
            "MATCH_MANAGER capture manager=%p source=%u captures=%u",manager,source,st.match_manager_captures);
    }
}

#ifndef WAYDROID_RUNTIME_HOST_SIM
void logi(const char* fmt,...){ va_list ap; va_start(ap,fmt); __android_log_vprint(ANDROID_LOG_INFO,"V25_X86_RUNTIME",fmt,ap); va_end(ap); }
#else
void logi(const char*,...){}
#endif

void runtime_eventf(std::uint32_t code,std::uint64_t a,std::uint64_t b,std::uint64_t c,std::uint64_t d,const char* fmt,...){
    const std::uint64_t seq=__atomic_add_fetch(&g_waydroid_v25_shared.log_write_seq,1ull,__ATOMIC_ACQ_REL);
    RuntimeLogEvent& ev=g_waydroid_v25_shared.log_events[(seq-1u)%kRuntimeLogSlots];
    __atomic_store_n(&ev.seq,0ull,__ATOMIC_RELAXED);
    ev.timestamp_ms=now_ms();
    ev.code=code;
    ev.tid=static_cast<std::uint32_t>(syscall(SYS_gettid));
    ev.a=a;ev.b=b;ev.c=c;ev.d=d;
    va_list ap;va_start(ap,fmt);std::vsnprintf(ev.text,sizeof(ev.text),fmt,ap);va_end(ap);
    __atomic_store_n(&ev.seq,seq,__ATOMIC_RELEASE);
}

void enforce_render_target_90fps(){
    // Must run on UnityMain. Do not touch the presentation settings while Unity is
    // between scenes and Camera.main is absent: the post-match transition destroys
    // and recreates the visual stack before the lobby camera becomes valid.
    // Re-apply only after a real camera exists so the 90 FPS policy cannot interfere
    // with Surface/scene teardown.
    static std::uint64_t last_apply_ms=0;
    static std::uint64_t last_defer_log_ms=0;
    static std::uint32_t apply_count=0;
    static bool vsync_off_applied=false;
    const std::uint64_t now=now_ms();
    auto set_vsync=fn<UnityStaticIntSetterFn>(RVA_QUALITY_SET_VSYNC_COUNT);
    auto set_target=fn<UnityStaticIntSetterFn>(RVA_APPLICATION_SET_TARGET_FRAMERATE);
    // Toggle do menu: RF_VSYNC_OFF liga/desliga o vSyncCount=0 em tempo real.
    const bool want_vsync_off=(__atomic_load_n(&g_waydroid_v25_shared.control.flags,__ATOMIC_RELAXED)&RF_VSYNC_OFF)!=0;
    if(!want_vsync_off){
        if(vsync_off_applied && set_vsync && set_target){
            set_vsync(1);
            set_target(-1);
            vsync_off_applied=false;
            runtime_eventf(RLC_FUNCTION,RVA_QUALITY_SET_VSYNC_COUNT,0,apply_count,0,
                "VSYNC menu toggle OFF -> vSyncCount=1 targetFrameRate=-1 applies=%u",apply_count);
        }
        return;
    }
    // vSyncCount=0 apenas durante a partida. Na troca de cena o Waydroid quebra o
    // timebase do HAL ("Choreographer: Frame time is ... in the future") e o
    // SurfaceFlinger para de apresentar: tela preta com o jogo vivo por baixo.
    if(!g_match_active.load(std::memory_order_relaxed)){
        if(vsync_off_applied && set_vsync && set_target){
            set_vsync(1);
            set_target(-1);
            vsync_off_applied=false;
            runtime_eventf(RLC_FUNCTION,RVA_QUALITY_SET_VSYNC_COUNT,RVA_APPLICATION_SET_TARGET_FRAMERATE,apply_count,0,
                "FPS90 restore on match end: vSyncCount=1 targetFrameRate=-1 applies=%u",apply_count);
        }
        return;
    }
    void* camera=fn<CameraMainFn>(RVA_CAMERA_MAIN)(nullptr);
    if(!plausible_ptr(camera)){
        if(!last_defer_log_ms || now-last_defer_log_ms>=5000u){
            last_defer_log_ms=now;
            runtime_eventf(RLC_FUNCTION,RVA_CAMERA_MAIN,0,apply_count,kForcedRenderTargetFps,
                "FPS90 deferred: Camera.main unavailable during scene transition");
        }
        return;
    }
    if(last_apply_ms && now-last_apply_ms<200u)return;
    last_apply_ms=now;
    set_vsync(0);
    set_target(kForcedRenderTargetFps);
    vsync_off_applied=true;
    ++apply_count;
    if(apply_count<=4u || (apply_count%15u)==0u){
        runtime_eventf(RLC_FUNCTION,RVA_APPLICATION_SET_TARGET_FRAMERATE,RVA_QUALITY_SET_VSYNC_COUNT,apply_count,kForcedRenderTargetFps,
            "FPS90 enforce targetFrameRate=%d vSyncCount=0 apply=%u camera=%p thread=UnityMain",kForcedRenderTargetFps,apply_count,camera);
    }
}

void log_function_sample(const char* name,std::uint32_t count,std::uint64_t caller_rva,void* self,void* result,std::uint64_t extra){
    if(!diagnostic_sample(count))return;
    char thread[16]{};current_thread_name(thread);
    g_waydroid_v25_shared.status.last_function_event_ms=now_ms();
    runtime_eventf(RLC_FUNCTION,caller_rva,reinterpret_cast<std::uint64_t>(self),reinterpret_cast<std::uint64_t>(result),extra,
        "FUNC %s count=%u caller_rva=0x%llx self=%p result=%p extra=0x%llx thread='%s' unity_main=%u",
        name,count,static_cast<unsigned long long>(caller_rva),self,result,static_cast<unsigned long long>(extra),thread,on_process_main_thread()?1u:0u);
}

void log_anomaly(const char* where,const char* what,void* a=nullptr,void* b=nullptr,std::uint64_t extra=0){
    auto& st=g_waydroid_v25_shared.status;
    status_inc(st.dependency_anomalies);
    char thread[16]{};current_thread_name(thread);
    runtime_eventf(RLC_ANOMALY,reinterpret_cast<std::uint64_t>(a),reinterpret_cast<std::uint64_t>(b),extra,st.dependency_anomalies,
        "ANOMALY where=%s what=%s a=%p b=%p extra=0x%llx count=%u thread='%s'",where,what,a,b,
        static_cast<unsigned long long>(extra),st.dependency_anomalies,thread);
}

int phdr_cb(dl_phdr_info* info,size_t,void* out){
    if(info && info->dlpi_name && std::strstr(info->dlpi_name,"libil2cpp.so")){ *reinterpret_cast<std::uintptr_t*>(out)=info->dlpi_addr; return 1; }
    return 0;
}
std::uintptr_t find_il2cpp(){ std::uintptr_t out=0; dl_iterate_phdr(phdr_cb,&out); return out; }

void* method_info(std::uintptr_t slot){
    if(!g_il2cpp || !slot) return nullptr;
    auto** p=reinterpret_cast<void**>(g_il2cpp+slot);
    // O helper IL2CPP testa o bit de tag do metadata usage e vira no-op se
    // o slot ja estiver materializado; portanto e seguro chamá-lo aqui.
    fn<MetadataInitFn>(RVA_METADATA_INIT)(p);
    return *p;
}
// Transform.get_position levanta NullReference quando o ponteiro nativo
// em Transform+0x10 e nulo (0x2BD05D6 testa isso antes de qualquer acesso).
// Exigir tambem que o ponteiro nativo seja plausivel evita chamar o getter do
// jogo sobre um Transform reciclado (0x2BD5BF6 -> raise).
bool transform_alive(void* tr){
    if(!plausible_ptr(tr)) return false;
    void* native=*field<void*>(tr,0x10);
    return plausible_ptr(native);
}
void* actor_state(void* actor){
    if(!plausible_ptr(actor)) return nullptr;
    void* pd=*field<void*>(actor,FIELD_ACTOR_PLAYERDATA);
    if(!plausible_ptr(pd)) return nullptr;
    void* state=*field<void*>(pd,FIELD_PLAYERDATA_STATE);
    return plausible_ptr(state)?state:nullptr;
}
void* state_prop(void* state,std::size_t off){
    if(!plausible_ptr(state)) return nullptr;
    void* prop=*field<void*>(state,off);
    return plausible_ptr(prop)?prop:nullptr;
}
int player_data_team(void* pd){
    if(!plausible_ptr(pd))return -1;
    // Leitura direta de PlayerData+0xA8 (state) -> state+0xC8 (Reactive<int>).
    // NAO chamar RVA_TEAM_PROPERTY (0x1B870A7): o getter levanta NRE em
    // 0x1B870BB quando PlayerData+0xA8 == 0. A leitura direta tem a mesma
    // semantica (bytes conferidos no canal) e devolve -1 (desconhecido) em vez
    // de propagar excecao gerenciada para dentro do hook.
    void* prop=state_prop(*field<void*>(pd,FIELD_PLAYERDATA_STATE),FIELD_STATE_TEAM);
    if(!prop || !SLOT_TEAM_METHOD) return -1;
    void* mi=method_info(SLOT_TEAM_METHOD); if(!mi) return -1;
    int out=-1; fn<ReactiveIntFn>(RVA_REACTIVE_VALUE)(prop,&out,mi);
    return out>=0?out:-1;
}
int actor_team(void* actor){
    if(!plausible_ptr(actor)) return -1;
    void* pd=*field<void*>(actor,FIELD_ACTOR_PLAYERDATA);
    return player_data_team(pd);
}
void* resolve_manager_from_singleton(){
    if(!g_il2cpp || !SLOT_MANAGER_PROVIDER_CLASS)return nullptr;
    auto** slot=reinterpret_cast<void**>(g_il2cpp+SLOT_MANAGER_PROVIDER_CLASS);
    fn<MetadataInitFn>(RVA_METADATA_INIT)(slot);
    void* klass=*slot; if(!plausible_ptr(klass))return nullptr;
    void* static_fields=*field<void*>(klass,FIELD_IL2CPP_CLASS_STATIC_FIELDS); if(!plausible_ptr(static_fields))return nullptr;
    void* provider=*field<void*>(static_fields,FIELD_PROVIDER_STATIC); if(!plausible_ptr(provider))return nullptr;
    void* manager=*field<void*>(provider,FIELD_PROVIDER_MANAGER); if(!plausible_ptr(manager))return nullptr;
    capture_manager(manager,4);
    return manager;
}
int actor_player_id(void* actor){
    if(!plausible_ptr(actor)) return 0;
    void* pd=*field<void*>(actor,FIELD_ACTOR_PLAYERDATA);
    if(!plausible_ptr(pd)) return 0;
    return *field<int>(pd,FIELD_PLAYERDATA_ID);
}
bool actor_world_position(void* actor,Vec3& out){
    if(!plausible_ptr(actor)) return false;
    void* tr=*field<void*>(actor,FIELD_ACTOR_ROOT_TRANSFORM);
    if(transform_alive(tr)){
        Vec3 p=fn<TransformPosFn>(RVA_TRANSFORM_POS)(tr,nullptr);
        if(std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
           std::fabs(p.x)<20000.0f&&std::fabs(p.y)<20000.0f&&std::fabs(p.z)<20000.0f){
            out=p;return true;
        }
    }
    // Ultimo recurso: cache de sync +0x2B8. Pode estar um frame atras, mas e
    // melhor que sumir com a caixa quando o Transform nao esta acessivel.
    Vec3 c{}; std::memcpy(&c,field<void>(actor,FIELD_ACTOR_CACHED_POS),sizeof(c));
    if(std::isfinite(c.x)&&std::isfinite(c.y)&&std::isfinite(c.z)&&
       std::fabs(c.x)<20000.0f&&std::fabs(c.y)<20000.0f&&std::fabs(c.z)<20000.0f&&
       !(c.x==0.0f&&c.y==0.0f&&c.z==0.0f)){out=c;return true;}
    return false;
}
bool actor_head_position(void* actor,Vec3& out){
    if(!plausible_ptr(actor)) return false;
    void* tr=*field<void*>(actor,FIELD_ACTOR_HEAD_TRANSFORM);
    if(!transform_alive(tr)) return false;
    Vec3 p=fn<TransformPosFn>(RVA_TRANSFORM_POS)(tr,nullptr);
    if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)) return false;
    out=p;return true;
}
bool actor_is_dead(void* actor){
    void* prop=state_prop(actor_state(actor),FIELD_STATE_DEAD);
    if(!prop || !SLOT_BOOL_METHOD) return false;
    void* mi=method_info(SLOT_BOOL_METHOD); if(!mi) return false;
    bool out=false; fn<ReactiveBoolFn>(RVA_REACTIVE_VALUE)(prop,&out,mi);
    return out;
}
int actor_health(void* actor){
    void* prop=state_prop(actor_state(actor),FIELD_STATE_HEALTH);
    if(!prop || !SLOT_HEALTH_METHOD) return -1;
    void* mi=method_info(SLOT_HEALTH_METHOD); if(!mi) return -1;
    int out=-1; fn<ReactiveIntFn>(RVA_REACTIVE_VALUE)(prop,&out,mi); return out;
}

void copy_managed_string_n(void* string_obj,char* out,std::size_t cap){
    if(!out||cap<2)return;
    out[0]=0; if(!string_obj) return;
    const auto* base=reinterpret_cast<const std::uint8_t*>(string_obj);
    int len=0; std::memcpy(&len,base+0x10,4); len=std::clamp(len,0,static_cast<int>(cap-1));
    const char16_t* chars=reinterpret_cast<const char16_t*>(base+0x14);
    std::size_t w=0;
    for(int i=0;i<len && w<cap-1;++i){
        std::uint32_t c=chars[i];
        if(c<0x80) out[w++]=char(c);
        else if(c<0x800 && w+2<cap){out[w++]=char(0xC0|(c>>6));out[w++]=char(0x80|(c&63));}
        else if(w+3<cap){out[w++]=char(0xE0|(c>>12));out[w++]=char(0x80|((c>>6)&63));out[w++]=char(0x80|(c&63));}
    }
    out[w]=0;
}
template<std::size_t N>
void copy_managed_string(void* string_obj,char (&out)[N]){ copy_managed_string_n(string_obj,out,N); }


void** static_value_field_from_type_slot(std::uintptr_t slot){
    if(!g_il2cpp || !slot)return nullptr;
    auto** usage=reinterpret_cast<void**>(g_il2cpp+slot);
    fn<MetadataInitFn>(RVA_METADATA_INIT)(usage);
    void* klass=*usage; if(!plausible_ptr(klass))return nullptr;
    void* static_fields=*field<void*>(klass,FIELD_IL2CPP_CLASS_STATIC_FIELDS);
    if(!plausible_ptr(static_fields))return nullptr;
    return reinterpret_cast<void**>(static_fields);
}

void* static_string_from_type_slot(std::uintptr_t slot){
    void** value_field=static_value_field_from_type_slot(slot);
    if(!value_field)return nullptr;
    void* value=__atomic_load_n(value_field,__ATOMIC_ACQUIRE);
    return plausible_ptr(value)?value:nullptr;
}

bool resolve_error_watch_fields(){
    if(g_error_source_field.load(std::memory_order_acquire) && g_error_global_field.load(std::memory_order_acquire))return true;
    void** source_field=static_value_field_from_type_slot(SLOT_ERROR8720_SOURCE_CLASS);
    void** global_field=static_value_field_from_type_slot(SLOT_ERROR8720_GLOBAL_CLASS);
    if(!source_field||!global_field)return false;
    g_error_source_field.store(source_field,std::memory_order_release);
    g_error_global_field.store(global_field,std::memory_order_release);
    auto& st=g_waydroid_v25_shared.status;
    st.error_source_field_addr=reinterpret_cast<std::uint64_t>(source_field);
    st.error_global_field_addr=reinterpret_cast<std::uint64_t>(global_field);
    st.error_watch_ready=1;
    runtime_eventf(RLC_ERROR8720_WATCH,reinterpret_cast<std::uint64_t>(source_field),reinterpret_cast<std::uint64_t>(global_field),0,0,
        "ERROR8720 watcher ready source_field=%p global_field=%p polling=1ms non-invasive",source_field,global_field);
    return true;
}

void poll_error8720_fields(std::uint64_t now){
    static std::uint64_t prev_source_ptr=0,prev_global_ptr=0;
    static char prev_source_text[384]{},prev_global_text[384]{};
    if(g_error_watch_lock.test_and_set(std::memory_order_acquire))return;
    struct Unlock { ~Unlock(){g_error_watch_lock.clear(std::memory_order_release);} } unlock;
    void** source_field=g_error_source_field.load(std::memory_order_acquire);
    void** global_field=g_error_global_field.load(std::memory_order_acquire);
    if(!source_field||!global_field)return;
    auto& st=g_waydroid_v25_shared.status;
    status_inc(st.error_watch_polls);
    st.last_error_watch_ms=now;
    void* source=__atomic_load_n(source_field,__ATOMIC_ACQUIRE);
    void* global=__atomic_load_n(global_field,__ATOMIC_ACQUIRE);
    if(!plausible_ptr(source))source=nullptr;
    if(!plausible_ptr(global))global=nullptr;
    st.error8720_source_nonnull=source?1u:0u;
    st.error8720_global_nonnull=global?1u:0u;
    st.error8720_source_ptr=reinterpret_cast<std::uint64_t>(source);
    st.error8720_global_ptr=reinterpret_cast<std::uint64_t>(global);
    st.last_error_observe_ms=now;
    if(source)copy_managed_string(source,st.error8720_source_text); else st.error8720_source_text[0]=0;
    if(global)copy_managed_string(global,st.error8720_global_text); else st.error8720_global_text[0]=0;

    const bool source_changed=prev_source_ptr!=st.error8720_source_ptr||std::strncmp(prev_source_text,st.error8720_source_text,sizeof(prev_source_text))!=0;
    const bool global_changed=prev_global_ptr!=st.error8720_global_ptr||std::strncmp(prev_global_text,st.error8720_global_text,sizeof(prev_global_text))!=0;
    if(source_changed||global_changed){status_inc(st.error_watch_changes);st.last_error_change_ms=now;}
    if(source_changed){
        runtime_eventf(RLC_ERROR8720_SOURCE,st.error8720_source_ptr,st.last_expanded_ms,st.expanded_true_ray,st.expanded_true_threshold,
            "ERROR8720 source changed nonnull=%u ptr=0x%llx text='%s' last_expanded_ms=%llu ray_exp=%u thr_exp=%u",
            st.error8720_source_nonnull,static_cast<unsigned long long>(st.error8720_source_ptr),st.error8720_source_text,
            static_cast<unsigned long long>(st.last_expanded_ms),st.expanded_true_ray,st.expanded_true_threshold);
    }
    if(global_changed){
        runtime_eventf(RLC_ERROR8720_GLOBAL,st.error8720_global_ptr,st.last_expanded_ms,st.expanded_true_ray,st.expanded_true_threshold,
            "ERROR8720 global changed nonnull=%u ptr=0x%llx text='%s' source='%s' last_expanded_ms=%llu ray_exp=%u thr_exp=%u",
            st.error8720_global_nonnull,static_cast<unsigned long long>(st.error8720_global_ptr),st.error8720_global_text,st.error8720_source_text,
            static_cast<unsigned long long>(st.last_expanded_ms),st.expanded_true_ray,st.expanded_true_threshold);
        if(global){
            const std::uint64_t delta=(st.last_expanded_ms&&now>=st.last_expanded_ms)?now-st.last_expanded_ms:~0ull;
            runtime_eventf(RLC_ERROR8720_ARMED,delta,st.calls_hit_ray,st.calls_hit_threshold,st.expanded_hits,
                "ERROR 8720 ARMED: global error became non-null; global='%s' source='%s' since_expanded_ms=%s%llu calls={ray:%u,thr:%u} expanded=%u policy=%u",
                st.error8720_global_text,st.error8720_source_text,delta==~0ull?"n/a:":"",static_cast<unsigned long long>(delta==~0ull?0:delta),
                st.calls_hit_ray,st.calls_hit_threshold,st.expanded_hits,st.policy_entries);
        }
    }
    prev_source_ptr=st.error8720_source_ptr;prev_global_ptr=st.error8720_global_ptr;
    std::snprintf(prev_source_text,sizeof(prev_source_text),"%s",st.error8720_source_text);
    std::snprintf(prev_global_text,sizeof(prev_global_text),"%s",st.error8720_global_text);
}

void observe_error8720_globals(std::uint64_t now){
    if(!g_error_source_field.load(std::memory_order_acquire)||!g_error_global_field.load(std::memory_order_acquire)){
        if(on_process_main_thread())resolve_error_watch_fields();
    }
    poll_error8720_fields(now);
}

void* error_watch_thread(void*){
    runtime_eventf(RLC_ERROR8720_WATCH,0,0,0,0,"ERROR8720 watcher thread started; waits for UnityMain to resolve static fields");
    for(;;){
        if(g_error_source_field.load(std::memory_order_acquire)&&g_error_global_field.load(std::memory_order_acquire))
            poll_error8720_fields(now_ms());
        usleep(1000);
    }
    return nullptr;
}

void start_error_watch_thread(){
    bool expected=false;
    if(!g_error_watch_started.compare_exchange_strong(expected,true,std::memory_order_acq_rel))return;
    pthread_t t{};
    const int rc=pthread_create(&t,nullptr,error_watch_thread,nullptr);
    if(rc==0)pthread_detach(t);
    else{g_error_watch_started.store(false,std::memory_order_release);runtime_eventf(RLC_RUNTIME,rc,0,0,0,"ERROR8720 watcher pthread_create failed rc=%d",rc);}
}

bool sound_store(Vec3 world,std::uint64_t ms){
    const auto idx=g_sound_write.fetch_add(1,std::memory_order_relaxed)%kSoundSlots;
    auto& slot=g_sounds[idx];
    if(slot.lock.test_and_set(std::memory_order_acquire))return false;
    slot.world=world; slot.ms=ms;
    slot.lock.clear(std::memory_order_release);
    return true;
}
bool sound_load(std::size_t idx,SoundEvent& out){
    if(idx>=kSoundSlots)return false;
    auto& slot=g_sounds[idx];
    if(slot.lock.test_and_set(std::memory_order_acquire))return false;
    out.world=slot.world;out.ms=slot.ms;
    slot.lock.clear(std::memory_order_release);
    return out.ms!=0;
}

void actor_name(void* actor,int id,char out[64]){
    out[0]=0;
    void* state=actor_state(actor);
    void* prop=state_prop(state,FIELD_STATE_NICKNAME);
    if(prop && SLOT_STRING_METHOD){
        void* mi=method_info(SLOT_STRING_METHOD);
        if(mi){void* s=nullptr; fn<ReactiveObjFn>(RVA_REACTIVE_VALUE)(prop,&s,mi); copy_managed_string_n(s,out,64);}
    }
    if(!out[0]) std::snprintf(out,64,"P%d",id);
}

std::size_t managed_array_len(void* arr){ if(!arr)return 0; return *field<std::size_t>(arr,0x18); }
void** managed_array_data(void* arr){ return arr?field<void*>(arr,0x20):nullptr; }

std::size_t policy_hash(std::uintptr_t p){ return ((p>>4)*11400714819323198485ull)&(kPolicySlots-1); }
bool policy_insert(PolicyBank& b,void* geometry,void* definition,float scale){
    if(!geometry||!definition||scale<=1.0f)return false;
    std::size_t h=policy_hash(reinterpret_cast<std::uintptr_t>(geometry));
    for(std::size_t n=0;n<kPolicySlots;++n){
        auto& e=b.slots[(h+n)&(kPolicySlots-1)];
        if(!e.geometry||e.geometry==reinterpret_cast<std::uintptr_t>(geometry)){
            e.geometry=reinterpret_cast<std::uintptr_t>(geometry);
            e.definition=reinterpret_cast<std::uintptr_t>(definition);
            e.scale=scale;
            return true;
        }
    }
    return false;
}
PolicyEntry policy_lookup(void* geometry){
    const PolicyBank& b=g_policy[g_policy_active.load(std::memory_order_acquire)&1u];
    std::size_t h=policy_hash(reinterpret_cast<std::uintptr_t>(geometry));
    for(std::size_t n=0;n<kPolicySlots;++n){
        const auto& e=b.slots[(h+n)&(kPolicySlots-1)];
        if(!e.geometry)return {};
        if(e.geometry==reinterpret_cast<std::uintptr_t>(geometry))return e;
    }
    return {};
}
bool policy_still_matches(void* geometry,const PolicyEntry& p){
    if(!plausible_ptr(geometry)||!p.geometry||p.definition<0x10000)return false;
    // Do not dereference a cached Transform pointer in the hotpath. Geometry::Ray
    // has just executed on `geometry`, so compare only the stable config identity.
    return reinterpret_cast<std::uintptr_t>(*field<void*>(geometry,FIELD_GEOMETRY_CONFIG))==p.definition;
}

bool screen_project(void* camera,Vec3 world,int height,Vec2& out,float& depth){
    Vec3 s=fn<W2SFn>(RVA_CAMERA_W2S)(camera,world,nullptr); depth=s.z; if(!std::isfinite(s.x)||!std::isfinite(s.y)||s.z<=0.01f)return false;
    out={s.x,float(height)-s.y}; return true;
}

// Camera.main some em varios estados de jogo (vivo/arma/aim); sem camera o
// overlay ficava sem projecao e sem dimensao de tela. Guarda a ultima camera
// valida e revalida o objeto pelo ponteiro de classe antes de reusar.
void* g_last_camera=nullptr;
void* g_last_camera_klass=nullptr;
void* g_seen_camera=nullptr;
void* g_seen_camera_klass=nullptr;
int g_last_cam_w=0,g_last_cam_h=0;
W2SFn orig_w2s=nullptr;
// O proprio jogo chama WorldToScreenPoint o tempo todo (HUD, markers); usar
// isso como fonte da camera viva resolve o caso em que Camera.main e nulo
// no estado vivo (arma/aim) e so existe no espectador.
Vec3 hook_w2s(void* self,Vec3 world,const void* mi){
    if(plausible_ptr(self)){g_seen_camera=self;g_seen_camera_klass=*field<void*>(self,0);}
    return orig_w2s?orig_w2s(self,world,mi):Vec3{};
}
void* resolve_camera(){
    void* c=fn<CameraMainFn>(RVA_CAMERA_MAIN)(nullptr);
    if(plausible_ptr(c)){
        g_last_camera=c;g_last_camera_klass=*field<void*>(c,0);
        return c;
    }
    for(int i=0;i<2;++i){
        void** obj=i==0?&g_last_camera:&g_seen_camera;
        void** kls=i==0?&g_last_camera_klass:&g_seen_camera_klass;
        if(plausible_ptr(*obj)&&*field<void*>(*obj,0)==*kls) return *obj;
    }
    g_last_camera=nullptr;g_last_camera_klass=nullptr;
    return nullptr;
}

// NO SPREAD: patch reversivel no site que carrega o semi-angulo do cone
// (0x1B4DE32: movss xmm0,[r12+0x7C]). Trocar por xorps xmm0,xmm0 zera o cone.
// Verifica os bytes antes e depois, entao nunca escreve em codigo inesperado.
void apply_spread_patch(bool on){
    static bool applied=false;
    if(on==applied||!g_il2cpp||!RVA_SPREAD_SITE)return;
    unsigned char* site=reinterpret_cast<unsigned char*>(g_il2cpp+RVA_SPREAD_SITE);
    const unsigned char orig[7]={0xF3,0x41,0x0F,0x10,0x44,0x24,0x7C};
    const unsigned char zero[7]={0x0F,0x57,0xC0,0x90,0x90,0x90,0x90};
    const unsigned char* expect=applied?zero:orig;
    if(std::memcmp(site,expect,7)!=0){
        log_anomaly("spread","site bytes inesperados (nao aplico)",site,nullptr,0);
        return;
    }
    const std::uintptr_t page=reinterpret_cast<std::uintptr_t>(site)&~static_cast<std::uintptr_t>(0xFFFu);
    if(syscall(SYS_mprotect,reinterpret_cast<void*>(page),0x2000,PROT_READ|PROT_WRITE|PROT_EXEC)!=0){
        log_anomaly("spread","mprotect RWX falhou",site,nullptr,static_cast<std::uint64_t>(errno));
        return;
    }
    std::memcpy(site,on?zero:orig,7);
    __builtin___clear_cache(reinterpret_cast<char*>(site),reinterpret_cast<char*>(site)+7);
    if(syscall(SYS_mprotect,reinterpret_cast<void*>(page),0x2000,PROT_READ|PROT_EXEC)!=0){
        log_anomaly("spread","mprotect restore falhou",site,nullptr,static_cast<std::uint64_t>(errno));
    }
    applied=on;
    runtime_eventf(RLC_FUNCTION,RVA_SPREAD_SITE,on?1u:0u,0,0,
        "SPREAD patch %s em 0x%llx",on?"aplicado (cone zero)":"revertido",
        static_cast<unsigned long long>(RVA_SPREAD_SITE));
}

bool install_hook(std::uintptr_t rva,void* replacement,void** original,std::uint32_t bit);
// Hooks de hitbox/audio/bomba instalados apenas quando o recurso e pedido
// (definicao mais abaixo, depois das funcoes de hook).
void ensure_feature_hooks();
// O hook de WorldToScreenPoint e instalado sob demanda: no lobby ele fica
// ausente, que e exatamente o estado em que a tela preta aparecia sem partida.
void ensure_camera_hook(){
    static bool installed=false;
    if(installed||!g_il2cpp||!RVA_CAMERA_W2S)return;
    installed=install_hook(RVA_CAMERA_W2S,reinterpret_cast<void*>(hook_w2s),
                           reinterpret_cast<void**>(&orig_w2s),HB_CAMERA);
}

RuntimeControl read_control();
void rebuild_and_publish(const Span* roster_hint=nullptr);

bool expanded_hit(void* geometry,const Ray& world_ray,float radius,Vec3* hit_point,float* hit_distance){
    if(!plausible_ptr(geometry)||!(radius>0.0f))return false;
    void* tr=*field<void*>(geometry,FIELD_GEOMETRY_TRANSFORM); if(!plausible_ptr(tr))return false;
    const Matrix4x4 m=fn<WorldToLocalFn>(RVA_WORLD_TO_LOCAL)(tr,nullptr);
    Ray local{}; local.origin=HitboxMath::multiply_point3x4(m,world_ray.origin); local.direction=HitboxMath::normalize(HitboxMath::multiply_vector(m,world_ray.direction));
    const Vec3 center=*field<Vec3>(geometry,FIELD_GEOMETRY_CENTER); float t=0.0f;
    if(!HitboxMath::intersect_sphere(local,center,radius,t))return false;
    const Vec3 lp=HitboxMath::add(local.origin,HitboxMath::mul(local.direction,t));
    const Vec3 wp=fn<TransformPointFn>(RVA_TRANSFORM_POINT)(tr,lp,nullptr);
    if(hit_point)*hit_point=wp;
    if(hit_distance)*hit_distance=HitboxMath::length(HitboxMath::sub(wp,world_ray.origin));
    return true;
}

Span hook_get_actors(void* self,const void* mi){
    const std::uint64_t caller=caller_rva_from_return(__builtin_return_address(0));
    status_inc(g_waydroid_v25_shared.status.calls_get_actors);
    const auto call_no=__atomic_load_n(&g_waydroid_v25_shared.status.calls_get_actors,__ATOMIC_RELAXED);
    capture_manager(self,1);
    Span result=orig_get_actors(self,mi);
    log_function_sample("GetActorValues",call_no,caller,self,result.data,result.length);
    if(result.length>256u)log_anomaly("GetActorValues","roster length > 256",self,result.data,result.length);
    const auto now=now_ms();
    if(shared_control_needs_rebuild() && plausible_ptr(self) && on_process_main_thread() && result.length>0 &&
       ((!g_waydroid_v25_shared.status.last_snapshot_ms || now-g_waydroid_v25_shared.status.last_snapshot_ms>120u) || full_scan_pending()))
        rebuild_and_publish(&result);
    return result;
}
void* hook_get_current(void* self,const void* mi){
    const std::uint64_t caller=caller_rva_from_return(__builtin_return_address(0));
    status_inc(g_waydroid_v25_shared.status.calls_get_current);
    const auto call_no=__atomic_load_n(&g_waydroid_v25_shared.status.calls_get_current,__ATOMIC_RELAXED);
    capture_manager(self,2);
    void* result=orig_get_current(self,mi);
    log_function_sample("GetCurrentActor",call_no,caller,self,result,0);
    const auto now=now_ms();
    if(shared_control_needs_rebuild() && plausible_ptr(self) && on_process_main_thread() &&
       ((!g_waydroid_v25_shared.status.last_snapshot_ms || now-g_waydroid_v25_shared.status.last_snapshot_ms>250u) || full_scan_pending()))
        rebuild_and_publish(nullptr);
    return result;
}
void hook_register_actor(void* self,void* actor,bool flag,const void* mi){
    const std::uint64_t caller=caller_rva_from_return(__builtin_return_address(0));
    status_inc(g_waydroid_v25_shared.status.calls_register_actor);
    const auto call_no=__atomic_load_n(&g_waydroid_v25_shared.status.calls_register_actor,__ATOMIC_RELAXED);
    runtime_eventf(RLC_BREADCRUMB,caller,reinterpret_cast<std::uint64_t>(self),reinterpret_cast<std::uint64_t>(actor),flag?1u:0u,
        "ENTER RegisterActor count=%u caller_rva=0x%llx manager=%p actor=%p flag=%u",call_no,static_cast<unsigned long long>(caller),self,actor,flag?1u:0u);
    orig_register_actor(self,actor,flag,mi);
    log_function_sample("RegisterActor.exit",call_no,caller,self,actor,flag?1u:0u);
    capture_manager(self,3);
    if(shared_control_needs_rebuild() && on_process_main_thread())
        rebuild_and_publish(nullptr);
}

bool hook_hit_ray(void* self,Ray ray,Vec3* p,float* d,const void* mi){
    auto& st=g_waydroid_v25_shared.status;
    const std::uint64_t caller=caller_rva_from_return(__builtin_return_address(0));
    st.last_ray_caller_rva=caller;
    status_inc(st.calls_hit_ray);
    const auto call_no=__atomic_load_n(&st.calls_hit_ray,__ATOMIC_RELAXED);
    const bool native=orig_hit_ray(self,ray,p,d,mi);
    if(native){
        status_inc(st.native_true_ray);
        if(diagnostic_sample(call_no)){
            runtime_eventf(RLC_RAY_DECISION,caller,reinterpret_cast<std::uint64_t>(self),st.native_true_ray,st.native_miss_ray,
                "RAY native=HIT call=%u caller_rva=0x%llx geometry=%p origin={%.3f,%.3f,%.3f} dir={%.5f,%.5f,%.5f} hit={%.3f,%.3f,%.3f} dist=%.3f config=%p transform=%p",
                call_no,static_cast<unsigned long long>(caller),self,ray.origin.x,ray.origin.y,ray.origin.z,ray.direction.x,ray.direction.y,ray.direction.z,
                p?p->x:0.0f,p?p->y:0.0f,p?p->z:0.0f,d?*d:-1.0f,
                plausible_ptr(self)?*field<void*>(self,FIELD_GEOMETRY_CONFIG):nullptr,
                plausible_ptr(self)?*field<void*>(self,FIELD_GEOMETRY_TRANSFORM):nullptr);
        }
        return true;
    }
    status_inc(st.native_miss_ray);
    const std::uint32_t mode=__atomic_load_n(&g_waydroid_v25_shared.control.hitbox_mode,__ATOMIC_RELAXED);
    if(mode!=0u){
        if(diagnostic_sample(call_no))runtime_eventf(RLC_RAY_DECISION,caller,reinterpret_cast<std::uint64_t>(self),mode,0,
            "RAY native=MISS passthrough call=%u caller_rva=0x%llx geometry=%p mode=%u",call_no,static_cast<unsigned long long>(caller),self,mode);
        return false;
    }

    const PolicyEntry policy=policy_lookup(self);
    // O raio nativo da esfera local vem da propria Geometry (+0x28); o
    // multiplicador e escala sobre ele, nao um raio absoluto. Sem isso 1.5x
    // produzia raio 1.5 (>1) e 10x idem, sem relacao com o hitbox real.
    // A policy por parte e apenas refinamento: se ela nao existir, usa o maior
    // multiplicador habilitado, para o hitbox nunca ficar inerte.
    const RuntimeControl ctl=read_control();
    float requested=policy.scale;
    if(!(requested>1.0f)||!policy_still_matches(self,policy)){
        requested=1.0f;
        if(ctl.flags&RF_HITBOX_HEAD) requested=std::max(requested,ctl.head_scale);
        if(ctl.flags&RF_HITBOX_CHEST) requested=std::max(requested,ctl.chest_scale);
        if(ctl.flags&RF_HITBOX_LEGS) requested=std::max(requested,ctl.leg_scale);
    }
    float native_radius=kNativeHitboxRadius;
    if(!std::isfinite(native_radius)||native_radius<=0.0f)native_radius=kNativeHitboxRadius;
    const float effective_scale=std::clamp(requested,1.0f,14.0f);
    const float effective_radius=native_radius*effective_scale;

    // Threshold::closest e IN/OUT: o nativo rejeita imediatamente quando
    // distance^2 > *closest. Comecar em 0 fazia o gate falhar em praticamente
    // 100% dos casos. FLT_MAX pede ao proprio metodo o menor closest valido.
    float native_closest=std::numeric_limits<float>::max();
    const bool threshold3=orig_hit_threshold && orig_hit_threshold(self,ray,&native_closest,false,nullptr);
    // Gate de threshold e apenas diagnostico: a decisao e o teste de esfera
    // expandida abaixo. Rejeitar aqui deixava o hitbox inerte quando o proprio
    // threshold nativo recusava o raio antes de chegar na esfera.
    if(!threshold3 || !std::isfinite(native_closest)){
        status_inc(st.ray_gate_threshold_fail);
        if(diagnostic_sample(call_no))runtime_eventf(RLC_RAY_DECISION,caller,reinterpret_cast<std::uint64_t>(self),st.ray_gate_threshold_fail,0,
            "RAY threshold3 unavailable call=%u caller_rva=0x%llx geometry=%p threshold3=%u closest2=%.6f (seguindo para esfera expandida)",
            call_no,static_cast<unsigned long long>(caller),self,threshold3?1u:0u,native_closest);
    } else {
        status_inc(st.ray_gate_threshold_pass);
    }

    const bool expanded=expanded_hit(self,ray,effective_radius,p,d);
    if(!expanded){
        status_inc(st.ray_expanded_math_fail);
        if(diagnostic_sample(call_no))runtime_eventf(RLC_RAY_DECISION,caller,reinterpret_cast<std::uint64_t>(self),st.ray_expanded_math_fail,0,
            "RAY gate pass but expanded math MISS call=%u caller_rva=0x%llx geometry=%p scale=%.3f closest2=%.6f math_fail=%u",
            call_no,static_cast<unsigned long long>(caller),self,effective_scale,native_closest,st.ray_expanded_math_fail);
        return false;
    }
    if((p&&!std::isfinite(p->x+p->y+p->z))||(d&&!std::isfinite(*d))){
        status_inc(st.ray_nonfinite_reject);
        runtime_eventf(RLC_ANOMALY,caller,reinterpret_cast<std::uint64_t>(self),st.ray_nonfinite_reject,0,
            "RAY reject=nonfinite call=%u caller_rva=0x%llx geometry=%p hit={%.3f,%.3f,%.3f} dist=%.3f rejects=%u",
            call_no,static_cast<unsigned long long>(caller),self,p?p->x:0.0f,p?p->y:0.0f,p?p->z:0.0f,d?*d:-1.0f,st.ray_nonfinite_reject);
        return false;
    }
    status_inc(st.expanded_hits);status_inc(st.expanded_true_ray);st.last_expanded_ms=now_ms();
    runtime_eventf(RLC_RAY_EXPANDED,reinterpret_cast<std::uint64_t>(self),st.expanded_true_ray,caller,st.policy_entries,
        "HITBOX ray gated MISS->HIT geometry=%p caller_rva=0x%llx requested=%.3f effective=%.3f native_threshold3=1 closest2=%.6f hit={%.3f,%.3f,%.3f} distance=%.3f total=%u calls=%u policy=%u config=%p transform=%p",
        self,static_cast<unsigned long long>(caller),policy.scale,effective_scale,native_closest,
        p?p->x:0.0f,p?p->y:0.0f,p?p->z:0.0f,d?*d:-1.0f,st.expanded_true_ray,st.calls_hit_ray,st.policy_entries,
        plausible_ptr(self)?*field<void*>(self,FIELD_GEOMETRY_CONFIG):nullptr,
        plausible_ptr(self)?*field<void*>(self,FIELD_GEOMETRY_TRANSFORM):nullptr);
    return true;
}
bool hook_hit_threshold(void* self,Ray ray,float* closest,bool unit_radius,const void* mi){
    auto& st=g_waydroid_v25_shared.status;
    const std::uint64_t caller=caller_rva_from_return(__builtin_return_address(0));
    st.last_threshold_caller_rva=caller;
    status_inc(st.calls_hit_threshold);
    const auto call_no=__atomic_load_n(&st.calls_hit_threshold,__ATOMIC_RELAXED);
    const bool native=orig_hit_threshold(self,ray,closest,unit_radius,mi);
    if(native)status_inc(st.native_true_threshold);
    else status_inc(st.native_miss_threshold);
    if(diagnostic_sample(call_no)){
        runtime_eventf(RLC_THRESHOLD_DECISION,caller,reinterpret_cast<std::uint64_t>(self),unit_radius?1u:0u,native?1u:0u,
            "THRESHOLD native=%s call=%u caller_rva=0x%llx geometry=%p unit_radius=%u radius=%u closest2=%.6f origin={%.3f,%.3f,%.3f} dir={%.5f,%.5f,%.5f} config=%p transform=%p",
            native?"HIT":"MISS",call_no,static_cast<unsigned long long>(caller),self,unit_radius?1u:0u,unit_radius?1u:3u,
            closest?*closest:-1.0f,ray.origin.x,ray.origin.y,ray.origin.z,ray.direction.x,ray.direction.y,ray.direction.z,
            plausible_ptr(self)?*field<void*>(self,FIELD_GEOMETRY_CONFIG):nullptr,
            plausible_ptr(self)?*field<void*>(self,FIELD_GEOMETRY_TRANSFORM):nullptr);
    }
    return native;
}

void hook_audio(void* self,void* ev,void* game_object,int channel,const void* mi){
    auto& st=g_waydroid_v25_shared.status;
    const std::uint64_t caller=caller_rva_from_return(__builtin_return_address(0));
    status_inc(st.sound_events_seen);
    const auto call_no=__atomic_load_n(&st.sound_events_seen,__ATOMIC_RELAXED);
    log_function_sample("AudioEvent",call_no,caller,self,game_object,static_cast<std::uint64_t>(static_cast<std::uint32_t>(channel)));
    Vec3 captured{}; bool have_position=false;
    // Critical hardening: when Sound ESP is disabled, do zero Unity/GameObject work.
    // When enabled, copy the position before the original dispatcher can mutate/destroy the object.
    const bool sound_enabled=(__atomic_load_n(&g_waydroid_v25_shared.control.flags,__ATOMIC_RELAXED)&RF_ESP_SOUND)!=0;
    if(sound_enabled&&game_object){
        void* tr=fn<GameObjectTransformFn>(RVA_GAMEOBJ_TRANSFORM)(game_object,nullptr);
        if(tr){captured=fn<TransformPosFn>(RVA_TRANSFORM_POS)(tr,nullptr);have_position=true;}
    }
    orig_audio(self,ev,game_object,channel,mi);
    if(!sound_enabled||!have_position){status_inc(st.sound_events_skipped);return;}
    if(sound_store(captured,now_ms()))status_inc(st.sound_events_captured);
    else status_inc(st.sound_events_skipped);
}
void hook_bomb(void* self,const BombUpdateWire* u,const void* mi){
    const std::uint64_t caller=caller_rva_from_return(__builtin_return_address(0));
    static std::uint32_t bomb_calls=0;const auto call_no=++bomb_calls;
    log_function_sample("BombUpdate.enter",call_no,caller,self,const_cast<BombUpdateWire*>(u),u?static_cast<std::uint64_t>(static_cast<std::uint32_t>(u->action)):~0ull);
    orig_bomb(self,u,mi); if(!u)return;
    switch(u->action){
        case 1:g_bomb_world=u->position;g_bomb_planted.store(true);g_bomb_carrier.store(0);break;
        case 2:case 5:g_bomb_planted.store(false);g_bomb_carrier.store(0);break;
        case 4:{int id=u->value_a>0?u->value_a:(u->value_b>0?u->value_b:u->value_c);g_bomb_carrier.store(id);}break;
        default:break;
    }
}

RuntimeControl read_control(){ RuntimeControl c{}; std::memcpy(&c,&g_waydroid_v25_shared.control,sizeof(c)); if(c.magic!=kRuntimeMagic||c.version!=kRuntimeVersion)return RuntimeControl{}; return c; }

void rebuild_and_publish(const Span* roster_hint){
    auto& diag_st=g_waydroid_v25_shared.status;
    status_inc(diag_st.rebuild_calls);
    const auto rebuild_no=__atomic_load_n(&diag_st.rebuild_calls,__ATOMIC_RELAXED);
    if(g_rebuild_guard.test_and_set(std::memory_order_acquire)){
        status_inc(diag_st.rebuild_reentrant_skips);
        if(diagnostic_sample(diag_st.rebuild_reentrant_skips))
            runtime_eventf(RLC_REBUILD,rebuild_no,diag_st.rebuild_reentrant_skips,0,0,
                "REBUILD skip=reentrant call=%u skips=%u",rebuild_no,diag_st.rebuild_reentrant_skips);
        return;
    }
    diag_st.last_rebuild_begin_ms=now_ms();
    struct RebuildGuard {
        std::uint32_t call_no;
        ~RebuildGuard(){
            auto& st=g_waydroid_v25_shared.status;st.last_rebuild_end_ms=now_ms();
            if(diagnostic_sample(call_no))runtime_eventf(RLC_REBUILD,call_no,st.last_rebuild_begin_ms,st.last_rebuild_end_ms,st.policy_entries,
                "REBUILD exit call=%u duration_ms=%llu roster=%u considered=%u actors=%u policy=%u esp_err=%d",call_no,
                static_cast<unsigned long long>(st.last_rebuild_end_ms>=st.last_rebuild_begin_ms?st.last_rebuild_end_ms-st.last_rebuild_begin_ms:0),
                st.last_roster_count,st.last_considered_count,st.last_actor_count,st.policy_entries,st.esp_error);
            g_rebuild_guard.clear(std::memory_order_release);
        }
    } rebuild_guard{rebuild_no};
    if(diagnostic_sample(rebuild_no)){
        char thread[16]{};current_thread_name(thread);
        runtime_eventf(RLC_REBUILD,rebuild_no,reinterpret_cast<std::uint64_t>(roster_hint),diag_st.control_flags,0,
            "REBUILD enter call=%u roster_hint=%p thread='%s' unity_main=%u",rebuild_no,roster_hint,thread,on_process_main_thread()?1u:0u);
    }
    RuntimeControl ctl=read_control();
    g_waydroid_v25_shared.status.control_flags=ctl.flags;
    g_waydroid_v25_shared.status.control_revision_seen=__atomic_load_n(&g_waydroid_v25_shared.control_revision,__ATOMIC_ACQUIRE);
    static std::uint64_t logged_control_revision=~0ull;
    if(logged_control_revision!=g_waydroid_v25_shared.status.control_revision_seen){
        logged_control_revision=g_waydroid_v25_shared.status.control_revision_seen;
        runtime_eventf(RLC_CONTROL,ctl.flags,logged_control_revision,ctl.hitbox_mode,0,
            "CONTROL rev=%llu flags=0x%llx mode=%u scales={head:%.3f,chest:%.3f,legs:%.3f} esp_max=%.1f",
            static_cast<unsigned long long>(logged_control_revision),static_cast<unsigned long long>(ctl.flags),ctl.hitbox_mode,ctl.head_scale,ctl.chest_scale,ctl.leg_scale,ctl.max_distance);
    }
    const bool esp_enabled=(ctl.flags&RF_ESP)!=0;
    const bool hitbox_requested=(ctl.flags&kHitboxFlags)!=0;
    // mode=1 precisa ser realmente neutro: nenhuma policy/Geometry de hitbox
    // e construida. Isso torna Native equivalente a hitbox desligado para o
    // runtime, preservando apenas o ESP caso ele esteja ativo.
    const bool hitbox_enabled=hitbox_requested && ctl.hitbox_mode==0u;
    if(hitbox_enabled||(ctl.flags&(RF_ESP_SOUND|RF_ESP_C4|RF_ESP_PLAYER_C4)))ensure_feature_hooks();
    // Ao desligar ESP e hitbox, o overlay fica sem frame novo; zera o snapshot
    // para o host nao continuar desenhando o ultimo frame indefinidamente.
    if(!esp_enabled&&!hitbox_enabled){
        __atomic_add_fetch(&g_waydroid_v25_shared.snapshot_revision,1,__ATOMIC_ACQ_REL);
        g_waydroid_v25_shared.snapshot.timestamp_ms=0;
        g_waydroid_v25_shared.snapshot.actor_count=0;
        __atomic_add_fetch(&g_waydroid_v25_shared.snapshot_revision,1,__ATOMIC_RELEASE);
        return;
    }
    static bool hitbox_was_enabled=false;
    static std::uint64_t last_policy_ms=0;
    static std::uint64_t prev_hitbox_flags=0;
    static float prev_head_scale=0.0f,prev_chest_scale=0.0f,prev_leg_scale=0.0f;
    const std::uint64_t hb_flags=ctl.flags&kHitboxFlags;
    static std::uint32_t prev_hitbox_mode=~0u;
    const bool hitbox_changed=hb_flags!=prev_hitbox_flags || ctl.hitbox_mode!=prev_hitbox_mode || ctl.head_scale!=prev_head_scale || ctl.chest_scale!=prev_chest_scale || ctl.leg_scale!=prev_leg_scale;
    prev_hitbox_flags=hb_flags;prev_head_scale=ctl.head_scale;prev_chest_scale=ctl.chest_scale;prev_leg_scale=ctl.leg_scale;
    prev_hitbox_mode=ctl.hitbox_mode;
    if(!hitbox_enabled&&hitbox_was_enabled){
        const unsigned clear_bank=(g_policy_active.load(std::memory_order_relaxed)^1u)&1u;
        g_policy[clear_bank]=PolicyBank{};
        g_policy_active.store(clear_bank,std::memory_order_release);
        last_policy_ms=0;
        g_waydroid_v25_shared.status.policy_entries=0;
        g_waydroid_v25_shared.status.hitbox_entries_seen=0;
        g_waydroid_v25_shared.status.geometry_entries_seen=0;
        g_waydroid_v25_shared.status.bodypart_mask=0;
        status_inc(g_waydroid_v25_shared.status.native_policy_clears);
        runtime_eventf(RLC_POLICY,ctl.hitbox_mode,hb_flags,g_waydroid_v25_shared.status.native_policy_clears,0,
            "POLICY clear: hitbox effective disabled mode=%u requested_flags=0x%llx clears=%u",
            ctl.hitbox_mode,static_cast<unsigned long long>(hb_flags),g_waydroid_v25_shared.status.native_policy_clears);
    }
    hitbox_was_enabled=hitbox_enabled;
    if(!esp_enabled&&!hitbox_enabled)return;
    // Fora de partida a runtime fica completamente inerte: NENHUMA chamada
    // gerenciada (get_actors/get_current/Transform/WorldToScreenPoint) no
    // lobby ou durante teardown. A deteccao de inicio de partida vem do hook de
    // get_actors, que o proprio jogo chama quando existe roster -- sondar por
    // conta propria no lobby levantava NRE dentro do hook e deixava a tela preta.
    if(!g_match_active.load(std::memory_order_relaxed) && !roster_hint) return;
    static std::uint64_t last_tick=0;
    const std::uint64_t now=now_ms();
    g_waydroid_v25_shared.status.last_frame_ms=now;
    observe_error8720_globals(now);
    const bool policy_due=hitbox_enabled&&(hitbox_changed||!last_policy_ms||now-last_policy_ms>=1000u);
    if(!esp_enabled&&hitbox_enabled&&!policy_due)return;
    const bool full_scan=esp_enabled&&full_scan_pending();
    const std::uint64_t period=full_scan?0u:(esp_enabled?33u:0u);
    if(period&&last_tick&&now-last_tick<period&&!hitbox_changed)return;
    last_tick=now;
    if(full_scan)g_last_full_scan_ms=now;

    void* manager=g_manager.load(std::memory_order_acquire);
    if(!manager&&on_process_main_thread())manager=resolve_manager_from_singleton();
    if(!manager){g_waydroid_v25_shared.status.esp_error=-201;
        if(g_match_active.load(std::memory_order_relaxed)){
            const auto last=g_match_last_seen_ms.load(std::memory_order_relaxed);
            if(last && now-last>500u)g_match_active.store(false,std::memory_order_relaxed);
        }
        log_anomaly("rebuild","manager null",nullptr,nullptr,rebuild_no);return;}
    if(!orig_get_actors){g_waydroid_v25_shared.status.esp_error=-202;log_anomaly("rebuild","orig_get_actors null",manager,nullptr,rebuild_no);return;}
    RuntimeSnapshot snap{}; snap.timestamp_ms=now;
    if(esp_enabled)ensure_camera_hook();
    void* camera=esp_enabled?resolve_camera():nullptr;
    g_waydroid_v25_shared.status.camera=reinterpret_cast<std::uint64_t>(camera);
    if(camera){
        int w=fn<CameraIntFn>(RVA_CAMERA_WIDTH)(camera,nullptr);
        int h=fn<CameraIntFn>(RVA_CAMERA_HEIGHT)(camera,nullptr);
        if(w>0&&w<16384&&h>0&&h<16384){g_last_cam_w=w;g_last_cam_h=h;}
        // Dimensao invalida (render target, camera trocada) nao pode zerar o
        // snapshot: sem largura o overlay descarta o frame inteiro.
        snap.screen_width=g_last_cam_w>0?g_last_cam_w:w;
        snap.screen_height=g_last_cam_h>0?g_last_cam_h:h;
    } else if(g_last_cam_w>0&&g_last_cam_h>0){
        snap.screen_width=g_last_cam_w;snap.screen_height=g_last_cam_h;
    }
    g_waydroid_v25_shared.status.camera_width=snap.screen_width;
    g_waydroid_v25_shared.status.camera_height=snap.screen_height;
    g_waydroid_v25_shared.status.esp_error=camera?0:-203;
    // Bloco local NAO-FATAL. Nada aqui pode abortar o rebuild: o publish do ESP
    // nao depende de local_team nem de local_pos. Se o ator local nao resolver
    // (morto, troca de cena, getter sem estado), o contexto fica desconhecido e
    // os filtros entram em passthrough; o frame e publicado do mesmo jeito.
    // Nao chamar get_current_player_data (0x1B5313E) nem get_team (0x1B870A7):
    // ambos levantam NRE quando manager+0x58 / PlayerData+0xA8 estao nulos.
    void* local=nullptr;
    if(plausible_ptr(manager) && *field<void*>(manager,FIELD_MANAGER_ROSTER) &&
       *field<void*>(manager,FIELD_MANAGER_CURRENT_ID)){
        local=orig_get_current?orig_get_current(manager,nullptr)
                              :(RVA_GET_CURRENT?fn<GetCurrentFn>(RVA_GET_CURRENT)(manager,nullptr):nullptr);
        if(!plausible_ptr(local))local=nullptr;
    }
    g_waydroid_v25_shared.status.current_actor=reinterpret_cast<std::uint64_t>(local);
    Vec3 local_pos{};
    bool local_pos_valid=false;
    bool local_team_valid=false;
    snap.local_player_id=0;
    snap.local_team=-1;
    if(local){
        if(RVA_ACTOR_PLAYER_ID) snap.local_player_id=fn<ActorIdFn>(RVA_ACTOR_PLAYER_ID)(local,nullptr);
        else snap.local_player_id=actor_player_id(local);
        // actor_world_position ja valida Transform nativo e finitude; o retorno
        // diz se a posicao do local pode ser usada como contexto de distancia.
        local_pos_valid=actor_world_position(local,local_pos);
        if(esp_enabled){
            const int lt=actor_team(local);
            if(lt>=0){snap.local_team=lt;local_team_valid=true;}
        }
    }
    if(esp_enabled&&local&&(!local_pos_valid||!local_team_valid)){
        static std::uint64_t last_local_degrade_ms=0;
        if(!last_local_degrade_ms||now-last_local_degrade_ms>=2000u){
            last_local_degrade_ms=now;
            runtime_eventf(RLC_ANOMALY,reinterpret_cast<std::uint64_t>(local),local_pos_valid?1u:0u,
                static_cast<std::uint64_t>(static_cast<std::uint32_t>(snap.local_team)),0,
                "LOCAL degrade local=%p pos_ok=%u team=%d filters=passthrough (publish continua)",
                local,local_pos_valid?1u:0u,snap.local_team);
        }
    }

    const unsigned next=(g_policy_active.load(std::memory_order_relaxed)^1u)&1u;
    // get_actors levanta excecao gerenciada se manager+0x70 for nulo; nao
    // repetir a chamada nesse estado (era um dos vetores de crash no teardown).
    Span roster{};
    // Na varredura completa o hint do chamador e ignorado: ele pode vir de uma
    // consulta parcial. Sempre le o roster inteiro do manager.
    if(roster_hint && !full_scan) roster=*roster_hint;
    else if(plausible_ptr(manager) && *field<void*>(manager,FIELD_MANAGER_ROSTER))
        roster=orig_get_actors(manager,nullptr);
    const int count=static_cast<int>(std::min<std::uintptr_t>(roster.length, 256u));
    g_waydroid_v25_shared.status.last_roster_count=static_cast<std::uint32_t>(count);
    if(count>0){
        g_match_active.store(true,std::memory_order_relaxed);
        g_match_last_seen_ms.store(now,std::memory_order_relaxed);
    }else{
        const auto last=g_match_last_seen_ms.load(std::memory_order_relaxed);
        if(!last || now-last>250u){
            // Partida encerrada (roster vazio por 3s): para de desenhar, para de
            // chamar API gerenciada e libera o caminho para o lobby.
            if(g_match_active.exchange(false,std::memory_order_relaxed)){
                // Restaura o pipeline imediatamente, ainda neste frame, porque a
                // troca de cena acontece antes do proximo LateUpdate.
                if(RVA_QUALITY_SET_VSYNC_COUNT&&RVA_APPLICATION_SET_TARGET_FRAMERATE){
                    fn<UnityStaticIntSetterFn>(RVA_QUALITY_SET_VSYNC_COUNT)(1);
                    fn<UnityStaticIntSetterFn>(RVA_APPLICATION_SET_TARGET_FRAMERATE)(-1);
                }
                __atomic_add_fetch(&g_waydroid_v25_shared.snapshot_revision,1,__ATOMIC_ACQ_REL);
                g_waydroid_v25_shared.snapshot.timestamp_ms=0;
                g_waydroid_v25_shared.snapshot.actor_count=0;
                __atomic_add_fetch(&g_waydroid_v25_shared.snapshot_revision,1,__ATOMIC_RELEASE);
                runtime_eventf(RLC_ANOMALY,0,0,0,0,"MATCH end: roster vazio, runtime entra em standby");
            }
            return;
        }
    }
    {
        static std::uint64_t last_dep_log=0;
        static void* prev_manager=nullptr;static void* prev_roster_data=nullptr;static void* prev_local=nullptr;static void* prev_camera=nullptr;static std::uintptr_t prev_len=~0ull;
        const bool changed=prev_manager!=manager||prev_roster_data!=roster.data||prev_local!=local||prev_camera!=camera||prev_len!=roster.length;
        if(changed){
            status_inc(g_waydroid_v25_shared.status.lifecycle_changes);
            runtime_eventf(RLC_LIFECYCLE,reinterpret_cast<std::uint64_t>(manager),reinterpret_cast<std::uint64_t>(roster.data),reinterpret_cast<std::uint64_t>(local),roster.length,
                "LIFECYCLE change=%u manager:%p->%p roster:%p->%p len:%llu->%llu local:%p->%p camera:%p->%p",
                g_waydroid_v25_shared.status.lifecycle_changes,prev_manager,manager,prev_roster_data,roster.data,
                static_cast<unsigned long long>(prev_len==~0ull?0:prev_len),static_cast<unsigned long long>(roster.length),prev_local,local,prev_camera,camera);
            prev_manager=manager;prev_roster_data=roster.data;prev_local=local;prev_camera=camera;prev_len=roster.length;
        }
        if(!last_dep_log||now-last_dep_log>=500u||changed){
            last_dep_log=now;g_waydroid_v25_shared.status.last_dependency_event_ms=now;
            runtime_eventf(RLC_DEPENDENCY,reinterpret_cast<std::uint64_t>(manager),reinterpret_cast<std::uint64_t>(roster.data),reinterpret_cast<std::uint64_t>(local),roster.length,
                "DEPS manager=%p source=%u plausible=%u orig_get_actors=%p orig_current=%p camera=%p local=%p roster={data:%p len:%llu capped:%d} il2cpp=%p hooks=0x%x thread_main=%u local_ok={pos:%u,team:%u}",
                manager,g_waydroid_v25_shared.status.manager_source,plausible_ptr(manager)?1u:0u,reinterpret_cast<void*>(orig_get_actors),reinterpret_cast<void*>(orig_get_current),
                camera,local,roster.data,static_cast<unsigned long long>(roster.length),count,reinterpret_cast<void*>(g_il2cpp),g_waydroid_v25_shared.status.hook_bits,on_process_main_thread()?1u:0u,
                local_pos_valid?1u:0u,local_team_valid?1u:0u);
        }
        if(roster.length&& !roster.data)log_anomaly("rebuild","roster len nonzero with null data",manager,roster.data,roster.length);
    }
    g_waydroid_v25_shared.status.last_considered_count=0;
    g_waydroid_v25_shared.status.last_projected_count=0;
    if(policy_due){
        g_waydroid_v25_shared.status.policy_entries=0;
        g_waydroid_v25_shared.status.hitbox_entries_seen=0;
        g_waydroid_v25_shared.status.geometry_entries_seen=0;
        g_waydroid_v25_shared.status.bodypart_mask=0;
    }
    // Fim de partida: manager/roster somem e os hooks de raycast ainda podem
    // tocar em Geometry liberada. Invalida o manager e zera os dois bancos.
    const bool roster_ok=plausible_ptr(manager) && plausible_ptr(roster.data) && roster.length>0;
    if(!roster_ok){
        g_policy[0]=PolicyBank{};
        g_policy[1]=PolicyBank{};
        g_policy_active.store(0,std::memory_order_release);
        last_policy_ms=0;
        g_waydroid_v25_shared.status.policy_entries=0;
        g_waydroid_v25_shared.status.hitbox_entries_seen=0;
        g_waydroid_v25_shared.status.geometry_entries_seen=0;
        g_waydroid_v25_shared.status.bodypart_mask=0;
        if(!plausible_ptr(manager)) g_manager.store(nullptr,std::memory_order_release);
    }
    // Garantia de desenho: se a primeira passada nao produzir nenhum ator
    // (filtro de time/distancia sem contexto confiavel), repetimos ignorando
    // os filtros. ESP ligado nunca publica frame vazio por causa de filtro.
    const int pass_limit = (esp_enabled&&!full_scan) ? 2 : 1;
    for(int pass=0; pass<pass_limit; ++pass){
    const bool force_all = pass==1 || full_scan;
    if(force_all && snap.actor_count>0) break;
    for(int i=0;i<count;++i){
        void* actor=roster.data?roster.data[i]:nullptr;
        if(!plausible_ptr(actor)||actor==local)continue;
        // NAO descartar por "morto": state+0xE8 nao tem semantica confirmada
        // nesta build e um falso positivo esvaziava o ESP inteiro. O ator entra
        // marcado com AF_DEAD e o overlay so muda a cor.
        const bool dead=RVA_ACTOR_DEAD?fn<ActorDeadFn>(RVA_ACTOR_DEAD)(actor,nullptr):actor_is_dead(actor);
        if(!force_all) ++g_waydroid_v25_shared.status.last_considered_count;

        Vec3 world{};
        if(!actor_world_position(actor,world))continue;
        Vec3 head_world{};
        if(!actor_head_position(actor,head_world))head_world=EspPolicy::fallback_head(world);
        Vec3 feet_world=world;
        // O ator do roster (get_actors) nao expoe array de hitboxes nesta build.
        // A hitbox do jogo percorre manager+0x48; ver o bloco de policy abaixo.
        if(!esp_enabled)continue;
        if(snap.actor_count>=kMaxRuntimeActors)break;

        const int id=RVA_ACTOR_PLAYER_ID?fn<ActorIdFn>(RVA_ACTOR_PLAYER_ID)(actor,nullptr):actor_player_id(actor);
        const int team=actor_team(actor);
        // Filtro de time so vale com contexto completo (local E ator conhecidos).
        // Sem contexto, o ator entra como desconhecido -- nunca descartamos o
        // frame inteiro por falha do getter do local.
        const auto team_decision=EspPolicy::decide_team_with_context(team,snap.local_team,ctl.team_mode,
                                                                     (ctl.flags&RF_ESP_IGNORETEAM)!=0||force_all,
                                                                     ctl.show_unknown!=0);
        const bool unknown=team_decision.unknown;
        const bool enemy=team_decision.enemy;
        if(!team_decision.keep)continue;
        // Distancia idem: sem local_pos valido o filtro vira passthrough.
        const float distance=local_pos_valid?HitboxMath::length(HitboxMath::sub(world,local_pos)):0.0f;
        if(!force_all&&(ctl.flags&RF_ESP_DISTANCE)&&!EspPolicy::distance_allows(local_pos_valid,distance,ctl.max_distance))continue;

        // O roster pode expor o mesmo player por chaves diferentes; nao duplicar.
        if(id){
            bool dup=false;
            for(std::uint32_t k=0;k<snap.actor_count;++k)
                if(snap.actors[k].player_id==id){dup=true;break;}
            if(dup)continue;
        }

        ActorSnapshot a{};
        const int health=actor_health(actor);
        a.actor=reinterpret_cast<std::uint64_t>(actor);a.player_id=id;a.team=team;a.health=health>0?health:0;
        a.flags=static_cast<std::uint32_t>(AF_VALID)|(enemy?static_cast<std::uint32_t>(AF_ENEMY):0u)|(unknown?static_cast<std::uint32_t>(AF_UNKNOWN_TEAM):0u);
        if(dead)a.flags|=AF_DEAD;
        // distance=-1 sinaliza ao host que o contexto local nao resolveu; o
        // overlay omite o HUD em vez de mostrar 0.0m enganoso.
        a.world=world;a.distance=local_pos_valid?distance:-1.0f;actor_name(actor,id,a.name);
        if(camera&&snap.screen_height>0){
            float hd=0,fd=0;
            const bool hp=screen_project(camera,head_world,snap.screen_height,a.head,hd);
            const bool fp=screen_project(camera,feet_world,snap.screen_height,a.feet,fd);
            if(hp){a.flags|=AF_HAS_HEAD;a.depth=hd;}
            if(fp)a.flags|=AF_HAS_FEET;
            if(hp&&fp)++g_waydroid_v25_shared.status.last_projected_count;
        }
        for(std::size_t si=0;si<kSoundSlots;++si){
            SoundEvent se{}; if(!sound_load(si,se))continue;
            if(!se.ms||now-se.ms>900)continue;
            if(HitboxMath::length_sq(HitboxMath::sub(se.world,a.world))<16.0f){a.flags|=AF_SOUND;a.last_sound_ms=se.ms;break;}
        }
        if(g_bomb_carrier.load(std::memory_order_relaxed)==id)a.flags|=AF_HAS_C4;
        snap.actors[snap.actor_count++]=a;
    }
    } // pass (1 = normal, 2 = sem filtros)
    if(policy_due && roster_ok){
        // Limpa o banco que vai ser preenchido ANTES dos inserts; limpar depois
        // publicava um banco vazio e derrubava a policy por um frame.
        g_policy[next]=PolicyBank{};
        // A hitbox do jogo caminha manager+0x48: cada elemento carrega o array
        // em +0x110; a entrada tem BodyPart +0x20 e Geometry +0x28.
        void* owners=*field<void*>(manager,FIELD_MANAGER_HITBOX_OWNERS);
        const std::size_t raw_on=managed_array_len(owners);
        const std::size_t on=std::min<std::size_t>(raw_on,256);
        void** odata=managed_array_data(owners);
        if(raw_on&&!odata)log_anomaly("policy","invalid hitbox owner array",manager,owners,raw_on);
        for(std::size_t oi=0;odata&&oi<on;++oi){
            void* owner=odata[oi];if(!plausible_ptr(owner))continue;
            void* hitboxes=*field<void*>(owner,FIELD_ACTOR_HITBOXES);
            if(!plausible_ptr(hitboxes))continue;
            const std::size_t raw_hn=managed_array_len(hitboxes);
            const std::size_t hn=std::min<std::size_t>(raw_hn,64);
            void** items=managed_array_data(hitboxes);
            if(raw_hn&& !items){log_anomaly("policy","invalid hitbox array",owner,hitboxes,raw_hn);continue;}
            for(std::size_t h=0;items&&h<hn;++h){
                void* entry=items[h];if(!plausible_ptr(entry))continue;
                const int part=*field<int>(entry,FIELD_HITBOX_BODYPART);
                ++g_waydroid_v25_shared.status.hitbox_entries_seen;
                if(part>=0&&part<32)g_waydroid_v25_shared.status.bodypart_mask|=(1u<<part);
                void* geo=*field<void*>(entry,FIELD_HITBOX_GEOMETRY);
                if(!plausible_ptr(geo)){log_anomaly("policy","entry Geometry null",owner,entry,static_cast<std::uint64_t>(part));continue;}
                ++g_waydroid_v25_shared.status.geometry_entries_seen;
                void* tr=*field<void*>(geo,FIELD_GEOMETRY_TRANSFORM);
                if(!tr){log_anomaly("policy","Geometry Transform null",geo,entry,static_cast<std::uint64_t>(part));continue;}
                float scale=1.0f;
                if(part==BODY_HEAD&&(ctl.flags&RF_HITBOX_HEAD))scale=ctl.head_scale;
                else if(part==BODY_CHEST&&(ctl.flags&RF_HITBOX_CHEST))scale=ctl.chest_scale;
                else if((part==BODY_LOWER_LEG_L||part==BODY_LOWER_LEG_R||part==BODY_UPPER_LEG_L||part==BODY_UPPER_LEG_R)&&(ctl.flags&RF_HITBOX_LEGS))scale=ctl.leg_scale;
                void* definition=*field<void*>(geo,FIELD_GEOMETRY_CONFIG);
                const bool inserted=policy_insert(g_policy[next],geo,definition,scale);
                if(inserted)++g_waydroid_v25_shared.status.policy_entries;
                if(scale>1.0f&&!definition)log_anomaly("policy","selected Geometry config null",geo,entry,static_cast<std::uint64_t>(part));
            }
        }
    }
    if(policy_due){
        g_policy_active.store(next,std::memory_order_release);last_policy_ms=now;
        const auto& st=g_waydroid_v25_shared.status;
        runtime_eventf(RLC_POLICY,st.policy_entries,st.hitbox_entries_seen,st.geometry_entries_seen,st.bodypart_mask,
            "POLICY publish entries=%u hitboxes=%u geometry=%u bodyparts=0x%x roster=%u considered=%u",
            st.policy_entries,st.hitbox_entries_seen,st.geometry_entries_seen,st.bodypart_mask,st.last_roster_count,st.last_considered_count);
    }
    if(!esp_enabled)return;
    snap.bomb.planted=g_bomb_planted.load()?1u:0u;snap.bomb.carrier_player_id=g_bomb_carrier.load();snap.bomb.world=g_bomb_world;
    if(camera&&snap.bomb.planted&&snap.screen_height>0)screen_project(camera,snap.bomb.world,snap.screen_height,snap.bomb.screen,snap.bomb.depth);
    __atomic_add_fetch(&g_waydroid_v25_shared.snapshot_revision,1,__ATOMIC_RELEASE);
    std::memcpy(&g_waydroid_v25_shared.snapshot,&snap,sizeof(snap));
    __atomic_add_fetch(&g_waydroid_v25_shared.snapshot_revision,1,__ATOMIC_RELEASE);
    g_waydroid_v25_shared.status.manager=reinterpret_cast<std::uint64_t>(manager);
    g_waydroid_v25_shared.status.last_actor_count=snap.actor_count;
    g_waydroid_v25_shared.status.last_snapshot_ms=now;
    ++g_waydroid_v25_shared.status.snapshot_publishes;
}


void* resolve_match_manager(){
    void* current=g_match_manager.load(std::memory_order_acquire);
    if(plausible_ptr(current))return current;
    if(!g_il2cpp || !on_process_main_thread() || !RVA_MATCH_MANAGER_GET_INSTANCE)return nullptr;
    static std::uint64_t last_attempt=0;
    const std::uint64_t now=now_ms();
    if(last_attempt && now-last_attempt<1000u)return nullptr;
    last_attempt=now;
    // O95151E6A4 has no managed parameters and returnType == O679B111CF.
    // Its disassembly materializes the MatchManager TypeInfo and tail-calls the
    // engine instance resolver. Call it only from UnityMain.
    void* resolved=fn<MatchManagerGetFn>(RVA_MATCH_MANAGER_GET_INSTANCE)();
    if(plausible_ptr(resolved))capture_match_manager(resolved,2u);
    return plausible_ptr(resolved)?resolved:nullptr;
}

void publish_match_result(const RuntimeMatchCommand& cmd,std::uint64_t command_revision,
                          RuntimeMatchCommandState state,MatchResponseCode response,
                          std::int32_t local_error,const char* message){
    RuntimeMatchResult result{};
    result.state=state;
    result.command_type=cmd.type;
    result.official_response=response;
    result.local_error=local_error;
    result.command_revision=command_revision;
    result.timestamp_ms=now_ms();
    result.match_manager=reinterpret_cast<std::uint64_t>(g_match_manager.load(std::memory_order_acquire));
    result.requested_mode=cmd.game_mode;
    result.requested_queue=cmd.queue_type;
    std::snprintf(result.message,sizeof(result.message),"%s",message?message:"");
    __atomic_add_fetch(&g_waydroid_v25_shared.match_result_revision,1ull,__ATOMIC_ACQ_REL); // odd
    std::memcpy(&g_waydroid_v25_shared.match_result,&result,sizeof(result));
    __atomic_add_fetch(&g_waydroid_v25_shared.match_result_revision,1ull,__ATOMIC_RELEASE); // even
}

void process_match_command(){
    if(!on_process_main_thread())return;
    static std::uint64_t seen_revision=0;
    const std::uint64_t revision=__atomic_load_n(&g_waydroid_v25_shared.match_command_revision,__ATOMIC_ACQUIRE);
    if(!revision || revision==seen_revision)return;
    RuntimeMatchCommand cmd{};
    std::memcpy(&cmd,&g_waydroid_v25_shared.match_command,sizeof(cmd));
    seen_revision=revision;
    auto& st=g_waydroid_v25_shared.status;
    status_inc(st.match_commands_processed);
    st.last_match_command_ms=now_ms();
    if(cmd.magic!=kRuntimeMagic || cmd.version!=kRuntimeVersion || cmd.size!=sizeof(RuntimeMatchCommand)){
        publish_match_result(cmd,revision,RuntimeMatchCommandState::Error,MatchResponseCode::Unknown,-300,"Comando Match Hub com protocolo/size invalido.");
        runtime_eventf(RLC_MATCH_COMMAND,revision,static_cast<std::uint64_t>(cmd.type),cmd.version,cmd.size,
            "MATCH_COMMAND reject protocol revision=%llu type=%u version=%u size=%u",(unsigned long long)revision,(unsigned)cmd.type,cmd.version,cmd.size);
        return;
    }
    publish_match_result(cmd,revision,RuntimeMatchCommandState::Running,MatchResponseCode::Unknown,0,"Executando no UnityMain...");
    runtime_eventf(RLC_MATCH_COMMAND,revision,static_cast<std::uint64_t>(cmd.type),static_cast<std::uint64_t>(cmd.game_mode),static_cast<std::uint64_t>(cmd.queue_type),
        "MATCH_COMMAND begin revision=%llu type=%u mode=%d queue=%d source=%d any_region=%u player=%lld room=%llu",
        (unsigned long long)revision,(unsigned)cmd.type,(int)cmd.game_mode,(int)cmd.queue_type,(int)cmd.join_source,cmd.any_region,
        (long long)cmd.player_id,(unsigned long long)cmd.room_id);

    void* manager=resolve_match_manager();
    const auto disposition=decide_match_command(cmd.type,plausible_ptr(manager));
    if(disposition==MatchCommandDisposition::NeedManager){
        publish_match_result(cmd,revision,RuntimeMatchCommandState::Error,MatchResponseCode::Unknown,-301,"MatchManager ainda nao foi capturado/resolvido.");
        runtime_eventf(RLC_MATCH_COMMAND,revision,(unsigned)cmd.type,0,0,"MATCH_COMMAND StartCurrent failed: MatchManager NULL");
        return;
    }
    if(disposition==MatchCommandDisposition::DispatchStartCurrent){
        if(!RVA_MATCH_START_MATCHMAKING){
            publish_match_result(cmd,revision,RuntimeMatchCommandState::Error,MatchResponseCode::Unknown,-302,"StartMatchmaking ainda nao reconfirmado nesta build.");
            return;
        }
        // RE: O4DF85C72A(false) is the normal fresh-start path. true is retry/continue.
        fn<MatchStartMatchmakingFn>(RVA_MATCH_START_MATCHMAKING)(manager,false,nullptr);
        status_inc(st.calls_start_matchmaking);
        status_inc(st.match_commands_dispatched);
        publish_match_result(cmd,revision,RuntimeMatchCommandState::Dispatched,MatchResponseCode::Unknown,0,
            "StartMatchmaking(false) enviado ao MatchManager oficial; aceite/rejeicao do servidor continua assincrono.");
        runtime_eventf(RLC_MATCH_COMMAND,revision,reinterpret_cast<std::uint64_t>(manager),RVA_MATCH_START_MATCHMAKING,st.calls_start_matchmaking,
            "MATCH_COMMAND StartCurrent dispatched manager=%p rva=0x%llx calls=%u",manager,(unsigned long long)RVA_MATCH_START_MATCHMAKING,st.calls_start_matchmaking);
        return;
    }

    // Enum values are confirmed, but the mode/party/community service setters are
    // intentionally not guessed. Returning BindingPending prevents a fake success
    // or a server-side rules bypass while preserving the complete command/UI bus.
    status_inc(st.match_commands_binding_pending);
    const char* detail="Binding IL2CPP ainda pendente; enum/UI/protocolo confirmados, chamada oficial nao e forjada.";
    switch(cmd.type){
        case RuntimeMatchCommandType::StartMode:
            detail="Modo/queue confirmados no metadata; setter oficial de MatchmakingParameters ainda precisa de RE antes do dispatch."; break;
        case RuntimeMatchCommandType::PartyCreate:
        case RuntimeMatchCommandType::PartyLeave:
        case RuntimeMatchCommandType::PartyInvite:
        case RuntimeMatchCommandType::PartyKick:
        case RuntimeMatchCommandType::PartyPromote:
            detail="Party UI pronta; service method oficial de create/leave/invite/kick/leader ainda esta em binding RE."; break;
        case RuntimeMatchCommandType::CommunityRefresh:
        case RuntimeMatchCommandType::CommunityJoinCode:
        case RuntimeMatchCommandType::CommunityJoinRoom:
        case RuntimeMatchCommandType::CommunityHost:
            detail="Community UI pronta; browse/join/host oficiais ainda estao em binding RE. Nenhum room/token e fabricado."; break;
        default: break;
    }
    publish_match_result(cmd,revision,RuntimeMatchCommandState::BindingPending,MatchResponseCode::Unknown,0,detail);
    runtime_eventf(RLC_MATCH_COMMAND,revision,(unsigned)cmd.type,(unsigned)cmd.game_mode,(unsigned)cmd.queue_type,
        "MATCH_COMMAND binding-pending revision=%llu type=%u mode=%d queue=%d",(unsigned long long)revision,(unsigned)cmd.type,(int)cmd.game_mode,(int)cmd.queue_type);
}

void hook_match_manager_ctor(void* self,const void* mi){
    auto& st=g_waydroid_v25_shared.status;
    status_inc(st.calls_match_manager_ctor);
    orig_match_manager_ctor(self,mi);
    capture_match_manager(self,1u);
    if(diagnostic_sample(st.calls_match_manager_ctor)){
        runtime_eventf(RLC_MATCH_MANAGER,reinterpret_cast<std::uint64_t>(self),RVA_MATCH_MANAGER_CTOR,st.calls_match_manager_ctor,0,
            "MATCH_MANAGER ctor self=%p calls=%u token=0x0600513C",self,st.calls_match_manager_ctor);
    }
}

void maybe_log_telemetry(){
    static std::uint64_t last_log=0;
    const auto now=now_ms();
    if(last_log&&now-last_log<500u)return;
    last_log=now;
    const auto& st=g_waydroid_v25_shared.status;
    runtime_eventf(RLC_TELEMETRY,st.control_flags,st.calls_hit_ray,st.calls_hit_threshold,st.expanded_hits,
        "TELEMETRY mode=%u flags=0x%llx hooks=0x%x mgr=%p source=%u current=%p camera=%p roster=%u considered=%u actors=%u proj=%u policy=%u hb=%u geo=%u mask=0x%x ray={calls:%u nT:%u nM:%u exp:%u caller:0x%llx gateP:%u gateF:%u mathF:%u nonfinite:%u} thr={calls:%u nT:%u nM:%u exp:%u caller:0x%llx} rebuild={calls:%u reentrant:%u begin:%llu end:%llu} lifecycle=%u anomalies=%u watch8720={ready:%u polls:%u changes:%u src_field:0x%llx global_field:0x%llx last:%llu change:%llu} err8720={src:%u '%s',global:%u '%s'} native_policy_clears=%u sound={seen:%u cap:%u skip:%u} esp_err=%d last_error=%d",
        g_waydroid_v25_shared.control.hitbox_mode,static_cast<unsigned long long>(st.control_flags),st.hook_bits,reinterpret_cast<void*>(st.manager),st.manager_source,
        reinterpret_cast<void*>(st.current_actor),reinterpret_cast<void*>(st.camera),st.last_roster_count,st.last_considered_count,st.last_actor_count,st.last_projected_count,
        st.policy_entries,st.hitbox_entries_seen,st.geometry_entries_seen,st.bodypart_mask,
        st.calls_hit_ray,st.native_true_ray,st.native_miss_ray,st.expanded_true_ray,static_cast<unsigned long long>(st.last_ray_caller_rva),
        st.ray_gate_threshold_pass,st.ray_gate_threshold_fail,st.ray_expanded_math_fail,st.ray_nonfinite_reject,
        st.calls_hit_threshold,st.native_true_threshold,st.native_miss_threshold,st.expanded_true_threshold,static_cast<unsigned long long>(st.last_threshold_caller_rva),
        st.rebuild_calls,st.rebuild_reentrant_skips,static_cast<unsigned long long>(st.last_rebuild_begin_ms),static_cast<unsigned long long>(st.last_rebuild_end_ms),
        st.lifecycle_changes,st.dependency_anomalies,
        st.error_watch_ready,st.error_watch_polls,st.error_watch_changes,
        static_cast<unsigned long long>(st.error_source_field_addr),static_cast<unsigned long long>(st.error_global_field_addr),
        static_cast<unsigned long long>(st.last_error_watch_ms),static_cast<unsigned long long>(st.last_error_change_ms),
        st.error8720_source_nonnull,st.error8720_source_text,st.error8720_global_nonnull,st.error8720_global_text,
        st.native_policy_clears,st.sound_events_seen,st.sound_events_captured,st.sound_events_skipped,st.esp_error,st.last_error);
    logi("telemetry hooks=0x%x flags=0x%llx mgr=%p match=%p roster=%u actors=%u policy=%u ray=%u/%u thr=%u/%u watch8720=%u/%u changes=%u anomalies=%u esp_err=%d",
         st.hook_bits,static_cast<unsigned long long>(st.control_flags),reinterpret_cast<void*>(st.manager),reinterpret_cast<void*>(st.match_manager),st.last_roster_count,st.last_actor_count,st.policy_entries,
         st.calls_hit_ray,st.expanded_true_ray,st.calls_hit_threshold,st.expanded_true_threshold,st.error_watch_ready,st.error_watch_polls,st.error_watch_changes,
         st.dependency_anomalies,st.esp_error);
}
void hook_late_update(void* self,const void* mi){
    auto& st=g_waydroid_v25_shared.status;
    const std::uint64_t caller=caller_rva_from_return(__builtin_return_address(0));
    status_inc(st.calls_late_update);
    const auto call_no=__atomic_load_n(&st.calls_late_update,__ATOMIC_RELAXED);
    if(diagnostic_sample(call_no)){
        char thread[16]{};current_thread_name(thread);
        runtime_eventf(RLC_BREADCRUMB,caller,reinterpret_cast<std::uint64_t>(self),call_no,0,
            "ENTER LateUpdate call=%u caller_rva=0x%llx self=%p thread='%s' manager=%p",call_no,static_cast<unsigned long long>(caller),self,thread,g_manager.load(std::memory_order_acquire));
    }
    orig_late_update(self,mi);
    // Recuperacao de guard: se uma excecao gerenciada escapar de um rebuild
    // (hook chamado de dentro do player loop), o flag pode ficar preso e todo
    // rebuild seguinte seria pulado como reentrante -- o publish pararia para
    // sempre. Todos os rebuilds sao main-thread, entao aqui e seguro limpar um
    // flag velho; um flag recente significa rebuild em andamento.
    if(on_process_main_thread()){
        const std::uint64_t guard_now=now_ms();
        if(g_rebuild_guard.test_and_set(std::memory_order_acquire)){
            const std::uint64_t began=st.last_rebuild_begin_ms;
            if(began && guard_now>=began && guard_now-began>1000u){
                g_rebuild_guard.clear(std::memory_order_release);
                log_anomaly("rebuild","stale rebuild guard cleared",nullptr,nullptr,guard_now-began);
            }
        }else{
            g_rebuild_guard.clear(std::memory_order_release);
        }
    }
    enforce_render_target_90fps();
    // NO SPREAD: aplica/reverte o patch do cone conforme o toggle do menu.
    apply_spread_patch((__atomic_load_n(&g_waydroid_v25_shared.control.flags,__ATOMIC_RELAXED)&RF_NO_SPREAD)!=0);
    resolve_match_manager();
    process_match_command();
    if(diagnostic_sample(call_no))runtime_eventf(RLC_FUNCTION,caller,reinterpret_cast<std::uint64_t>(self),call_no,0,
        "EXIT LateUpdate call=%u self=%p",call_no,self);
    if(!g_manager.load(std::memory_order_acquire)){
        // Fora de partida nao insistir: resolver o singleton executa metadata
        // init a cada frame, o que no lobby e desnecessario e arriscado.
        static std::uint64_t last_mgr_probe_ms=0;
        const std::uint64_t mgr_now=now_ms();
        if(!last_mgr_probe_ms || mgr_now-last_mgr_probe_ms>=1000u){
            last_mgr_probe_ms=mgr_now;
            resolve_manager_from_singleton();
        }
    }
    rebuild_and_publish(nullptr);
    observe_error8720_globals(now_ms());
    maybe_log_telemetry();
}

bool install_hook(std::uintptr_t rva,void* replacement,void** original,std::uint32_t bit){
    if(!rva || !g_il2cpp) return false;
    int rc=DobbyHook(reinterpret_cast<void*>(g_il2cpp+rva),replacement,original);
    if(rc==0){
        g_waydroid_v25_shared.status.hook_bits|=bit;
        runtime_eventf(RLC_RUNTIME,rva,bit,reinterpret_cast<std::uint64_t>(replacement),original?reinterpret_cast<std::uint64_t>(*original):0,
            "HOOK OK rva=0x%llx target=%p replacement=%p original=%p bit=0x%x hooks_now=0x%x",
            static_cast<unsigned long long>(rva),reinterpret_cast<void*>(g_il2cpp+rva),replacement,original?*original:nullptr,bit,g_waydroid_v25_shared.status.hook_bits);
    }else{g_waydroid_v25_shared.status.last_error=rc;runtime_eventf(RLC_RUNTIME,rva,bit,static_cast<std::uint64_t>(rc),0,
        "HOOK FAIL rva=0x%llx bit=0x%x rc=%d",static_cast<unsigned long long>(rva),bit,rc);}
    return rc==0;
}
void ensure_feature_hooks(){
    static bool done=false;
    if(done||!g_il2cpp)return;
    done=true;
    install_hook(RVA_HITBOX_RAY,reinterpret_cast<void*>(hook_hit_ray),reinterpret_cast<void**>(&orig_hit_ray),HB_HITBOX_A);
    install_hook(RVA_HITBOX_THRESHOLD,reinterpret_cast<void*>(hook_hit_threshold),reinterpret_cast<void**>(&orig_hit_threshold),HB_HITBOX_B);
    install_hook(RVA_AUDIO_EVENT,reinterpret_cast<void*>(hook_audio),reinterpret_cast<void**>(&orig_audio),HB_AUDIO);
    install_hook(RVA_BOMB_UPDATE,reinterpret_cast<void*>(hook_bomb),reinterpret_cast<void**>(&orig_bomb),HB_BOMB);
    install_hook(RVA_MATCH_MANAGER_CTOR,reinterpret_cast<void*>(hook_match_manager_ctor),reinterpret_cast<void**>(&orig_match_manager_ctor),HB_MATCH_MANAGER);
}
[[maybe_unused]] void* installer(void*){
    for(int i=0;i<120 && !g_il2cpp;++i){g_il2cpp=find_il2cpp();if(!g_il2cpp)usleep(250000);}
    if(!g_il2cpp){g_waydroid_v25_shared.status.last_error=-100;runtime_eventf(RLC_RUNTIME,0,0,0,0,"INSTALL FAIL: libil2cpp base not found");return nullptr;}
    g_waydroid_v25_shared.status.il2cpp_base=g_il2cpp;std::snprintf(g_waydroid_v25_shared.status.build,sizeof(g_waydroid_v25_shared.status.build),"Unity 6000.3.29f1 x86_64 v26-match-hub-fps90");
    install_hook(RVA_GET_ACTORS,reinterpret_cast<void*>(hook_get_actors),reinterpret_cast<void**>(&orig_get_actors),HB_ROSTER);
    install_hook(RVA_GET_CURRENT,reinterpret_cast<void*>(hook_get_current),reinterpret_cast<void**>(&orig_get_current),HB_CURRENT);
    install_hook(RVA_FRAME_LATEUPDATE,reinterpret_cast<void*>(hook_late_update),reinterpret_cast<void**>(&orig_late_update),HB_FRAME);
    // Hooks de hitbox/audio/bomba sao instalados sob demanda em
    // ensure_feature_hooks(), quando o recurso e ligado no menu.
    // Nao hookamos O2E0509941.Update: uma excecao gerenciada atravessando um
    // trampoline C++ de diagnostico contaminava justamente o caminho estudado.
    // O bit 0x100 agora representa o watcher nativo nao-invasivo dos globals.
    start_error_watch_thread();
    g_waydroid_v25_shared.status.hook_bits|=HB_ERROR8720_WATCH;
    runtime_eventf(RLC_DEPENDENCY,reinterpret_cast<std::uint64_t>(orig_get_actors),reinterpret_cast<std::uint64_t>(orig_hit_ray),reinterpret_cast<std::uint64_t>(orig_hit_threshold),HB_ERROR8720_WATCH,
        "INSTALL_DEPS getActors=%p getCurrent=%p register=%p lateUpdate=%p hitRay=%p threshold=%p audio=%p bomb=%p matchCtor=%p matchGetter=0x%llx startMM=0x%llx error8720Watch=non-invasive-1ms metadataInit=%p",
        reinterpret_cast<void*>(orig_get_actors),reinterpret_cast<void*>(orig_get_current),reinterpret_cast<void*>(orig_register_actor),reinterpret_cast<void*>(orig_late_update),
        reinterpret_cast<void*>(orig_hit_ray),reinterpret_cast<void*>(orig_hit_threshold),reinterpret_cast<void*>(orig_audio),reinterpret_cast<void*>(orig_bomb),reinterpret_cast<void*>(orig_match_manager_ctor),
        (unsigned long long)RVA_MATCH_MANAGER_GET_INSTANCE,(unsigned long long)RVA_MATCH_START_MATCHMAKING,reinterpret_cast<void*>(g_il2cpp+RVA_METADATA_INIT));
    runtime_eventf(RLC_RUNTIME,static_cast<std::uint64_t>(getpid()),g_il2cpp,g_waydroid_v25_shared.status.hook_bits,0,
        "RUNTIME installed pid=%d base=%p hooks=0x%x build='%s'",static_cast<int>(getpid()),reinterpret_cast<void*>(g_il2cpp),
        g_waydroid_v25_shared.status.hook_bits,g_waydroid_v25_shared.status.build);
    logi("installed pid=%d base=%p hooks=0x%x", static_cast<int>(getpid()),
         reinterpret_cast<void*>(g_il2cpp), g_waydroid_v25_shared.status.hook_bits);
    return nullptr;
}
}

extern "C" { __attribute__((visibility("default"),used)) V25Port::RuntimeSharedBlock g_waydroid_v25_shared{}; }

#ifndef WAYDROID_RUNTIME_HOST_SIM
static std::atomic<bool> g_installer_started{false};

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* key) {
    (void)vm;
    bool expected = false;
    if (g_installer_started.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        runtime_eventf(RLC_RUNTIME,static_cast<std::uint64_t>(getpid()),reinterpret_cast<std::uint64_t>(key),0,0,
            "JNI_OnLoad pid=%d key=%p; starting installer",static_cast<int>(getpid()),key);
        logi("JNI_OnLoad pid=%d key=%p; starting installer", static_cast<int>(getpid()), key);
        pthread_t thread{};
        const int rc = pthread_create(&thread, nullptr, installer, nullptr);
        if (rc == 0) {
            pthread_detach(thread);
        } else {
            g_waydroid_v25_shared.status.last_error = -200 - rc;
            runtime_eventf(RLC_RUNTIME,static_cast<std::uint64_t>(rc),0,0,0,"pthread_create failed rc=%d",rc);
            logi("pthread_create failed rc=%d", rc);
        }
    }
    return JNI_VERSION_1_6;
}
#endif
