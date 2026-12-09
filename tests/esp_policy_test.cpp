#include "../v25_port/esp_policy.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace V25Port;
int main(){
    // Todos: getter de team pode falhar sem apagar o ator.
    auto d=EspPolicy::decide_team(-1,-1,0,false,false);
    assert(d.unknown && d.keep);
    // Inimigos: aliado conhecido sai; inimigo entra.
    assert(!EspPolicy::decide_team(1,1,1,false,true).keep);
    assert(EspPolicy::decide_team(2,1,1,false,true).keep);
    // Filtro solicitado + unknown oculto = rejeita.
    assert(!EspPolicy::decide_team(-1,1,1,false,false).keep);
    // Unknown explicitamente habilitado = mantem mesmo sob filtro.
    assert(EspPolicy::decide_team(-1,1,1,false,true).keep);
    // REGRA NAO-FATAL: contexto local/ator desconhecido nunca descarta o frame.
    // (era o caminho que zerava o ESP quando o local estava vivo e o getter falhava)
    assert(EspPolicy::decide_team_with_context(-1,1,1,false,false).keep);
    assert(EspPolicy::decide_team_with_context(2,-1,1,true,false).keep);
    assert(EspPolicy::decide_team_with_context(-1,-1,0,false,false).keep);
    // Contexto completo preserva o filtro normal.
    assert(!EspPolicy::decide_team_with_context(1,1,1,false,true).keep);
    assert(EspPolicy::decide_team_with_context(2,1,1,false,true).keep);
    // REGRA NAO-FATAL: sem local_pos valido o filtro de distancia e passthrough.
    assert(EspPolicy::distance_allows(false,9999.0f,250.0f));
    assert(!EspPolicy::distance_allows(true,9999.0f,250.0f));
    assert(EspPolicy::distance_allows(true,249.0f,250.0f));
    Vec3 r{2.0f,3.0f,4.0f};
    auto h=EspPolicy::fallback_head(r), f=EspPolicy::fallback_feet(r);
    assert(std::fabs(h.y-4.68f)<0.0001f && std::fabs(f.y-3.05f)<0.0001f);
    std::cout << "esp-policy-ok\n";
}
