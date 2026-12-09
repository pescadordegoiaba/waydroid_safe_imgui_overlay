#pragma once

#include "runtime_protocol.hpp"

#include <array>
#include <cstdint>

namespace V25Port {

struct MatchGameModeInfo {
    MatchGameMode value;
    const char* label;
    const char* short_label;
};

inline constexpr std::array<MatchGameModeInfo, 12> kMatchGameModes{{
    {MatchGameMode::Defuse, "Defuse", "DEFUSE"},
    {MatchGameMode::TeamDeathMatch, "Team Deathmatch", "TDM"},
    {MatchGameMode::GunGame, "Gun Game", "GUNGAME"},
    {MatchGameMode::DynamicGame, "Dynamic Game", "DYNAMIC"},
    {MatchGameMode::Sharpshooter, "Sharpshooter", "SHARP"},
    {MatchGameMode::Infection, "Infection", "INFECT"},
    {MatchGameMode::Defend, "Defend", "DEFEND"},
    {MatchGameMode::FreeForAll, "Free For All", "FFA"},
    {MatchGameMode::Survival, "Survival", "SURV"},
    {MatchGameMode::Elimination, "Elimination", "ELIM"},
    {MatchGameMode::Event, "Event", "EVENT"},
    {MatchGameMode::PVETDM, "PvE TDM", "PVE"},
}};

inline const char* match_game_mode_label(MatchGameMode mode) {
    for (const auto& it : kMatchGameModes) if (it.value == mode) return it.label;
    return "Desconhecido";
}

inline const char* match_queue_type_label(MatchQueueType type) {
    switch (type) {
        case MatchQueueType::Custom: return "Custom";
        case MatchQueueType::Ranked: return "Ranked";
        case MatchQueueType::Casual: return "Casual";
        case MatchQueueType::Practice: return "Practice";
        case MatchQueueType::Training: return "Training";
        case MatchQueueType::Tutorial: return "Tutorial";
    }
    return "Desconhecido";
}

inline const char* match_join_source_label(MatchJoinSource source) {
    switch (source) {
        case MatchJoinSource::Offline: return "Offline";
        case MatchJoinSource::Host: return "Host";
        case MatchJoinSource::QuickPlay: return "QuickPlay";
        case MatchJoinSource::PlayAgain: return "PlayAgain";
        case MatchJoinSource::ProfileJoin: return "ProfileJoin";
        case MatchJoinSource::RoomCode: return "RoomCode";
        case MatchJoinSource::Browse: return "Browse";
        case MatchJoinSource::Reconnect: return "Reconnect";
        case MatchJoinSource::Matchmaking: return "Matchmaking";
    }
    return "Desconhecido";
}

inline const char* match_response_label(MatchResponseCode code) {
    switch (code) {
        case MatchResponseCode::Unknown: return "Sem resposta oficial";
        case MatchResponseCode::Ok: return "Ok";
        case MatchResponseCode::OperationDenied: return "OperationDenied";
        case MatchResponseCode::OperationInvalid: return "OperationInvalid";
        case MatchResponseCode::InternalServerError: return "InternalServerError";
        case MatchResponseCode::InvalidSessionToken: return "InvalidSessionToken";
        case MatchResponseCode::ChangeServer: return "ChangeServer";
        case MatchResponseCode::Banned: return "Banned";
        case MatchResponseCode::Maintenance: return "Maintenance";
        case MatchResponseCode::RoomIsFull: return "RoomIsFull";
        case MatchResponseCode::PlayerLevelTooLow: return "PlayerLevelTooLow";
        case MatchResponseCode::PasswordRequired: return "PasswordRequired";
        case MatchResponseCode::PasswordIncorrect: return "PasswordIncorrect";
        case MatchResponseCode::BannedFromRoom: return "BannedFromRoom";
        case MatchResponseCode::AlreadyInRoom: return "AlreadyInRoom";
        case MatchResponseCode::RoomNotFound: return "RoomNotFound";
        case MatchResponseCode::AccountNotLinked: return "AccountNotLinked";
        case MatchResponseCode::InvalidGameMode: return "InvalidGameMode";
        case MatchResponseCode::PartyBannedFromRoom: return "PartyBannedFromRoom";
        case MatchResponseCode::NotEnoughKills: return "NotEnoughKills";
        case MatchResponseCode::PingTooHigh: return "PingTooHigh";
        case MatchResponseCode::AFKPenalty: return "AFKPenalty";
        case MatchResponseCode::DeclinePenalty: return "DeclinePenalty";
        case MatchResponseCode::PartyNotAllowed: return "PartyNotAllowed";
        case MatchResponseCode::MatchmakingDisabled: return "MatchmakingDisabled";
        case MatchResponseCode::MatchmakingInProgress: return "MatchmakingInProgress";
        case MatchResponseCode::MatchmakingNotInProgress: return "MatchmakingNotInProgress";
        case MatchResponseCode::StopMatchmakingFailed: return "StopMatchmakingFailed";
        case MatchResponseCode::InactiveRankedSeason: return "InactiveRankedSeason";
        case MatchResponseCode::UserNotFound: return "UserNotFound";
        case MatchResponseCode::PartyNotFound: return "PartyNotFound";
        case MatchResponseCode::NotAContact: return "NotAContact";
        case MatchResponseCode::AlreadyAContact: return "AlreadyAContact";
        case MatchResponseCode::NotInvited: return "NotInvited";
        case MatchResponseCode::AlreadyInvited: return "AlreadyInvited";
        case MatchResponseCode::NotInParty: return "NotInParty";
        case MatchResponseCode::AlreadyInParty: return "AlreadyInParty";
        case MatchResponseCode::PendingInvite: return "PendingInvite";
        case MatchResponseCode::PartyFull: return "PartyFull";
        case MatchResponseCode::PartyEmpty: return "PartyEmpty";
        case MatchResponseCode::OfflineMemberFound: return "OfflineMemberFound";
        case MatchResponseCode::NotPartyLeader: return "NotPartyLeader";
        case MatchResponseCode::AlreadyInMatchmaking: return "AlreadyInMatchmaking";
        case MatchResponseCode::YouAreMuted: return "YouAreMuted";
        case MatchResponseCode::TooManyMessages: return "TooManyMessages";
    }
    return "Codigo desconhecido";
}

inline const char* match_command_state_label(RuntimeMatchCommandState state) {
    switch (state) {
        case RuntimeMatchCommandState::Idle: return "Idle";
        case RuntimeMatchCommandState::Pending: return "Pendente";
        case RuntimeMatchCommandState::Running: return "Executando";
        case RuntimeMatchCommandState::Dispatched: return "Enviado ao fluxo oficial";
        case RuntimeMatchCommandState::Error: return "Erro";
        case RuntimeMatchCommandState::BindingPending: return "Binding pendente";
    }
    return "Desconhecido";
}

inline const char* match_command_type_label(RuntimeMatchCommandType type) {
    switch (type) {
        case RuntimeMatchCommandType::None: return "Nenhum";
        case RuntimeMatchCommandType::StartCurrent: return "StartCurrent";
        case RuntimeMatchCommandType::StartMode: return "StartMode";
        case RuntimeMatchCommandType::PartyCreate: return "PartyCreate";
        case RuntimeMatchCommandType::PartyLeave: return "PartyLeave";
        case RuntimeMatchCommandType::PartyInvite: return "PartyInvite";
        case RuntimeMatchCommandType::PartyKick: return "PartyKick";
        case RuntimeMatchCommandType::PartyPromote: return "PartyPromote";
        case RuntimeMatchCommandType::CommunityRefresh: return "CommunityRefresh";
        case RuntimeMatchCommandType::CommunityJoinCode: return "CommunityJoinCode";
        case RuntimeMatchCommandType::CommunityJoinRoom: return "CommunityJoinRoom";
        case RuntimeMatchCommandType::CommunityHost: return "CommunityHost";
    }
    return "Desconhecido";
}

} // namespace V25Port
