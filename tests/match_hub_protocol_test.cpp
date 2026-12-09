#include "../v25_port/runtime_protocol.hpp"
#include "../v25_port/match_hub.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace V25Port;
int main(){
    static_assert(kRuntimeVersion==19u);
    static_assert(static_cast<int>(MatchGameMode::Defuse)==0);
    static_assert(static_cast<int>(MatchGameMode::TeamDeathMatch)==1);
    static_assert(static_cast<int>(MatchGameMode::PVETDM)==11);
    static_assert(static_cast<int>(MatchQueueType::Custom)==0);
    static_assert(static_cast<int>(MatchQueueType::Ranked)==1);
    static_assert(static_cast<int>(MatchQueueType::Casual)==2);
    static_assert(static_cast<int>(MatchJoinSource::Matchmaking)==8);
    static_assert(static_cast<int>(MatchResponseCode::Ok)==0);
    static_assert(static_cast<int>(MatchResponseCode::TooManyMessages)==43);
    RuntimeMatchCommand cmd{};
    assert(cmd.magic==kRuntimeMagic && cmd.version==19u && cmd.size==sizeof(cmd));
    assert(std::strcmp(match_game_mode_label(MatchGameMode::TeamDeathMatch),"Team Deathmatch")==0);
    assert(std::strcmp(match_response_label(MatchResponseCode::PartyFull),"PartyFull")==0);
    RuntimeSharedBlock block{};
    assert(block.match_command.magic==kRuntimeMagic);
    assert(block.match_result.magic==kRuntimeMagic);
    assert((HB_MATCH_MANAGER & 0x200u)!=0);
    std::cout << "MATCH_HUB_PROTOCOL_V26=PASS\n";
}
