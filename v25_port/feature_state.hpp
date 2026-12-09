#pragma once

#include <cstdint>
#include <string>

namespace V25Port {

// Estado funcional portado da organizacao do v25. Esta camada nao contem
// enderecos do jogo: ela representa somente a configuracao solicitada pela UI.
struct FeatureState {
    // Mira
    bool silent_aim = false;
    bool silent_head = true;
    bool silent_body = false;
    bool silent_legs = false;
    bool silent_show_fov = false;
    float silent_fov = 500.0f;
    float silent_head_hit_chance = 100.0f;
    float silent_body_hit_chance = 100.0f;
    float silent_leg_hit_chance = 100.0f;
    bool native_aim_assist = false;
    float aim_assist_acquisition_radius = 3.0f;
    float aim_assist_slowdown_strength = 0.30f;
    float aim_assist_slowdown_limit = 0.50f;
    float aim_assist_magnetism = 0.50f;
    float aim_assist_retention = 0.50f;
    bool no_spread = false;
    float no_spread_percent = 100.0f;
    bool camera_recoil_reduction = false;
    float recoil_reduction = 100.0f;
    bool wall_shot = false;
    bool magnetic_weapon = false;
    float magnetic_radius = 2.5f;
    float magnetic_speed = 1.5f;

    // Hitboxes
    int hitbox_diag_mode = 0; // 0 gated ray-only, 1 native-only
    bool hitbox = false;
    float hitbox_multiplier = 1.0f;
    float hitbox_base = 1.0f;
    bool chest_hitbox = false;
    float chest_hitbox_multiplier = 1.0f;
    float chest_hitbox_base = 1.0f;
    bool leg_hitbox = false;
    float leg_hitbox_multiplier = 1.0f;
    float leg_hitbox_base = 1.0f;

    // Jogador / movimento
    bool anti_kick = false;
    bool fly = false;
    float fly_multiplier = 2.0f;
    bool noclip = false;
    bool wall_phase = false;
    bool true_fly = false;
    float noclip_speed = 6.0f;
    int noclip_vertical = 0;
    bool player_move_speed = false;
    float player_move_speed_value = 6.0f;
    bool global_fly = false;
    float global_fly_multiplier = 2.0f;
    bool global_noclip = false;
    bool global_wall_phase = false;
    bool global_true_fly = false;
    float global_noclip_speed = 6.0f;
    int global_noclip_vertical = 0;
    bool global_move_speed = false;
    float global_move_speed_value = 6.0f;
    bool global_collision_disabled = false;
    bool kill_triggers_disabled = false;
    bool ghost = false;
    int ghost_mode = 1;
    float ghost_depth = 3.0f;
    bool flash_disabled = false;
    bool smoke_disabled = false;
    bool occlusion_disabled = false;
    bool god_mode = false;
    bool instant_nade = false;
    bool anti_freeze = false;
    std::int64_t god_time = 999999;

    // Visual
    bool esp_v2 = false;
    bool spectator_list = false;
    bool esp_v2_box = true;
    bool esp_v2_line = false;
    bool esp_v2_name = true;
    bool esp_v2_c4 = false;
    bool esp_v2_player_c4 = false;
    bool esp_v2_sound = false;
    bool esp_v2_health = false;
    bool esp_v2_team = false;
    bool esp_v2_ignore_team = false;
    bool esp_v2_distance = false;
    float esp_v2_max_distance = 250.0f;
    int esp_team_mode = 0;
    bool esp_show_unknown = true;
    bool esp_debug_hud = true;
    bool vsync_off = true;
    float esp_max_distance = 1000.0f;
    bool esp_manual_viewport = false;
    float esp_view_x = 0.0f;
    float esp_view_y = 0.0f;
    float esp_view_w = 1280.0f;
    float esp_view_h = 1024.0f;

    // Experimental
    bool magic_bullet = false;
    int shot_result = 1;
    bool identity_alias = false;
    std::string identity_name;
    int identity_public_id = 0;
    bool build_guard = true;

    // Performance / IL2CPP Fix
    bool performance_enabled = false;
    int performance_target_fps = 60;
    int performance_mipmap_limit = 1;
    float performance_lod_bias = 0.75f;
    bool performance_mesh_lod = false;
    int performance_mesh_lod_level = 1;
    int performance_vsync_count = 0;

    // Match Hub / Party / Comunidade. Os enums seguem o metadata x86_64 atual.
    int match_game_mode = 0;
    int match_queue_type = 2; // Casual
    bool match_any_region = false;
    std::int64_t party_target_player_id = 0;
    std::string community_room_code;
    std::string community_room_name_filter;
    std::string community_password;
    std::string community_host_name = "Community Room";
    bool community_show_full = false;
    bool community_show_special_commands = false;
    int community_sort = 0;
    std::uint32_t community_mode_mask = 0xFFFu;

    // Skin changer: estado de requisicao; o backend sera ligado apos RE.
    int skin_category = 0;
    int skin_target_id = 0;
    int skin_new_id = 0;
    int skin_mode = 0;
};

} // namespace V25Port
