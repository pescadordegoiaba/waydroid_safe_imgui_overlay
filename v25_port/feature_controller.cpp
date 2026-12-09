#include "feature_controller.hpp"
#include <algorithm>
#include <sstream>

namespace V25Port {
namespace {
struct FeatureSpec { const char* name; const char* category; std::vector<std::string> offsets; bool implemented_runtime; };
const std::vector<FeatureSpec>& specs(){
 static const std::vector<FeatureSpec> v={
  {"Silent Aim","Mira",{"weapon.prepared_shot_ray","runtime_actor.get_position"},false},
  {"Aim Assist","Mira",{"aim_assist.parameters"},false},{"No Spread","Mira",{"weapon.spread"},false},{"Recoil","Mira",{"weapon.recoil"},false},{"Wall Shot","Mira",{"weapon.wall_shot"},false},{"Magnetic Weapon","Mira",{"runtime_actor.get_position"},false},
  {"Hitbox Head","Hitboxes",{"hitbox.raycast","hitbox.threshold_raycast","runtime_actor.hitbox_array","runtime_actor_manager.register_actor"},true},
  {"Hitbox Chest","Hitboxes",{"hitbox.raycast","hitbox.threshold_raycast","runtime_actor.hitbox_array","runtime_actor_manager.register_actor"},true},
  {"Hitbox Legs","Hitboxes",{"hitbox.raycast","hitbox.threshold_raycast","runtime_actor.hitbox_array","runtime_actor_manager.register_actor"},true},
  {"Noclip","Jogador",{"movement.noclip"},false},{"Fly","Jogador",{"movement.position"},false},{"Move Speed","Jogador",{"movement.speed"},false},{"Collision","Jogador",{"movement.collision"},false},{"God Mode","Jogador",{"player.god_mode"},false},{"Anti Freeze","Jogador",{"player.anti_freeze"},false},{"Flash","Jogador",{"player.flash"},false},{"Smoke","Jogador",{"player.smoke"},false},{"Occlusion","Jogador",{"player.occlusion"},false},
  {"ESP V2","Visual",{"runtime_actor_manager.get_actor_values","runtime_actor_manager.get_current_actor","runtime_actor_manager.get_current_player_data","runtime_actor_manager.register_actor","runtime_actor.get_position","runtime_actor.is_dead","runtime_actor.get_team","camera.world_to_screen","frame.late_update"},true},
  {"Spectator List","Visual",{"runtime_actor_manager.get_actor_values"},false},
  {"Skin Changer","Skin Changer",{"skin.catalog","skin.apply","skin.refresh"},false},
  {"Target FPS","IL2CPP Fix",{"quality.set_target_fps"},false},{"VSync","IL2CPP Fix",{"quality.set_vsync"},false},{"LOD Bias","IL2CPP Fix",{"quality.set_lod_bias"},false},{"Mipmap Limit","IL2CPP Fix",{"quality.set_mipmap_limit"},false},{"Mesh LOD","IL2CPP Fix",{"mesh.lod"},false}
 }; return v;
}
}

const char* apply_state_name(ApplyState s){switch(s){case ApplyState::Staged:return "staged";case ApplyState::MissingOffset:return "missing-offset";case ApplyState::NeedsRuntimeHook:return "needs-hook";case ApplyState::ReadyForBinding:return "ready";case ApplyState::RuntimeActive:return "runtime-active";}return "unknown";}
FeatureController::FeatureController()=default;
void FeatureController::set_runtime(RuntimeAccess a){
 const bool pid_changed=runtime_.pid!=a.pid; runtime_=std::move(a);
 BridgeAccess b; b.pid=runtime_.pid;b.read=runtime_.read;b.write=runtime_.write;bridge_.set_access(std::move(b)); if(pid_changed)bridge_.reset();
}
void FeatureController::mark_dirty(const std::string& n){if(std::find(dirty_.begin(),dirty_.end(),n)==dirty_.end())dirty_.push_back(n);}
void FeatureController::clear_dirty(){dirty_.clear();}
bool FeatureController::sync_runtime(){return bridge_.sync_control(state_);}
bool FeatureController::runtime_snapshot(RuntimeSnapshot& out){sync_runtime();return bridge_.read_snapshot(out);}
bool FeatureController::runtime_status(RuntimeStatus& out){return bridge_.read_status(out);}
bool FeatureController::runtime_log_events(std::uint64_t& cursor,std::vector<RuntimeLogEvent>& out,std::size_t max_events){return bridge_.read_log_events(cursor,out,max_events);}
bool FeatureController::send_match_command(const RuntimeMatchCommand& command){return bridge_.send_match_command(command);}
bool FeatureController::runtime_match_result(RuntimeMatchResult& out){return bridge_.read_match_result(out);}
std::vector<FeatureStatus> FeatureController::statuses() const{
 std::vector<FeatureStatus> r; RuntimeStatus rs{}; const bool active=const_cast<RuntimeBridge&>(bridge_).read_status(rs);
 for(const auto& sp:specs()){
  FeatureStatus st;st.name=sp.name;st.category=sp.category;st.required_offsets=sp.offsets;std::size_t missing=0;for(const auto& k:sp.offsets){auto*b=offsets_.find(k);if(!b||!b->resolved())++missing;}
  if(missing){st.state=ApplyState::MissingOffset;st.detail=std::to_string(missing)+" binding(s) sem RVA";}
  else if(sp.implemented_runtime&&active){st.state=ApplyState::RuntimeActive;std::ostringstream o;o<<"payload conectado; hooks=0x"<<std::hex<<rs.hook_bits;st.detail=o.str();}
  else if(sp.implemented_runtime){st.state=ApplyState::NeedsRuntimeHook;st.detail="RVA/ABI confirmados; clique em Injetar ESP/Hitbox x86_64";}
  else {st.state=ApplyState::ReadyForBinding;st.detail="fora do foco ESP/hitbox desta revisao";}
  r.push_back(std::move(st));
 }return r;
}
std::string FeatureController::summary() const{
 std::size_t resolved=offsets_.resolved_count();std::ostringstream o;o<<"x86_64: "<<resolved<<'/'<<offsets_.total_count()<<" bindings resolvidos. "<<bridge_.detail()<<". ESP/hitbox usam payload main-thread.";return o.str();
}
void FeatureController::apply_pending(){
 const bool ok=sync_runtime();if(runtime_.log)runtime_.log(ok?"V26 x86_64: controle sincronizado com runtime.":"V26 x86_64: payload ainda nao conectado; use tools/inject_v26_runtime.sh.");if(ok)clear_dirty();
}
} // namespace V25Port
