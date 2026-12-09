#pragma once
#include "runtime_protocol.hpp"
#include <cstdint>

namespace V25Port::EspPolicy {

struct TeamDecision {
    bool unknown = true;
    bool enemy = false;
    bool keep = true;
};

inline TeamDecision decide_team(std::int32_t team, std::int32_t local_team,
                                std::int32_t team_mode, bool ignore_team,
                                bool show_unknown) {
    TeamDecision d{};
    d.unknown = team < 0 || local_team < 0;
    d.enemy = !d.unknown && team != local_team;
    if (!d.unknown) {
        if (team_mode == 1 && !d.enemy) d.keep = false;       // inimigos
        if (team_mode == 2 && d.enemy) d.keep = false;        // aliados
        if (ignore_team && !d.enemy) d.keep = false;
    } else {
        // No modo Todos, team e apenas informacao decorativa. Uma falha no
        // getter nao pode zerar o ESP inteiro.
        const bool team_filter_requested = team_mode != 0 || ignore_team;
        if (team_filter_requested && !show_unknown) d.keep = false;
    }
    return d;
}

// Regra critica: publish do ESP nao pode depender de local_team. Se o time do
// ator local (ou de um ator) nao resolve, marque desconhecido e continue
// desenhando; nunca descarte o frame inteiro por falta de contexto.
inline TeamDecision decide_team_with_context(std::int32_t team, std::int32_t local_team,
                                             std::int32_t team_mode, bool ignore_team,
                                             bool show_unknown) {
    if (team < 0 || local_team < 0) {
        TeamDecision d{};
        d.unknown = true;
        d.enemy = false;
        d.keep = true;
        return d;
    }
    return decide_team(team, local_team, team_mode, ignore_team, show_unknown);
}

// Regra critica: publish do ESP nao pode depender de local_pos. Sem posicao do
// local (actor_world_position falhou ou o local esta nulo), o filtro de
// distancia fica em passthrough; caso contrario aplica o limite.
inline bool distance_allows(bool have_local_pos, float distance, float max_distance) {
    return !have_local_pos || distance <= max_distance;
}

inline Vec3 fallback_head(Vec3 root) {
    root.y += 1.68f;
    return root;
}
inline Vec3 fallback_feet(Vec3 root) {
    root.y += 0.05f;
    return root;
}

} // namespace V25Port::EspPolicy
