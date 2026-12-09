#pragma once
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace V25Port {

constexpr std::uint32_t kRuntimeMagic = 0x58353256u; // V25X
constexpr std::uint32_t kRuntimeVersion = 19u;
constexpr std::size_t kRuntimeLogSlots = 2048;
constexpr std::size_t kRuntimeLogText = 768;
constexpr std::size_t kMaxRuntimeActors = 64;

enum RuntimeFlags : std::uint64_t {
    RF_ESP            = 1ull << 0,
    RF_ESP_BOX        = 1ull << 1,
    RF_ESP_LINE       = 1ull << 2,
    RF_ESP_NAME       = 1ull << 3,
    RF_ESP_HEALTH     = 1ull << 4,
    RF_ESP_TEAM       = 1ull << 5,
    RF_ESP_IGNORETEAM = 1ull << 6,
    RF_ESP_DISTANCE   = 1ull << 7,
    RF_ESP_C4         = 1ull << 8,
    RF_ESP_PLAYER_C4  = 1ull << 9,
    RF_ESP_SOUND      = 1ull << 10,
    RF_HITBOX_HEAD    = 1ull << 16,
    RF_HITBOX_CHEST   = 1ull << 17,
    RF_HITBOX_LEGS    = 1ull << 18,
    RF_VSYNC_OFF      = 1ull << 19,
    RF_NO_SPREAD      = 1ull << 20,
    RF_RECOIL_REDUCE  = 1ull << 21,
};

enum ActorFlags : std::uint32_t {
    AF_VALID     = 1u << 0,
    AF_ENEMY     = 1u << 1,
    AF_HAS_HEAD  = 1u << 2,
    AF_HAS_FEET  = 1u << 3,
    AF_HAS_C4    = 1u << 4,
    AF_SOUND     = 1u << 5,
    AF_UNKNOWN_TEAM = 1u << 6,
    AF_DEAD     = 1u << 7,
};

enum HookBits : std::uint32_t {
    HB_ROSTER    = 1u << 0,
    HB_FRAME     = 1u << 1,
    HB_HITBOX_A  = 1u << 2,
    HB_HITBOX_B  = 1u << 3,
    HB_AUDIO     = 1u << 4,
    HB_BOMB      = 1u << 5,
    HB_CURRENT   = 1u << 6,
    HB_REGISTER  = 1u << 7,
    HB_ERROR8720_WATCH = 1u << 8,
    HB_ERROR8720_UPDATE = HB_ERROR8720_WATCH, // legacy alias
    HB_FIRE_PIPELINE = HB_ERROR8720_WATCH, // legacy alias
    HB_MATCH_MANAGER = 1u << 9,
    HB_CAMERA    = 1u << 10,
};



enum class MatchGameMode : std::int32_t {
    Defuse = 0, TeamDeathMatch = 1, GunGame = 2, DynamicGame = 3,
    Sharpshooter = 4, Infection = 5, Defend = 6, FreeForAll = 7,
    Survival = 8, Elimination = 9, Event = 10, PVETDM = 11,
};

enum class MatchQueueType : std::int32_t {
    Custom = 0, Ranked = 1, Casual = 2, Practice = 3, Training = 4, Tutorial = 5,
};

enum class MatchJoinSource : std::int32_t {
    Offline = 0, Host = 1, QuickPlay = 2, PlayAgain = 3, ProfileJoin = 4,
    RoomCode = 5, Browse = 6, Reconnect = 7, Matchmaking = 8,
};

// O27FD9C672 (O5C3E83097.dll), ordem exata dos fields do enum no metadata atual.
enum class MatchResponseCode : std::int32_t {
    Unknown = -1,
    Ok = 0, OperationDenied, OperationInvalid, InternalServerError, InvalidSessionToken,
    ChangeServer, Banned, Maintenance, RoomIsFull, PlayerLevelTooLow, PasswordRequired,
    PasswordIncorrect, BannedFromRoom, AlreadyInRoom, RoomNotFound, AccountNotLinked,
    InvalidGameMode, PartyBannedFromRoom, NotEnoughKills, PingTooHigh, AFKPenalty,
    DeclinePenalty, PartyNotAllowed, MatchmakingDisabled, MatchmakingInProgress,
    MatchmakingNotInProgress, StopMatchmakingFailed, InactiveRankedSeason, UserNotFound,
    PartyNotFound, NotAContact, AlreadyAContact, NotInvited, AlreadyInvited, NotInParty,
    AlreadyInParty, PendingInvite, PartyFull, PartyEmpty, OfflineMemberFound,
    NotPartyLeader, AlreadyInMatchmaking, YouAreMuted, TooManyMessages,
};

enum class RuntimeMatchCommandType : std::uint32_t {
    None = 0,
    StartCurrent = 1,
    StartMode = 2,
    PartyCreate = 10,
    PartyLeave = 11,
    PartyInvite = 12,
    PartyKick = 13,
    PartyPromote = 14,
    CommunityRefresh = 20,
    CommunityJoinCode = 21,
    CommunityJoinRoom = 22,
    CommunityHost = 23,
};

enum class RuntimeMatchCommandState : std::uint32_t {
    Idle = 0, Pending = 1, Running = 2, Dispatched = 3, Error = 4, BindingPending = 5,
};

struct RuntimeMatchCommand {
    std::uint32_t magic = kRuntimeMagic;
    std::uint32_t version = kRuntimeVersion;
    std::uint32_t size = sizeof(RuntimeMatchCommand);
    RuntimeMatchCommandType type = RuntimeMatchCommandType::None;
    MatchGameMode game_mode = MatchGameMode::Defuse;
    MatchQueueType queue_type = MatchQueueType::Casual;
    MatchJoinSource join_source = MatchJoinSource::Matchmaking;
    std::uint32_t flags = 0;
    std::int64_t player_id = 0;
    std::uint64_t room_id = 0;
    std::uint32_t any_region = 0;
    std::uint32_t reserved0 = 0;
    char text[96]{};
    char password[64]{};
};

struct RuntimeMatchResult {
    std::uint32_t magic = kRuntimeMagic;
    std::uint32_t version = kRuntimeVersion;
    std::uint32_t size = sizeof(RuntimeMatchResult);
    RuntimeMatchCommandState state = RuntimeMatchCommandState::Idle;
    RuntimeMatchCommandType command_type = RuntimeMatchCommandType::None;
    MatchResponseCode official_response = MatchResponseCode::Unknown;
    std::int32_t local_error = 0;
    std::uint32_t reserved0 = 0;
    std::uint64_t command_revision = 0;
    std::uint64_t timestamp_ms = 0;
    std::uint64_t match_manager = 0;
    MatchGameMode requested_mode = MatchGameMode::Defuse;
    MatchQueueType requested_queue = MatchQueueType::Casual;
    char message[192]{};
};

struct Vec2 { float x = 0.0f, y = 0.0f; };
struct Vec3 { float x = 0.0f, y = 0.0f, z = 0.0f; };

struct RuntimeControl {
    std::uint32_t magic = kRuntimeMagic;
    std::uint32_t version = kRuntimeVersion;
    std::uint32_t size = sizeof(RuntimeControl);
    std::uint32_t hitbox_mode = 0; // 0 gated ray-only, 1 true-native (no hitbox policy)
    std::uint64_t flags = 0;
    float head_scale = 1.0f;
    float chest_scale = 1.0f;
    float leg_scale = 1.0f;
    float max_distance = 250.0f;
    std::int32_t team_mode = 0;
    std::uint32_t show_unknown = 0;
    std::uint32_t reserved[8]{};
};

struct ActorSnapshot {
    std::uint64_t actor = 0;
    std::int32_t player_id = 0;
    std::int32_t team = -1;
    std::int32_t health = 0;
    std::uint32_t flags = 0;
    Vec3 world{};
    Vec2 head{};
    Vec2 feet{};
    float depth = 0.0f;
    float distance = 0.0f;
    std::uint64_t last_sound_ms = 0;
    char name[64]{};
};

struct BombSnapshot {
    std::uint32_t planted = 0;
    std::int32_t carrier_player_id = 0;
    Vec3 world{};
    Vec2 screen{};
    float depth = 0.0f;
};

struct RuntimeSnapshot {
    std::uint32_t magic = kRuntimeMagic;
    std::uint32_t version = kRuntimeVersion;
    std::uint32_t size = sizeof(RuntimeSnapshot);
    std::uint32_t actor_count = 0;
    std::uint64_t timestamp_ms = 0;
    std::int32_t screen_width = 0;
    std::int32_t screen_height = 0;
    std::int32_t local_player_id = 0;
    std::int32_t local_team = -1;
    ActorSnapshot actors[kMaxRuntimeActors]{};
    BombSnapshot bomb{};
};

struct RuntimeStatus {
    std::uint32_t magic = kRuntimeMagic;
    std::uint32_t version = kRuntimeVersion;
    std::uint32_t size = sizeof(RuntimeStatus);
    std::uint32_t hook_bits = 0;
    std::uint64_t il2cpp_base = 0;
    std::uint64_t manager = 0;
    std::uint64_t current_actor = 0;
    std::uint64_t camera = 0;
    std::uint64_t last_frame_ms = 0;
    std::uint64_t last_snapshot_ms = 0;
    std::uint32_t last_roster_count = 0;
    std::uint32_t last_considered_count = 0;
    std::uint32_t last_projected_count = 0;
    std::uint32_t last_actor_count = 0;
    std::uint32_t snapshot_publishes = 0;
    std::int32_t camera_width = 0;
    std::int32_t camera_height = 0;
    std::int32_t esp_error = 0;
    std::int32_t last_error = 0;
    std::uint64_t control_flags = 0;
    std::uint64_t control_revision_seen = 0;
    std::uint32_t manager_source = 0; // 1 roster, 2 current, 3 register, 4 singleton
    std::uint32_t calls_get_actors = 0;
    std::uint32_t calls_get_current = 0;
    std::uint32_t calls_register_actor = 0;
    std::uint32_t calls_late_update = 0;
    std::uint32_t calls_hit_ray = 0;
    std::uint32_t calls_hit_threshold = 0;
    std::uint32_t calls_fire_pipeline = 0;
    std::uint32_t shot_assist_attempts = 0;
    std::uint32_t shot_assist_applied = 0;
    std::uint32_t shot_assist_verified = 0;
    std::uint32_t shot_assist_rejected = 0;
    std::uint32_t policy_entries = 0;
    std::uint32_t hitbox_entries_seen = 0;
    std::uint32_t geometry_entries_seen = 0;
    std::uint32_t bodypart_mask = 0;
    std::uint32_t policy_misses = 0;
    std::uint32_t expanded_hits = 0;
    std::uint32_t native_true_ray = 0;
    std::uint32_t native_miss_ray = 0;
    std::uint32_t expanded_true_ray = 0;
    std::uint32_t native_true_threshold = 0;
    std::uint32_t native_miss_threshold = 0;
    std::uint32_t expanded_true_threshold = 0;
    std::uint32_t hitbox_scale_applied = 0;
    std::uint32_t hitbox_scale_restored = 0;
    std::uint32_t hitbox_scale_failures = 0;
    std::uint64_t last_hitbox_scale_ms = 0;
    std::uint64_t last_shot_assist_ms = 0;
    std::uint32_t last_shot_assist_angle_mdeg = 0;
    std::int32_t last_shot_assist_bodypart = -1;
    std::int32_t last_shot_assist_actor_id = 0;
    std::uint64_t last_expanded_ms = 0;
    std::uint32_t sound_events_seen = 0;
    std::uint32_t sound_events_captured = 0;
    std::uint32_t sound_events_skipped = 0;
    std::uint32_t error8720_global_nonnull = 0;
    std::uint32_t error8720_source_nonnull = 0;
    std::uint64_t error8720_global_ptr = 0;
    std::uint64_t error8720_source_ptr = 0;
    std::uint64_t last_error_observe_ms = 0;
    char error8720_global_text[384]{};
    char error8720_source_text[384]{};
    std::uint64_t last_ray_caller_rva = 0;
    std::uint64_t last_threshold_caller_rva = 0;
    std::uint64_t last_function_event_ms = 0;
    std::uint64_t last_dependency_event_ms = 0;
    std::uint64_t last_rebuild_begin_ms = 0;
    std::uint64_t last_rebuild_end_ms = 0;
    std::uint32_t rebuild_calls = 0;
    std::uint32_t rebuild_reentrant_skips = 0;
    std::uint32_t dependency_anomalies = 0;
    std::uint32_t lifecycle_changes = 0;
    std::uint32_t ray_gate_threshold_pass = 0;
    std::uint32_t ray_gate_threshold_fail = 0;
    std::uint32_t ray_expanded_math_fail = 0;
    std::uint32_t ray_nonfinite_reject = 0;
    std::uint32_t error_watch_polls = 0;
    std::uint32_t error_watch_changes = 0;
    std::uint32_t native_policy_clears = 0;
    std::uint32_t error_watch_ready = 0;
    std::uint64_t error_source_field_addr = 0;
    std::uint64_t error_global_field_addr = 0;
    std::uint64_t last_error_watch_ms = 0;
    std::uint64_t last_error_change_ms = 0;
    std::uint64_t match_manager = 0;
    std::uint64_t last_match_manager_ms = 0;
    std::uint64_t last_match_command_ms = 0;
    std::uint32_t match_manager_source = 0; // 1 ctor hook, 2 static getter
    std::uint32_t match_manager_captures = 0;
    std::uint32_t calls_match_manager_ctor = 0;
    std::uint32_t calls_start_matchmaking = 0;
    std::uint32_t match_commands_processed = 0;
    std::uint32_t match_commands_dispatched = 0;
    std::uint32_t match_commands_binding_pending = 0;
    std::int32_t last_match_response_code = -1;
    std::uint32_t reserved_diag[3]{};
    char build[64]{};
};


enum RuntimeLogCode : std::uint32_t {
    RLC_RUNTIME = 1u,
    RLC_CONTROL = 2u,
    RLC_POLICY = 3u,
    RLC_RAY_EXPANDED = 10u,
    RLC_THRESHOLD_EXPANDED = 11u,
    RLC_HITBOX_SCALE = 12u,
    RLC_SHOT_ASSIST = 13u,
    RLC_ERROR8720_SOURCE = 20u,
    RLC_ERROR8720_GLOBAL = 21u,
    RLC_ERROR8720_ARMED = 22u,
    RLC_ERROR8720_WATCH = 23u,
    RLC_TELEMETRY = 30u,
    RLC_FUNCTION = 31u,
    RLC_DEPENDENCY = 32u,
    RLC_LIFECYCLE = 33u,
    RLC_RAY_DECISION = 34u,
    RLC_THRESHOLD_DECISION = 35u,
    RLC_REBUILD = 36u,
    RLC_WATCHDOG = 37u,
    RLC_ANOMALY = 38u,
    RLC_BREADCRUMB = 39u,
    RLC_MATCH_MANAGER = 40u,
    RLC_MATCH_COMMAND = 41u,
};

struct RuntimeLogEvent {
    // seq e gravado por ultimo pelo runtime e funciona como commit marker.
    std::uint64_t seq = 0;
    std::uint64_t timestamp_ms = 0;
    std::uint32_t code = 0;
    std::uint32_t tid = 0;
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    std::uint64_t c = 0;
    std::uint64_t d = 0;
    char text[kRuntimeLogText]{};
};

struct RuntimeSharedBlock {
    std::uint32_t magic = kRuntimeMagic;
    std::uint32_t version = kRuntimeVersion;
    std::uint32_t size = sizeof(RuntimeSharedBlock);
    std::uint32_t reserved0 = 0;
    std::uint64_t control_revision = 0;
    RuntimeControl control{};
    std::uint64_t snapshot_revision = 0;
    RuntimeSnapshot snapshot{};
    RuntimeStatus status{};
    std::uint64_t match_command_revision = 0;
    RuntimeMatchCommand match_command{};
    std::uint64_t match_result_revision = 0;
    RuntimeMatchResult match_result{};
    std::uint64_t log_write_seq = 0;
    RuntimeLogEvent log_events[kRuntimeLogSlots]{};
};

static_assert(std::is_standard_layout<RuntimeSharedBlock>::value, "runtime protocol must be POD-like");

} // namespace V25Port
