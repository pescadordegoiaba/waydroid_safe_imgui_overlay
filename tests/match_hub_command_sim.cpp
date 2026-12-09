#include "../v25_port/match_hub_policy.hpp"
#include <cassert>
#include <iostream>
using namespace V25Port;
int main(){
    assert(decide_match_command(RuntimeMatchCommandType::StartCurrent,false)==MatchCommandDisposition::NeedManager);
    assert(decide_match_command(RuntimeMatchCommandType::StartCurrent,true)==MatchCommandDisposition::DispatchStartCurrent);
    assert(decide_match_command(RuntimeMatchCommandType::StartMode,true)==MatchCommandDisposition::BindingPending);
    assert(decide_match_command(RuntimeMatchCommandType::PartyInvite,true)==MatchCommandDisposition::BindingPending);
    assert(decide_match_command(RuntimeMatchCommandType::CommunityJoinCode,true)==MatchCommandDisposition::BindingPending);
    std::cout << "MATCH_HUB_COMMAND_SIM_V26=PASS\n";
}
