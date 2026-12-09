#include "menu.hpp"
#include "match_hub.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <filesystem>
#include <string>

namespace V25Port {
namespace {

int g_page = 0;
int g_resource_section = 0;
int g_match_section = 0;
std::uint64_t g_match_log_cursor = 0;
std::vector<RuntimeLogEvent> g_match_log_cache;
char g_community_code[64]{};
char g_community_filter[96]{};
char g_community_password[64]{};
char g_community_host_name[96] = "Community Room";
char g_profile_path[512] = "profiles/criticalops-x86_64-unity6000.3.29f1.ini";

void mark(FeatureController& c, const char* name) { c.mark_dirty(name); c.sync_runtime(); }

bool nav_button(const char* label, int page) {
    const bool selected = g_page == page;
    if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    const bool clicked = ImGui::Button(label, ImVec2(-1.0f, 38.0f));
    if (selected) ImGui::PopStyleColor();
    if (clicked) g_page = page;
    return clicked;
}

void resource_tabs() {
    const char* labels[] = {"Mira", "Hitboxes", "Jogador", "Visual"};
    const float gap = 6.0f;
    const float width = (ImGui::GetContentRegionAvail().x - gap * 3.0f) / 4.0f;
    for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine(0.0f, gap);
        // Capture o estado ANTES do Button(). O clique altera g_resource_section;
        // usar o valor novo no PopStyleColor executava Pop sem Push ao trocar de aba.
        const bool selected = (g_resource_section == i);
        if (selected)
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        const bool clicked = ImGui::Button(labels[i], ImVec2(width, 36.0f));
        if (selected) ImGui::PopStyleColor();
        if (clicked) g_resource_section = i;
    }
    ImGui::Spacing();
}

void draw_mira(FeatureController& c) {
    auto& s = c.state();
    ImGui::SeparatorText("Silent Aim");
    if (ImGui::Checkbox("Silent Aim", &s.silent_aim)) mark(c, "Silent Aim");
    if (ImGui::Checkbox("Head", &s.silent_head)) mark(c, "Silent Aim");
    ImGui::SameLine(); if (ImGui::Checkbox("Body", &s.silent_body)) mark(c, "Silent Aim");
    ImGui::SameLine(); if (ImGui::Checkbox("Legs", &s.silent_legs)) mark(c, "Silent Aim");
    if (ImGui::Checkbox("Mostrar FOV", &s.silent_show_fov)) mark(c, "Silent Aim");
    if (ImGui::SliderFloat("FOV", &s.silent_fov, 1.0f, 500.0f, "%.0f px")) mark(c, "Silent Aim");
    if (ImGui::SliderFloat("Chance head", &s.silent_head_hit_chance, 0.0f, 100.0f, "%.0f%%")) mark(c, "Silent Aim");
    if (ImGui::SliderFloat("Chance body", &s.silent_body_hit_chance, 0.0f, 100.0f, "%.0f%%")) mark(c, "Silent Aim");
    if (ImGui::SliderFloat("Chance legs", &s.silent_leg_hit_chance, 0.0f, 100.0f, "%.0f%%")) mark(c, "Silent Aim");

    ImGui::SeparatorText("Aim Assist");
    if (ImGui::Checkbox("Aim Assist nativo", &s.native_aim_assist)) mark(c, "Aim Assist");
    if (ImGui::SliderFloat("Raio de aquisicao", &s.aim_assist_acquisition_radius, 0.1f, 30.0f, "%.2f")) mark(c, "Aim Assist");
    if (ImGui::SliderFloat("Slowdown", &s.aim_assist_slowdown_strength, 0.0f, 3.0f, "%.2f")) mark(c, "Aim Assist");
    if (ImGui::SliderFloat("Limite slowdown", &s.aim_assist_slowdown_limit, 0.0f, 3.0f, "%.2f")) mark(c, "Aim Assist");
    if (ImGui::SliderFloat("Magnetismo", &s.aim_assist_magnetism, 0.0f, 3.0f, "%.2f")) mark(c, "Aim Assist");
    if (ImGui::SliderFloat("Retencao", &s.aim_assist_retention, 0.0f, 3.0f, "%.2f")) mark(c, "Aim Assist");

    ImGui::SeparatorText("Arma");
    if (ImGui::Checkbox("No Spread", &s.no_spread)) mark(c, "No Spread");
    if (ImGui::SliderFloat("Reducao spread", &s.no_spread_percent, 0.0f, 100.0f, "%.0f%%")) mark(c, "No Spread");
    if (ImGui::Checkbox("Reducao recoil", &s.camera_recoil_reduction)) mark(c, "Recoil");
    if (ImGui::SliderFloat("Recoil", &s.recoil_reduction, 0.0f, 100.0f, "%.0f%%")) mark(c, "Recoil");
    if (ImGui::Checkbox("Wall Shot", &s.wall_shot)) mark(c, "Wall Shot");
    if (ImGui::Checkbox("Magnetic Weapon", &s.magnetic_weapon)) mark(c, "Magnetic Weapon");
    if (ImGui::SliderFloat("Raio magnetico", &s.magnetic_radius, 0.1f, 20.0f, "%.2f")) mark(c, "Magnetic Weapon");
    if (ImGui::SliderFloat("Velocidade magnetica", &s.magnetic_speed, 0.1f, 10.0f, "%.2f")) mark(c, "Magnetic Weapon");
}

void draw_hitboxes(FeatureController& c) {
    auto& s = c.state();
    ImGui::SeparatorText("Hitbox seguro / Error 8720");
    const char* hitbox_modes[] = {"Ray-only gated (recomendado)", "Native-only / sem expansao"};
    if (ImGui::Combo("Modo do hitbox", &s.hitbox_diag_mode, hitbox_modes, 2)) {
        mark(c, "Hitbox Head"); mark(c, "Hitbox Chest"); mark(c, "Hitbox Legs");
    }
    ImGui::TextDisabled("V23: Native e realmente neutro (sem bits/policy de hitbox) e o watcher 8720 nao hooka o Update.");
    ImGui::TextDisabled("Ray gated: Threshold nativo radius=3 usa closest IN/OUT inicializado em FLT_MAX; multiplicador vai ate 14x.");
    ImGui::SeparatorText("Head");
    if (ImGui::Checkbox("Expand head hitbox", &s.hitbox)) { if(s.hitbox&&s.hitbox_base*s.hitbox_multiplier<=1.0f)s.hitbox_multiplier=1.5f; mark(c, "Hitbox Head"); }
    if (ImGui::SliderFloat("Head base", &s.hitbox_base, 0.1f, 3.0f, "%.2f")) mark(c, "Hitbox Head");
    if (ImGui::SliderFloat("Head multiplier", &s.hitbox_multiplier, 0.1f, 14.0f, "%.2f")) mark(c, "Hitbox Head");
    ImGui::SeparatorText("Chest");
    if (ImGui::Checkbox("Expand chest hitbox", &s.chest_hitbox)) { if(s.chest_hitbox&&s.chest_hitbox_base*s.chest_hitbox_multiplier<=1.0f)s.chest_hitbox_multiplier=1.5f; mark(c, "Hitbox Chest"); }
    if (ImGui::SliderFloat("Chest base", &s.chest_hitbox_base, 0.1f, 3.0f, "%.2f")) mark(c, "Hitbox Chest");
    if (ImGui::SliderFloat("Chest multiplier", &s.chest_hitbox_multiplier, 0.1f, 14.0f, "%.2f")) mark(c, "Hitbox Chest");
    ImGui::SeparatorText("Legs");
    if (ImGui::Checkbox("Expand legs hitbox", &s.leg_hitbox)) { if(s.leg_hitbox&&s.leg_hitbox_base*s.leg_hitbox_multiplier<=1.0f)s.leg_hitbox_multiplier=1.5f; mark(c, "Hitbox Legs"); }
    if (ImGui::SliderFloat("Leg base", &s.leg_hitbox_base, 0.1f, 3.0f, "%.2f")) mark(c, "Hitbox Legs");
    if (ImGui::SliderFloat("Leg multiplier", &s.leg_hitbox_multiplier, 0.1f, 14.0f, "%.2f")) mark(c, "Hitbox Legs");
    ImGui::Spacing();
    if (ImGui::Button("Preset conservador 1.50x")) {
        s.hitbox=true; s.chest_hitbox=true; s.leg_hitbox=true;
        s.hitbox_base=s.chest_hitbox_base=s.leg_hitbox_base=1.0f;
        s.hitbox_multiplier=s.chest_hitbox_multiplier=s.leg_hitbox_multiplier=1.5f;
        mark(c, "Hitbox Head"); mark(c, "Hitbox Chest"); mark(c, "Hitbox Legs");
    }
    const float hs=s.hitbox_base*s.hitbox_multiplier, cs=s.chest_hitbox_base*s.chest_hitbox_multiplier, ls=s.leg_hitbox_base*s.leg_hitbox_multiplier;
    if ((s.hitbox&&hs<=1.0f)||(s.chest_hitbox&&cs<=1.0f)||(s.leg_hitbox&&ls<=1.0f))
        ImGui::TextColored(ImVec4(1.0f,0.72f,0.2f,1.0f), "Aviso: escala efetiva <= 1.0x nao expande a hitbox.");
}

void draw_player(FeatureController& c) {
    auto& s = c.state();
    ImGui::SeparatorText("Movimento");
    if (ImGui::Checkbox("Fly", &s.fly)) mark(c, "Fly");
    if (ImGui::SliderFloat("Fly multiplier", &s.fly_multiplier, 0.1f, 20.0f, "%.2f")) mark(c, "Fly");
    if (ImGui::Checkbox("Noclip", &s.noclip)) mark(c, "Noclip");
    if (ImGui::Checkbox("Wall phase", &s.wall_phase)) mark(c, "Noclip");
    if (ImGui::Checkbox("True fly", &s.true_fly)) mark(c, "Fly");
    if (ImGui::SliderFloat("Noclip speed", &s.noclip_speed, 0.1f, 40.0f, "%.2f")) mark(c, "Noclip");
    if (ImGui::Checkbox("Player move speed", &s.player_move_speed)) mark(c, "Move Speed");
    if (ImGui::SliderFloat("Move speed", &s.player_move_speed_value, 0.1f, 40.0f, "%.2f")) mark(c, "Move Speed");

    ImGui::SeparatorText("Estado");
    if (ImGui::Checkbox("God mode", &s.god_mode)) mark(c, "God Mode");
    if (ImGui::Checkbox("Anti freeze", &s.anti_freeze)) mark(c, "Anti Freeze");
    if (ImGui::Checkbox("Anti kick", &s.anti_kick)) mark(c, "Anti Kick");
    if (ImGui::Checkbox("Disable collision", &s.global_collision_disabled)) mark(c, "Collision");
    if (ImGui::Checkbox("Disable kill triggers", &s.kill_triggers_disabled)) mark(c, "Kill Triggers");
    if (ImGui::Checkbox("Disable flash", &s.flash_disabled)) mark(c, "Flash");
    if (ImGui::Checkbox("Disable smoke", &s.smoke_disabled)) mark(c, "Smoke");
    if (ImGui::Checkbox("Disable occlusion", &s.occlusion_disabled)) mark(c, "Occlusion");
    if (ImGui::Checkbox("Ghost", &s.ghost)) mark(c, "Ghost");
    if (ImGui::SliderFloat("Ghost depth", &s.ghost_depth, 0.0f, 20.0f, "%.2f")) mark(c, "Ghost");
}

void draw_visual(FeatureController& c) {
    auto& s = c.state();
    ImGui::SeparatorText("ESP V2");
    if (ImGui::Checkbox("ESP V2", &s.esp_v2)) mark(c, "ESP V2");
    if (ImGui::Checkbox("Box", &s.esp_v2_box)) mark(c, "ESP V2");
    ImGui::SameLine(); if (ImGui::Checkbox("Line", &s.esp_v2_line)) mark(c, "ESP V2");
    ImGui::SameLine(); if (ImGui::Checkbox("Name", &s.esp_v2_name)) mark(c, "ESP V2");
    if (ImGui::Checkbox("Health", &s.esp_v2_health)) mark(c, "ESP V2");
    ImGui::SameLine(); if (ImGui::Checkbox("Team", &s.esp_v2_team)) mark(c, "ESP V2");
    if (ImGui::Checkbox("Ignore team", &s.esp_v2_ignore_team)) mark(c, "ESP V2");
    if (ImGui::Checkbox("Distance limit", &s.esp_v2_distance)) mark(c, "ESP V2");
    if (ImGui::SliderFloat("ESP max distance", &s.esp_v2_max_distance, 5.0f, 2000.0f, "%.0f m")) mark(c, "ESP V2");
    if (ImGui::Checkbox("C4", &s.esp_v2_c4)) mark(c, "ESP V2");
    ImGui::SameLine(); if (ImGui::Checkbox("Player with C4", &s.esp_v2_player_c4)) mark(c, "ESP V2");
    if (ImGui::Checkbox("Sound pulse", &s.esp_v2_sound)) mark(c, "ESP V2");
    const char* team_modes[] = {"Todos", "Inimigos", "Aliados"};
    if (ImGui::Combo("Filtro de equipe", &s.esp_team_mode, team_modes, 3)) mark(c, "ESP V2");
    if (ImGui::Checkbox("Mostrar equipe desconhecida", &s.esp_show_unknown)) mark(c, "ESP V2");
    ImGui::Checkbox("HUD de diagnostico ESP", &s.esp_debug_hud);
    if (ImGui::Checkbox("Desativar VSync (vSyncCount=0)", &s.vsync_off)) mark(c, "Rendering");
    if (ImGui::Button("Preset ESP tolerante / diagnostico")) {
        s.esp_v2 = true;
        s.esp_v2_box = true;
        s.esp_v2_name = true;
        s.esp_team_mode = 0;
        s.esp_v2_ignore_team = false;
        s.esp_show_unknown = true;
        s.esp_debug_hud = true;
        mark(c, "ESP V2");
    }
    ImGui::SameLine(); ImGui::TextDisabled("ignora falha de team e mostra todos");
    ImGui::SeparatorText("Viewport ESP");
    ImGui::TextDisabled("Auto = tela inteira. Manual serve para Waydroid em janela.");
    ImGui::Checkbox("Viewport manual", &s.esp_manual_viewport);
    if (s.esp_manual_viewport) {
        ImGui::InputFloat("View X", &s.esp_view_x); ImGui::SameLine(); ImGui::InputFloat("View Y", &s.esp_view_y);
        ImGui::InputFloat("View W", &s.esp_view_w); ImGui::SameLine(); ImGui::InputFloat("View H", &s.esp_view_h);
    }
    ImGui::SeparatorText("Spectator");
    if (ImGui::Checkbox("Spectator list", &s.spectator_list)) mark(c, "Spectator List");
}

void draw_resources(FeatureController& c) {
    ImGui::TextUnformatted("Recursos");
    ImGui::TextDisabled("Organizacao portada do v25: Mira / Hitboxes / Jogador / Visual.");
    resource_tabs();
    if (g_resource_section == 0) draw_mira(c);
    else if (g_resource_section == 1) draw_hitboxes(c);
    else if (g_resource_section == 2) draw_player(c);
    else draw_visual(c);
}


void send_match(FeatureController& c, RuntimeMatchCommandType type, MatchGameMode mode, MatchQueueType queue,
                MatchJoinSource source = MatchJoinSource::Matchmaking, std::int64_t player_id = 0,
                std::uint64_t room_id = 0, const char* text = nullptr, const char* password = nullptr,
                bool any_region = false) {
    RuntimeMatchCommand cmd{};
    cmd.type = type;
    cmd.game_mode = mode;
    cmd.queue_type = queue;
    cmd.join_source = source;
    cmd.player_id = player_id;
    cmd.room_id = room_id;
    cmd.any_region = any_region ? 1u : 0u;
    if (text) std::snprintf(cmd.text, sizeof(cmd.text), "%s", text);
    if (password) std::snprintf(cmd.password, sizeof(cmd.password), "%s", password);
    if (!c.send_match_command(cmd)) c.mark_dirty("Match Hub: runtime indisponivel");
}

void match_tabs() {
    const char* labels[] = {"Jogar", "Party", "Comunidade", "Diagnostico"};
    const float gap = 6.0f;
    const float width = (ImGui::GetContentRegionAvail().x - gap * 3.0f) / 4.0f;
    for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine(0.0f, gap);
        const bool selected = g_match_section == i;
        if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        const bool clicked = ImGui::Button(labels[i], ImVec2(width, 36.0f));
        if (selected) ImGui::PopStyleColor();
        if (clicked) g_match_section = i;
    }
    ImGui::Spacing();
}

