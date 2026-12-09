// tests/runtime_publish_sim_v26.cpp
//
// Host-sim (sem root, sem Waydroid) do caminho snapshot/publish/bridge do V26.
//
// O TU inclui o runtime REAL (android_runtime/v25_runtime.cpp) com
// WAYDROID_RUNTIME_HOST_SIM, que troca JNI/android/log por stubs e mantem
// DobbyHook como no-op. Assim os testes chamam codigo de producao:
//   - rebuild_and_publish()      (v25_runtime.cpp:761)
//   - read_control()             (:759)
//   - shared_control_needs_rebuild() (:103)
//   - policy_insert/policy_lookup (:538/:552)
//   - RuntimeBridge::read_snapshot (v25_port/runtime_bridge.cpp:185)
// Nenhuma chamada em il2cpp acontece: g_manager/g_il2cpp ficam nulos e o
// rebuild para no guard -201 antes de tocar Camera/Transform.
//
// Build: tools/run_runtime_publish_sim_v26.sh
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>

#include "../android_runtime/v25_runtime.cpp"
#include "../v25_port/runtime_bridge.cpp"

namespace {

int g_fail = 0;
#define CHECK(cond) do{ if(!(cond)){ std::printf("  FAIL %s:%d  %s\n",__FILE__,__LINE__,#cond); ++g_fail; } }while(0)

using V25Port::RuntimeSharedBlock;
using V25Port::RuntimeSnapshot;
using V25Port::ActorSnapshot;
using V25Port::Vec2;
using V25Port::Vec3;

// Transcricao literal de v25_runtime.cpp:1003-1011 (bloco de publicacao ESP).
std::uint64_t publish_snapshot(const RuntimeSnapshot& snap){
    auto& sh=g_waydroid_v25_shared;
    __atomic_add_fetch(&sh.snapshot_revision,1,__ATOMIC_RELEASE); // impar
    std::memcpy(&sh.snapshot,&snap,sizeof(snap));
    __atomic_add_fetch(&sh.snapshot_revision,1,__ATOMIC_RELEASE); // par
    sh.status.last_actor_count=snap.actor_count;
    sh.status.last_snapshot_ms=snap.timestamp_ms;
    ++sh.status.snapshot_publishes;
    return __atomic_load_n(&sh.snapshot_revision,__ATOMIC_ACQUIRE);
}

void write_control(const V25Port::RuntimeControl& c){
    std::memcpy(&g_waydroid_v25_shared.control,&c,sizeof(c));
    __atomic_add_fetch(&g_waydroid_v25_shared.control_revision,1ull,__ATOMIC_RELEASE);
}

RuntimeSnapshot make_snap(std::uint64_t ts,float wx,float wy,float wz){
    RuntimeSnapshot s{};
    s.timestamp_ms=ts;
    s.screen_width=1920; s.screen_height=1080;
    s.local_player_id=7; s.local_team=1;
    s.actor_count=1;
    ActorSnapshot& a=s.actors[0];
    a.actor=0x1000; a.player_id=42; a.team=2; a.health=0;
    a.flags=V25Port::AF_VALID|V25Port::AF_ENEMY|V25Port::AF_HAS_HEAD|V25Port::AF_HAS_FEET;
    a.world={wx,wy,wz};
    a.head={812.0f,402.0f};   // projetado
    a.feet={812.0f,702.0f};
    a.depth=12.5f; a.distance=18.0f;
    std::snprintf(a.name,sizeof(a.name),"P42");
    return s;
}

// modding.cpp:3253-3260 - gate que decide se a caixa e desenhada.
bool overlay_accepts(const RuntimeSnapshot& s,std::uint64_t now,bool staleness_gate,float vh){
    if(s.actor_count==0)return false;
    const ActorSnapshot& a=s.actors[0];
    if(!(a.flags&V25Port::AF_VALID))return false;
    if(!(a.flags&V25Port::AF_HAS_HEAD)||!(a.flags&V25Port::AF_HAS_FEET))return false;
    const float h=a.feet.y-a.head.y;
    if(!std::isfinite(h)||h<4.0f||h>vh*1.5f)return false;
    if(staleness_gate && (now<s.timestamp_ms || now-s.timestamp_ms>250ull))return false; // FIX proposto
    return true;
}

V25Port::RuntimeBridge make_bridge(){
    V25Port::RuntimeBridge b; V25Port::BridgeAccess acc; acc.pid=::getpid();
    acc.read=[](std::uintptr_t x,void* out,std::size_t n){ std::memcpy(out,reinterpret_cast<void*>(x),n); return true; };
    acc.write=[](std::uintptr_t x,const void* in,std::size_t n){ std::memcpy(reinterpret_cast<void*>(x),in,n); return true; };
    b.set_access(std::move(acc)); return b;
}

void test_publish_roundtrip(){
    std::puts("[T1] publish -> bridge.read_snapshot");
    auto b=make_bridge();
    const auto rev=publish_snapshot(make_snap(1000,100.0f,0.0f,-50.0f));
    CHECK((rev&1u)==0u);
    RuntimeSnapshot out{};
    CHECK(b.read_snapshot(out));
    CHECK(out.magic==V25Port::kRuntimeMagic);
    CHECK(out.actor_count==1);
    CHECK(out.actors[0].player_id==42);
    CHECK(std::fabs(out.actors[0].world.x-100.0f)<0.001f);
    CHECK(std::fabs(out.actors[0].head.y-402.0f)<0.001f);
    CHECK((out.actors[0].flags&V25Port::AF_ENEMY)!=0);
    CHECK(g_waydroid_v25_shared.status.snapshot_publishes>=1);
}

void test_seqlock(){
    std::puts("[T2] seqlock: revisao impar (escrita em curso) e rejeitada");
    auto b=make_bridge();
    publish_snapshot(make_snap(2000,1.0f,0.0f,1.0f));
    auto& rev=g_waydroid_v25_shared.snapshot_revision;
    __atomic_add_fetch(&rev,1,__ATOMIC_RELEASE); // deixa impar = frame em escrita
    RuntimeSnapshot out{};
    CHECK(!b.read_snapshot(out));
    __atomic_add_fetch(&rev,1,__ATOMIC_RELEASE); // fecha o frame
    CHECK(b.read_snapshot(out));
}

// Reproduz o sintoma relatado sem o jogo: o runtime para de publicar
// (manager nulo -> esp_error=-201) e o overlay continua desenhando o ultimo
// frame, porque nada no lado host compara timestamp_ms com o relogio.
void test_frozen_frame(){
    std::puts("[T3] frame congelado: runtime para de publicar, overlay desenha o frame antigo");
    V25Port::RuntimeControl ctl{};
    ctl.flags=V25Port::RF_ESP|V25Port::RF_ESP_BOX;
    ctl.hitbox_mode=1;             // neutro: sem policy
    ctl.head_scale=1.0f; ctl.chest_scale=1.0f; ctl.leg_scale=1.0f;
    write_control(ctl);

    const std::uint64_t t0=100000;
    publish_snapshot(make_snap(t0,100.0f,0.0f,-50.0f));
    const auto rev_before=__atomic_load_n(&g_waydroid_v25_shared.snapshot_revision,__ATOMIC_ACQUIRE);
    const auto pubs_before=g_waydroid_v25_shared.status.snapshot_publishes;

    // Fim de partida: roster vazio -> runtime em standby. O rebuild retorna sem
    // tocar em nada (nem guard de manager, nem publish): e o comportamento que
    // evita chamada gerenciada no lobby.
    g_manager.store(nullptr);
    ctl.head_scale=1.5f;           // muda -> hitbox_changed, fura o throttle de 33ms
    write_control(ctl);
    rebuild_and_publish(nullptr);

    CHECK(__atomic_load_n(&g_waydroid_v25_shared.snapshot_revision,__ATOMIC_ACQUIRE)==rev_before);
    CHECK(g_waydroid_v25_shared.status.snapshot_publishes==pubs_before);

    auto b=make_bridge();
    RuntimeSnapshot out{};
    CHECK(b.read_snapshot(out));   // leitura "OK" de um frame velho
    CHECK(out.timestamp_ms==t0);
    CHECK(overlay_accepts(out,t0+16,false,1080.0f));  // 16ms depois: desenha
    CHECK(overlay_accepts(out,t0+5000,false,1080.0f)); // 5s depois: AINDA desenha (bug)
    CHECK(!overlay_accepts(out,t0+5000,true,1080.0f)); // com gate de staleness: descarta
}

// Ordem atual do clear pos-partida (v25_runtime.cpp:867 + 895-909 + 989 + 995-996):
// next = active^1; as insercoes vao para g_policy[next]; o "clear" tambem usa
// active^1 (== next) e zera justamente o banco recem-montado; em seguida
// g_policy_active := next (vazio).
void test_policy_clear_ordering(){
    std::puts("[T4] ordem do clear de policy no fim da partida");
    void* geo=reinterpret_cast<void*>(0x555555554000ull);
    void* def=reinterpret_cast<void*>(0x555555556000ull);

    auto run=[&](bool fixed_order){
        g_policy_active.store(0,std::memory_order_release);
        g_policy[0]=PolicyBank{}; g_policy[1]=PolicyBank{};
        const unsigned next=(g_policy_active.load()^1u)&1u;
        policy_insert(g_policy[next],geo,def,1.5f);
        const unsigned clear_bank=fixed_order ? g_policy_active.load() : ((g_policy_active.load()^1u)&1u);
        g_policy[clear_bank]=PolicyBank{};
        g_policy_active.store(next,std::memory_order_release);   // publish
        return policy_lookup(geo).scale;
    };
    // PolicyEntry{} tem scale=1.0f (default do struct), entao "nao encontrado"
    // devolve 1.0f e hook_hit_ray rejeita em policy.scale<=1.0f.
    CHECK(run(false)==1.0f);   // ordem atual: publica banco vazio -> hitbox morto
    CHECK(run(true)==1.5f);    // fix: limpa o banco ativo antigo, publica o novo
    g_policy[0]=PolicyBank{}; g_policy[1]=PolicyBank{};
    g_policy_active.store(0,std::memory_order_release);
}

// Gates de controle: shared_control_needs_rebuild() olha flags cruas, enquanto
// read_control() exige magic/version/size. Se o bloco estiver invalido, o
// rebuild e chamado mas retorna em v25_runtime.cpp:829 sem publicar.
void test_control_gate(){
    std::puts("[T5] gate de controle: needs_rebuild != read_control valido");
    V25Port::RuntimeControl bad{}; bad.flags=V25Port::RF_ESP; bad.version=V25Port::kRuntimeVersion+1u;
    write_control(bad);
    CHECK(shared_control_needs_rebuild());                 // flags cruas: pede rebuild
    const auto c=read_control();
    CHECK(c.magic==V25Port::kRuntimeMagic && c.flags==0);  // gate devolve controle vazio
    CHECK(!(c.flags&V25Port::RF_ESP));                     // -> esp_enabled=false -> sem publish
    V25Port::RuntimeControl good{};
    write_control(good);
    CHECK(read_control().version==V25Port::kRuntimeVersion);
}

// Offsets que o payload e o overlay compartilham; se algum divergir o
// locate() do bridge falha e o ESP fica "runtime nao localizado".
void test_layout(){
    std::puts("[T6] layout do bloco compartilhado");
    std::printf("  sizeof(RuntimeSharedBlock)=%zu sizeof(RuntimeSnapshot)=%zu sizeof(RuntimeStatus)=%zu sizeof(RuntimeControl)=%zu\n",
        sizeof(RuntimeSharedBlock),sizeof(RuntimeSnapshot),sizeof(V25Port::RuntimeStatus),sizeof(V25Port::RuntimeControl));
    CHECK(offsetof(RuntimeSharedBlock,control_revision)==16u);
    CHECK(offsetof(RuntimeSharedBlock,control)==24u);
    CHECK(offsetof(RuntimeSharedBlock,snapshot_revision)==offsetof(RuntimeSharedBlock,control)+sizeof(V25Port::RuntimeControl));
    CHECK(sizeof(V25Port::Vec3)==12u);
    CHECK(sizeof(ActorSnapshot)==136u);
    CHECK(V25Port::kRuntimeVersion==19u);
}

// Reproduz o sintoma "ESP so desenha quando o local esta morto": quando o local
// esta VIVO, o contexto (team/pos) pode falhar ou ficar zerado e o filtro antigo
// descartava TODOS os atores; quando morto, local==null zerava a distancia e o
// time ficava -1, e o mesmo filtro deixava passar. O fix troca descarte por
// degradacao. Aqui provamos a decisao pura de producao usada no loop.
void test_local_degrade(){
    std::puts("[T7] local vivo: contexto desconhecido degrada, nao descarta todos");
    // Distancia: local_pos invalido (0,0,0) tornava distance=|world| e rejeitava
    // todo ator com RF_ESP_DISTANCE. Agora sem posicao valida e passthrough.
    CHECK(EspPolicy::distance_allows(false,9999.0f,250.0f));
    CHECK(!EspPolicy::distance_allows(true,9999.0f,250.0f));
    // Time: local_team=-1/ator sem time + filtro ligado + show_unknown=0
    // descartava todos. Com contexto incompleto, mantem e marca desconhecido.
    auto alive_broken=EspPolicy::decide_team_with_context(-1,1,1,false,false);
    CHECK(alive_broken.keep && alive_broken.unknown);
    auto dead_null=EspPolicy::decide_team_with_context(2,-1,1,true,false);
    CHECK(dead_null.keep && dead_null.unknown);
    // Contexto completo continua filtrando como antes.
    CHECK(!EspPolicy::decide_team_with_context(1,1,1,false,true).keep);
}

// T8: reproduz o ciclo exato vivo->nada / morto->desenha com o filtro de
// distancia ligado, comparando a logica ANTIGA (runtime v26) com a NOVA.
// Antiga: distancia usava `local` (ponteiro) como condicao, nao a validade da
// posicao: local vivo mas local_pos nao resolvido => distance=|world| (ex.: 500m)
// => todo ator cai em max_distance=250. Local morto => local==null => distance=0
// => todos passam. E a assimetria que produzia o sintoma.
void test_old_distance_flip(){
    std::puts("[T8] filtro de distancia: assimetria vivo(x)/morto(ok) e correcao");
    struct A { std::int32_t team; V25Port::Vec3 w; };
    const A actors[3] = {{2,{500.0f,0.0f,0.0f}},{2,{-500.0f,0.0f,0.0f}},{2,{0.0f,0.0f,500.0f}}};
    const V25Port::Vec3 zero{};
    auto run=[&](bool old_logic,bool local_alive,bool pos_valid,std::int32_t local_team){
        int kept=0;
        for(const auto& a:actors){
            const bool has_pos   = old_logic ? local_alive : pos_valid;
            const float distance = has_pos ? V25Port::HitboxMath::length(V25Port::HitboxMath::sub(a.w,zero)) : 0.0f;
            if(old_logic){
                auto d=V25Port::EspPolicy::decide_team(a.team,local_team,0,false,true);
                if(!d.keep)continue;
                if(distance>250.0f)continue;
            } else {
                auto d=V25Port::EspPolicy::decide_team_with_context(a.team,local_team,0,false,true);
                if(!d.keep)continue;
                if(!V25Port::EspPolicy::distance_allows(pos_valid,distance,250.0f))continue;
            }
            ++kept;
        }
        return kept;
    };
    // Vivo com local_pos nao resolvido: antigo descarta tudo, novo mantem tudo.
    CHECK(run(true,true,false,1)==0);
    CHECK(run(false,true,false,1)==3);
    // Morto (local nulo): antigo ja desenhava; novo tambem (pos invalida).
    CHECK(run(true,false,false,-1)==3);
    CHECK(run(false,false,false,-1)==3);
    // Vivo com posicao valida: o filtro legittimo continua valendo (500m > 250m).
    CHECK(run(false,true,true,1)==0);
}

} // namespace

int main(){
    std::puts("runtime-publish-sim v26 (host, sem root)");
    test_layout();
    test_publish_roundtrip();
    test_seqlock();
    test_frozen_frame();
    test_policy_clear_ordering();
    test_control_gate();
    test_local_degrade();
    test_old_distance_flip();
    if(g_fail){ std::printf("RESULT: %d falha(s)\n",g_fail); return 1; }
    std::puts("RESULT: OK");
    return 0;
}