void draw_match_result(FeatureController& c) {
    RuntimeMatchResult result{};
    if (!c.runtime_match_result(result)) {
        ImGui::TextDisabled("Resultado: runtime Match Hub ainda nao conectado.");
        return;
    }
    ImGui::Text("Estado: %s | comando: %s", match_command_state_label(result.state), match_command_type_label(result.command_type));
    ImGui::Text("Resposta oficial: %s (%d)", match_response_label(result.official_response), static_cast<int>(result.official_response));
    ImGui::TextDisabled("%s", result.message[0] ? result.message : "Sem mensagem.");
}

void draw_match_play(FeatureController& c) {
    auto& s = c.state();
    const char* queue_labels[] = {"Custom", "Ranked", "Casual", "Practice", "Training", "Tutorial"};
    ImGui::SeparatorText("Fila oficial");
    ImGui::Combo("Tipo de fila", &s.match_queue_type, queue_labels, 6);
    ImGui::SameLine(); ImGui::Checkbox("Any region", &s.match_any_region);
    if (s.match_queue_type == static_cast<int>(MatchQueueType::Ranked))
        ImGui::TextColored(ImVec4(1.0f,0.75f,0.25f,1.0f), "Ranked continua sujeito a season, level/MMR, party, ping e penalidades oficiais.");

    const auto mode = static_cast<MatchGameMode>(std::clamp(s.match_game_mode, 0, 11));
    const auto queue = static_cast<MatchQueueType>(std::clamp(s.match_queue_type, 0, 5));
    ImGui::SeparatorText("Modos encontrados no metadata atual");
    ImGui::TextDisabled("O800DF5EE1: 12 valores confirmados. Os cards selecionam o pedido; o setter mode/queue ainda nao e chutado.");
    if (ImGui::BeginTable("match_modes", 3, ImGuiTableFlags_SizingStretchSame)) {
        for (std::size_t i = 0; i < kMatchGameModes.size(); ++i) {
            ImGui::TableNextColumn();
            const auto& it = kMatchGameModes[i];
            const bool selected = static_cast<int>(it.value) == s.match_game_mode;
            if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            char label[96]{};
            std::snprintf(label, sizeof(label), "%s\n%s##mode_%zu", it.label, selected ? "SELECIONADO" : "Selecionar", i);
            if (ImGui::Button(label, ImVec2(-1.0f, 58.0f))) s.match_game_mode = static_cast<int>(it.value);
            if (selected) ImGui::PopStyleColor();
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();
    if (ImGui::Button("Iniciar matchmaking com parametros atuais (LIVE)", ImVec2(-1.0f, 42.0f))) {
        send_match(c, RuntimeMatchCommandType::StartCurrent, mode, queue, MatchJoinSource::Matchmaking, 0, 0, nullptr, nullptr, s.match_any_region);
    }
    ImGui::TextColored(ImVec4(0.35f,1.0f,0.55f,1.0f), "LIVE: O679B111CF.O4DF85C72A(false) @ 0x16FBF92, chamado no UnityMain.");
    ImGui::TextDisabled("Esse botao usa os parametros que o cliente ja possui. false = fresh start; true e retry/continue e nao e usado aqui.");

    char request_label[160]{};
    std::snprintf(request_label, sizeof(request_label), "Solicitar %s / %s (binding mode pendente)", match_game_mode_label(mode), match_queue_type_label(queue));
    if (ImGui::Button(request_label, ImVec2(-1.0f, 38.0f))) {
        send_match(c, RuntimeMatchCommandType::StartMode, mode, queue, MatchJoinSource::Matchmaking, 0, 0, nullptr, nullptr, s.match_any_region);
    }
    ImGui::TextDisabled("A V26 nao escreve campos de matchmaking sem assinatura confirmada; o runtime retorna BindingPending em vez de falso sucesso.");
    ImGui::SeparatorText("Ultimo resultado");
    draw_match_result(c);
}

void draw_match_party(FeatureController& c) {
    auto& s = c.state();
    const auto mode = static_cast<MatchGameMode>(std::clamp(s.match_game_mode, 0, 11));
    const auto queue = static_cast<MatchQueueType>(std::clamp(s.match_queue_type, 0, 5));
    ImGui::SeparatorText("Party");
    ImGui::TextDisabled("Modelo O66F63483E.O8A469DC55 confirmado; create/leave/invite service binding ainda em RE.");
    if (ImGui::Button("Criar party")) send_match(c, RuntimeMatchCommandType::PartyCreate, mode, queue);
    ImGui::SameLine();
    if (ImGui::Button("Sair da party")) send_match(c, RuntimeMatchCommandType::PartyLeave, mode, queue);
    ImGui::InputScalar("Player ID", ImGuiDataType_S64, &s.party_target_player_id);
    if (ImGui::Button("Convidar")) send_match(c, RuntimeMatchCommandType::PartyInvite, mode, queue, MatchJoinSource::ProfileJoin, s.party_target_player_id);
    ImGui::SameLine();
    if (ImGui::Button("Expulsar")) send_match(c, RuntimeMatchCommandType::PartyKick, mode, queue, MatchJoinSource::ProfileJoin, s.party_target_player_id);
    ImGui::SameLine();
    if (ImGui::Button("Promover lider")) send_match(c, RuntimeMatchCommandType::PartyPromote, mode, queue, MatchJoinSource::ProfileJoin, s.party_target_player_id);

    ImGui::SeparatorText("Membros");
    if (ImGui::BeginTable("party_members", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Player"); ImGui::TableSetupColumn("Estado"); ImGui::TableSetupColumn("Ranked"); ImGui::TableSetupColumn("Acao");
        ImGui::TableHeadersRow();
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextDisabled("Aguardando service binding");
        ImGui::TableNextColumn(); ImGui::TextDisabled("--");
        ImGui::TableNextColumn(); ImGui::TextDisabled("eligibilidade oficial");
        ImGui::TableNextColumn(); ImGui::TextDisabled("nenhuma escrita direta");
        ImGui::EndTable();
    }
    ImGui::TextDisabled("Codigos oficiais preparados para UI: PartyFull, NotPartyLeader, OfflineMemberFound, PartyNotAllowed, AlreadyInMatchmaking...");
    ImGui::SeparatorText("Ultimo resultado");
    draw_match_result(c);
}

void draw_match_community(FeatureController& c) {
    auto& s = c.state();
    const auto mode = static_cast<MatchGameMode>(std::clamp(s.match_game_mode, 0, 11));
    ImGui::SeparatorText("Entrar por codigo");
    ImGui::SetNextItemWidth(220.0f); ImGui::InputText("Room code", g_community_code, sizeof(g_community_code));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(180.0f); ImGui::InputText("Password", g_community_password, sizeof(g_community_password), ImGuiInputTextFlags_Password);
    ImGui::SameLine();
    if (ImGui::Button("Entrar por codigo"))
        send_match(c, RuntimeMatchCommandType::CommunityJoinCode, mode, MatchQueueType::Custom, MatchJoinSource::RoomCode, 0, 0, g_community_code, g_community_password);

    ImGui::SeparatorText("Browser de partidas da comunidade");
    ImGui::SetNextItemWidth(260.0f); ImGui::InputText("Filtro por nome", g_community_filter, sizeof(g_community_filter));
    ImGui::SameLine(); ImGui::Checkbox("Mostrar cheias", &s.community_show_full);
    ImGui::SameLine(); ImGui::Checkbox("Special commands", &s.community_show_special_commands);
    const char* sorts[] = {"Relevancia", "Jogadores", "Ping", "Nome"};
    ImGui::SetNextItemWidth(180.0f); ImGui::Combo("Ordenar", &s.community_sort, sorts, 4);

    ImGui::TextUnformatted("Modos:");
    for (std::size_t i = 0; i < kMatchGameModes.size(); ++i) {
        bool enabled = (s.community_mode_mask & (1u << i)) != 0;
        if (i) ImGui::SameLine();
        char id[48]{}; std::snprintf(id, sizeof(id), "%s##community_mode_%zu", kMatchGameModes[i].short_label, i);
        if (ImGui::Checkbox(id, &enabled)) {
            if (enabled) s.community_mode_mask |= (1u << i); else s.community_mode_mask &= ~(1u << i);
        }
        if (i == 5) ImGui::NewLine();
    }
    if (ImGui::Button("Atualizar salas"))
        send_match(c, RuntimeMatchCommandType::CommunityRefresh, mode, MatchQueueType::Custom, MatchJoinSource::Browse, 0, 0, g_community_filter, nullptr);
    ImGui::SameLine();
    ImGui::TextDisabled("Browse oficial: binding pendente; filtros ja modelados no comando V26.");

    if (ImGui::BeginTable("community_rooms", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable, ImVec2(0, 180))) {
        ImGui::TableSetupColumn("Sala"); ImGui::TableSetupColumn("Modo"); ImGui::TableSetupColumn("Players"); ImGui::TableSetupColumn("Regiao");
        ImGui::TableSetupColumn("Ping"); ImGui::TableSetupColumn("Senha"); ImGui::TableSetupColumn("Acao"); ImGui::TableHeadersRow();
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextDisabled("Nenhuma sala fabricada");
        ImGui::TableNextColumn(); ImGui::TextDisabled("--");
        ImGui::TableNextColumn(); ImGui::TextDisabled("--");
        ImGui::TableNextColumn(); ImGui::TextDisabled("--");
        ImGui::TableNextColumn(); ImGui::TextDisabled("--");
        ImGui::TableNextColumn(); ImGui::TextDisabled("--");
        ImGui::TableNextColumn(); ImGui::TextDisabled("aguardando backend");
        ImGui::EndTable();
    }

    ImGui::SeparatorText("Host community room");
    ImGui::SetNextItemWidth(280.0f); ImGui::InputText("Nome da sala", g_community_host_name, sizeof(g_community_host_name));
    ImGui::Text("Modo do host: %s", match_game_mode_label(mode));
    if (ImGui::Button("Criar sala da comunidade"))
        send_match(c, RuntimeMatchCommandType::CommunityHost, mode, MatchQueueType::Custom, MatchJoinSource::Host, 0, 0, g_community_host_name, g_community_password);
    ImGui::TextDisabled("PasswordRequired/Incorrect, RoomIsFull, RoomNotFound, BannedFromRoom e PartyBannedFromRoom permanecem respostas oficiais.");
    ImGui::SeparatorText("Ultimo resultado");
    draw_match_result(c);
}

void draw_match_diagnostics(FeatureController& c) {
    c.sync_runtime();
    RuntimeStatus st{};
    ImGui::SeparatorText("Bindings confirmados por RE / disassembly");
    ImGui::BulletText("MatchManager: O679B111CF (O498BADD9E.dll), TypeDef 3154");
    ImGui::BulletText(".ctor token 0x0600513C @ 0x16FD3E4 (hook pass-through/capture)");
    ImGui::BulletText("O95151E6A4 @ 0x16EE3CD retorna O679B111CF (fallback resolver no UnityMain)");
    ImGui::BulletText("StartMatchmaking O4DF85C72A token 0x0600512D @ 0x16FBF92; bool false = fresh start");
    ImGui::BulletText("SetIsMatchmaking O249278038 token 0x06005103 @ 0x16F7207 (nao usado como Stop)");
    ImGui::BulletText("GameMode O800DF5EE1: Defuse..PVETDM = 0..11");
    ImGui::BulletText("Queue O263783564: Custom/Ranked/Casual/Practice/Training/Tutorial = 0..5");
    if (c.runtime_status(st)) {
        ImGui::SeparatorText("Runtime V26");
        ImGui::Text("Hooks: 0x%X / esperado 0x3FF", st.hook_bits);
        ImGui::Text("MatchManager: 0x%llX source=%u captures=%u ctor_calls=%u",
                    (unsigned long long)st.match_manager, st.match_manager_source, st.match_manager_captures, st.calls_match_manager_ctor);
        ImGui::Text("StartMatchmaking calls=%u | commands=%u dispatched=%u binding_pending=%u",
                    st.calls_start_matchmaking, st.match_commands_processed, st.match_commands_dispatched, st.match_commands_binding_pending);
        ImGui::Text("last command ms=%llu | last response=%d", (unsigned long long)st.last_match_command_ms, st.last_match_response_code);
        if ((st.hook_bits & HB_MATCH_MANAGER) == 0)
            ImGui::TextColored(ImVec4(1,0.4f,0.25f,1), "HB_MATCH_MANAGER nao instalado; nao dispare comandos.");
        else if (!st.match_manager)
            ImGui::TextColored(ImVec4(1,0.75f,0.25f,1), "Hook instalado, mas MatchManager ainda nao foi capturado/resolvido.");
        else
            ImGui::TextColored(ImVec4(0.35f,1,0.55f,1), "MatchManager LIVE pronto para StartCurrent.");
    } else {
        ImGui::TextDisabled("Sem RuntimeStatus V26.");
    }
    ImGui::SeparatorText("Ultimo resultado de comando");
    draw_match_result(c);

    std::vector<RuntimeLogEvent> fresh;
    if (c.runtime_log_events(g_match_log_cursor, fresh, 128)) {
        for (const auto& ev : fresh) {
            if (ev.code == RLC_MATCH_MANAGER || ev.code == RLC_MATCH_COMMAND) g_match_log_cache.push_back(ev);
        }
        if (g_match_log_cache.size() > 64) g_match_log_cache.erase(g_match_log_cache.begin(), g_match_log_cache.end() - 64);
    }
    ImGui::SeparatorText("Eventos Match Hub");
    if (ImGui::BeginChild("match_logs", ImVec2(0, 190), true)) {
        for (const auto& ev : g_match_log_cache)
            ImGui::TextWrapped("[%llu] %s", (unsigned long long)ev.timestamp_ms, ev.text);
    }
    ImGui::EndChild();
}

void draw_match_hub(FeatureController& c) {
    ImGui::TextColored(ImVec4(0.35f,0.75f,1.0f,1.0f), "Match Hub V26");
    ImGui::TextDisabled("Hub independente da cena visual do lobby. Chama apenas bindings oficiais confirmados; sem bypass de elegibilidade/token/senha.");
    match_tabs();
    switch (g_match_section) {
        case 0: draw_match_play(c); break;
        case 1: draw_match_party(c); break;
        case 2: draw_match_community(c); break;
        case 3: draw_match_diagnostics(c); break;
        default: g_match_section = 0; break;
    }
}

void draw_experimental(FeatureController& c) {
    auto& s = c.state();
    ImGui::SeparatorText("Armas / flags");
    if (ImGui::Checkbox("Magic bullet", &s.magic_bullet)) mark(c, "Magic Bullet");
    if (ImGui::SliderInt("Shot result", &s.shot_result, 0, 8)) mark(c, "Magic Bullet");
    ImGui::SeparatorText("Identidade");
    if (ImGui::Checkbox("Identity alias", &s.identity_alias)) mark(c, "Identity Alias");
    char name[128]{};
    std::snprintf(name, sizeof(name), "%s", s.identity_name.c_str());
    if (ImGui::InputText("Nome", name, sizeof(name))) { s.identity_name = name; mark(c, "Identity Alias"); }
    if (ImGui::InputInt("Public ID", &s.identity_public_id)) mark(c, "Identity Alias");
    ImGui::SeparatorText("Build");
    if (ImGui::Checkbox("Build guard", &s.build_guard)) mark(c, "Build Guard");
}

void draw_performance(FeatureController& c) {
    auto& s = c.state();
    ImGui::SeparatorText("IL2CPP Fix / Performance");
    if (ImGui::Checkbox("Performance enabled", &s.performance_enabled)) mark(c, "Performance");
    if (ImGui::SliderInt("Target FPS", &s.performance_target_fps, 30, 240)) mark(c, "Target FPS");
    if (ImGui::SliderInt("Mipmap limit", &s.performance_mipmap_limit, 0, 4)) mark(c, "Mipmap Limit");
    if (ImGui::SliderFloat("LOD bias", &s.performance_lod_bias, 0.1f, 3.0f, "%.2f")) mark(c, "LOD Bias");
    if (ImGui::Checkbox("Mesh LOD", &s.performance_mesh_lod)) mark(c, "Mesh LOD");
    if (ImGui::SliderInt("Mesh LOD level", &s.performance_mesh_lod_level, 0, 4)) mark(c, "Mesh LOD");
    if (ImGui::SliderInt("VSync count", &s.performance_vsync_count, 0, 4)) mark(c, "VSync");
}

void draw_skin(FeatureController& c) {
    auto& s = c.state();
    ImGui::SeparatorText("Skin Changer");
    ImGui::TextWrapped("A UI e o estado foram portados. O fluxo fica desativado ate skin.catalog / skin.apply / skin.refresh serem confirmados na build Waydroid.");
    ImGui::InputInt("Categoria", &s.skin_category);
    ImGui::InputInt("Target ID", &s.skin_target_id);
    ImGui::InputInt("New ID", &s.skin_new_id);
    ImGui::InputInt("Mode", &s.skin_mode);
    if (ImGui::Button("Preparar troca")) mark(c, "Skin Changer");
}

void draw_offsets(FeatureController& c) {
    auto& registry = c.offsets();
    ImGui::SeparatorText("Perfil de offsets - sem valores herdados");
    ImGui::InputText("Arquivo", g_profile_path, sizeof(g_profile_path));
    if (ImGui::Button("Carregar perfil")) {
        std::string error;
        if (!registry.load_ini(g_profile_path, error)) c.mark_dirty("Offset load error: " + error);
    }
    ImGui::SameLine();
    if (ImGui::Button("Salvar perfil")) {
        std::string error;
        registry.save_ini(g_profile_path, error);
    }
    ImGui::SameLine();
    if (ImGui::Button("Resetar")) registry.reset();
    ImGui::Text("Resolvidos: %zu / %zu", registry.resolved_count(), registry.total_count());

    if (ImGui::BeginTable("offsets_table", 5,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY,
            ImVec2(0, 420))) {
        ImGui::TableSetupColumn("Key");
        ImGui::TableSetupColumn("Module");
        ImGui::TableSetupColumn("Offset");
        ImGui::TableSetupColumn("Kind");
        ImGui::TableSetupColumn("Note");
        ImGui::TableHeadersRow();
        for (const auto& b : registry.all()) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(b.key.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(b.module.c_str());
            ImGui::TableNextColumn();
            if (b.offset) ImGui::Text("0x%llX", static_cast<unsigned long long>(b.offset));
            else ImGui::TextDisabled("TODO");
            ImGui::TableNextColumn(); ImGui::TextUnformatted(binding_kind_name(b.kind));
            ImGui::TableNextColumn(); ImGui::TextDisabled("%s", b.note.c_str());
        }
        ImGui::EndTable();
    }
}

void draw_status(FeatureController& c) {
    ImGui::SeparatorText("Estado do port");
    ImGui::TextColored(ImVec4(0.35f,1.0f,0.55f,1.0f), "Render target: 90 FPS (V26, aplicado somente com Camera.main valida)");
    c.sync_runtime();
    ImGui::Text("Runtime: %s", c.runtime_detail().c_str());
    RuntimeStatus runtime{};
    if (c.runtime_status(runtime)) {
        ImGui::Text("Hooks/capabilities: 0x%X (esperado V26/protocolo19: 0x3FF) | actors: %u | roster: %u | projected: %u",
                    runtime.hook_bits, runtime.last_actor_count, runtime.last_roster_count, runtime.last_projected_count);
        ImGui::Text("Manager: 0x%llX src=%u | camera: 0x%llX | %dx%d",
                    (unsigned long long)runtime.manager, runtime.manager_source,
                    (unsigned long long)runtime.camera, runtime.camera_width, runtime.camera_height);
        ImGui::Text("MatchManager: 0x%llX src=%u captures=%u | commands=%u dispatched=%u pending=%u",
                    (unsigned long long)runtime.match_manager, runtime.match_manager_source, runtime.match_manager_captures,
                    runtime.match_commands_processed, runtime.match_commands_dispatched, runtime.match_commands_binding_pending);
        ImGui::Text("Control flags=0x%llX rev=%llu | snapshots=%u | esp_error=%d hook_error=%d",
                    (unsigned long long)runtime.control_flags, (unsigned long long)runtime.control_revision_seen,
                    runtime.snapshot_publishes, runtime.esp_error, runtime.last_error);
        ImGui::Text("Calls roster=%u current=%u register=%u late=%u | legacy-fire=%u ray=%u threshold=%u",
                    runtime.calls_get_actors, runtime.calls_get_current, runtime.calls_register_actor,
                    runtime.calls_late_update, runtime.calls_fire_pipeline, runtime.calls_hit_ray, runtime.calls_hit_threshold);
        ImGui::Text("Hitbox candidates=%u | entries=%u geometry=%u | bodyparts=0x%08X | miss=%u expanded=%u",
                    runtime.policy_entries, runtime.hitbox_entries_seen, runtime.geometry_entries_seen,
                    runtime.bodypart_mask, runtime.policy_misses, runtime.expanded_hits);
        ImGui::Text("Ray: native hit=%u miss=%u forged=%u | Threshold: native hit=%u miss=%u forged=%u",
                    runtime.native_true_ray, runtime.native_miss_ray, runtime.expanded_true_ray,
                    runtime.native_true_threshold, runtime.native_miss_threshold, runtime.expanded_true_threshold);
        ImGui::Text("Diag callers: Ray=0x%llX Threshold=0x%llX | gate pass=%u fail=%u math_fail=%u nonfinite=%u",
                    (unsigned long long)runtime.last_ray_caller_rva,(unsigned long long)runtime.last_threshold_caller_rva,
                    runtime.ray_gate_threshold_pass,runtime.ray_gate_threshold_fail,runtime.ray_expanded_math_fail,runtime.ray_nonfinite_reject);
        ImGui::Text("Rebuild: calls=%u reentrant=%u | lifecycle=%u anomalies=%u",
                    runtime.rebuild_calls,runtime.rebuild_reentrant_skips,runtime.lifecycle_changes,runtime.dependency_anomalies);
        ImGui::Text("Legacy shot-assist counters (V26 nao usa): attempts=%u applied=%u verified=%u rejected=%u | angle=%.3f part=%d actor=%d",
                    runtime.shot_assist_attempts, runtime.shot_assist_applied, runtime.shot_assist_verified, runtime.shot_assist_rejected,
                    runtime.last_shot_assist_angle_mdeg/1000.0f, runtime.last_shot_assist_bodypart, runtime.last_shot_assist_actor_id);
        ImGui::Text("Sound hook: seen=%u captured=%u skipped=%u",
                    runtime.sound_events_seen, runtime.sound_events_captured, runtime.sound_events_skipped);
        ImGui::SeparatorText("Error 8720 watcher");
        ImGui::Text("Watcher nao-invasivo: ready=%u polls=%u changes=%u | policy clears=%u",
                    runtime.error_watch_ready,runtime.error_watch_polls,runtime.error_watch_changes,runtime.native_policy_clears);
        ImGui::Text("Campos estaticos: source=0x%llX global=0x%llX | last_poll=%llu last_change=%llu",
                    (unsigned long long)runtime.error_source_field_addr,(unsigned long long)runtime.error_global_field_addr,
                    (unsigned long long)runtime.last_error_watch_ms,(unsigned long long)runtime.last_error_change_ms);
        if (runtime.error8720_global_nonnull) {
            ImGui::TextColored(ImVec4(1,0.35f,0.2f,1), "GLOBAL ERROR ATIVO: %s", runtime.error8720_global_text[0]?runtime.error8720_global_text:"<string nao copiada>");
        } else {
            ImGui::TextColored(ImVec4(0.4f,1,0.55f,1), "Global Error8720: NULL");
        }
        ImGui::Text("Source global: %s | ptr=0x%llX | sink ptr=0x%llX",
                    runtime.error8720_source_text[0]?runtime.error8720_source_text:(runtime.error8720_source_nonnull?"<nonnull>":"NULL"),
                    (unsigned long long)runtime.error8720_source_ptr,(unsigned long long)runtime.error8720_global_ptr);
        if (runtime.error8720_global_nonnull && runtime.last_shot_assist_ms)
            ImGui::TextColored(ImVec4(1,0.72f,0.2f,1), "Legacy last_shot_assist_ms=%llu (V26 nao altera o Ray do disparo).", (unsigned long long)runtime.last_shot_assist_ms);
        ImGui::TextDisabled("manager src: 1=GetActorValues 2=GetCurrentActor 3=RegisterActor 4=singleton direto");
        if ((runtime.hook_bits & 0x3FFu) != 0x3FFu)
            ImGui::TextColored(ImVec4(1,0.45f,0.25f,1), "Diagnostico: alguma capability V26 nao foi instalada (0x100 agora e watcher, nao hook do Update).");
        else if (!runtime.control_flags)
            ImGui::TextColored(ImVec4(1,0.72f,0.2f,1), "Diagnostico: controle ainda nao chegou ao payload. Confirme o PID host mapeado.");
        else if (!runtime.calls_late_update)
            ImGui::TextColored(ImVec4(1,0.72f,0.2f,1), "Diagnostico: LateUpdate alvo nao executou; use counters register/roster para confirmar lifecycle.");
        else if (!runtime.manager)
            ImGui::TextColored(ImVec4(1,0.45f,0.25f,1), "Diagnostico: manager ainda NULL mesmo com singleton/register fallback.");
        else if ((runtime.control_flags & RF_ESP) && !runtime.last_roster_count)
            ImGui::TextColored(ImVec4(1,0.72f,0.2f,1), "Diagnostico ESP: manager existe, mas roster retornou 0.");
        else if ((runtime.control_flags & RF_ESP) && runtime.last_roster_count && !runtime.last_projected_count)
            ImGui::TextColored(ImVec4(1,0.72f,0.2f,1), "Diagnostico ESP: roster existe, mas W2S/projecao nao fechou.");
        if ((runtime.control_flags & (RF_HITBOX_HEAD|RF_HITBOX_CHEST|RF_HITBOX_LEGS)) && runtime.policy_entries==0)
            ImGui::TextColored(ImVec4(1,0.72f,0.2f,1), "Diagnostico Hitbox: policy vazia. Veja entries/geometry/bodyparts e use o preset conservador 1.50x.");
        if (runtime.policy_entries && !runtime.calls_hit_ray)
            ImGui::TextColored(ImVec4(1,0.72f,0.2f,1), "Diagnostico Hitbox: policy existe, mas Geometry::Ray ainda nao recebeu chamadas.");
    } else {
        ImGui::TextDisabled("Sem RuntimeStatus. Injete/reanexe o runtime V26 (arquivo de payload mantem nome libwaydroid_v25_runtime.so por compatibilidade).");
    }
    ImGui::Separator();
    if (ImGui::Button("Validar / aplicar pendencias")) c.apply_pending();
    ImGui::SameLine();
    if (ImGui::Button("Limpar pendencias")) c.clear_dirty();
    ImGui::SeparatorText("Recursos");
    if (ImGui::BeginTable("status_table", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Recurso"); ImGui::TableSetupColumn("Categoria"); ImGui::TableSetupColumn("Estado"); ImGui::TableSetupColumn("Detalhe");
        ImGui::TableHeadersRow();
        for (const auto& item : c.statuses()) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(item.name.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(item.category.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(apply_state_name(item.state));
            ImGui::TableNextColumn(); ImGui::TextDisabled("%s", item.detail.c_str());
        }
        ImGui::EndTable();
    }
}

} // namespace

void draw_menu(FeatureController& controller) {
    ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "V26 -> Waydroid Match Hub");
    ImGui::TextDisabled("Nenhum offset antigo do ARM64 foi reutilizado.");
    ImGui::Spacing();

    const float sidebar = 178.0f;
    ImGui::BeginChild("v25_sidebar", ImVec2(sidebar, 0), true);
    nav_button("Recursos", 0);
    nav_button("Partidas", 1);
    nav_button("Laboratorio", 2);
    nav_button("IL2CPP Fix", 3);
    nav_button("Skin Changer", 4);
    nav_button("Offsets", 5);
    nav_button("Status", 6);
    ImGui::Spacing();
    ImGui::TextDisabled("Pendentes: %zu", controller.dirty_count());
    ImGui::TextDisabled("Offsets: %zu/%zu", controller.offsets().resolved_count(), controller.offsets().total_count());
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("v25_content", ImVec2(0, 0), true);
    switch (g_page) {
        case 0: draw_resources(controller); break;
        case 1: draw_match_hub(controller); break;
        case 2: draw_experimental(controller); break;
        case 3: draw_performance(controller); break;
        case 4: draw_skin(controller); break;
        case 5: draw_offsets(controller); break;
        case 6: draw_status(controller); break;
        default: g_page = 0; break;
    }
    ImGui::EndChild();
}

} // namespace V25Port
