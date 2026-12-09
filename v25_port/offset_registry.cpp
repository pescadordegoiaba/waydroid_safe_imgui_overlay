#include "offset_registry.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace V25Port {
namespace {

std::string trim(std::string value) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(), value.end());
    return value;
}

std::optional<std::uintptr_t> parse_offset(const std::string& text) {
    std::string value = trim(text);
    if (value.empty() || value == "?" || value == "TODO") return std::nullopt;
    try {
        std::size_t consumed = 0;
        const auto parsed = std::stoull(value, &consumed, 0);
        if (consumed != value.size()) return std::nullopt;
        return static_cast<std::uintptr_t>(parsed);
    } catch (...) {
        return std::nullopt;
    }
}

void add(std::unordered_map<std::string, OffsetBinding>& out,
         const char* key, BindingKind kind, const char* note) {
    OffsetBinding binding;
    binding.key = key;
    binding.kind = kind;
    binding.note = note;
    out.emplace(binding.key, std::move(binding));
}

} // namespace

const char* binding_kind_name(BindingKind kind) {
    switch (kind) {
        case BindingKind::Function: return "function";
        case BindingKind::Field: return "field";
        case BindingKind::StaticField: return "static";
        case BindingKind::Patch: return "patch";
        case BindingKind::Metadata: return "metadata";
        default: return "unknown";
    }
}

BindingKind parse_binding_kind(const std::string& text) {
    std::string v = text;
    std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (v == "function" || v == "func") return BindingKind::Function;
    if (v == "field") return BindingKind::Field;
    if (v == "static" || v == "staticfield") return BindingKind::StaticField;
    if (v == "patch") return BindingKind::Patch;
    if (v == "metadata") return BindingKind::Metadata;
    return BindingKind::Unknown;
}

OffsetRegistry::OffsetRegistry() { reset(); }

void OffsetRegistry::reset() {
    bindings_.clear();
    auto confirmed = [&](const char* key, std::uintptr_t rva, BindingKind kind, const char* note) {
        add(bindings_, key, kind, note);
        auto* b = find(key); if (b) b->offset = rva;
    };
    // Build alvo: Unity 6000.3.29f1 (96d2fe17529c), Android x86_64.
    // RVAs de 6000.3.13f1 nao foram reutilizados. So entra aqui o que o
    // metadata+CodeGenModule ou o disassembly da lib instalada confirmou.
    confirmed("runtime_actor_manager.get_actor_values", 0x1B44E30, BindingKind::Function, "manager+0x70 -> ReadOnlySpan<RuntimeActor>");
    add(bindings_, "runtime_actor_manager.get_current_actor", BindingKind::Function, "6000.3.29f1: nao confirmado");
    confirmed("runtime_actor_manager.get_current_player_data", 0x1B5313E, BindingKind::Function, "manager+0x58 map -> PlayerData");
    add(bindings_, "runtime_actor_manager.register_actor", BindingKind::Function, "6000.3.29f1: nao confirmado");
    confirmed("runtime_actor_manager.provider_class_slot", 0x319F888, BindingKind::StaticField, "static_fields+0x8 -> provider+0x30 -> manager");
    confirmed("runtime_actor_manager.get_current_player_id", 0x1B506E5, BindingKind::Function, "manager+0x88 state -> int");
    confirmed("runtime_actor.get_position", 0x1B80044, BindingKind::Function, "Vector3 em actor+0x2B8/+0x2C0 (xmm0/xmm1)");
    add(bindings_, "runtime_actor.is_dead", BindingKind::Function, "6000.3.29f1: nao confirmado");
    add(bindings_, "runtime_actor.get_player_id", BindingKind::Function, "sem getter dedicado; runtime le PlayerData+0x30 via actor+0x138");
    confirmed("runtime_actor.get_team", 0x1B870A7, BindingKind::Function, "PlayerData+0xA8 state, state+0xC8 reactive<int>");
    confirmed("runtime_actor.hitbox_owner_list", 0x48, BindingKind::Field, "manager+0x48 array de owners; cada owner tem hitboxes em +0x110");
    confirmed("runtime_actor.hitbox_array", 0x110, BindingKind::Field, "array de hitboxes no owner de manager+0x48");
    confirmed("runtime_actor.player_data", 0x138, BindingKind::Field, "RuntimeActor PlayerData");
    confirmed("runtime_actor.get_current", 0x1B56016, BindingKind::Function, "find do ator local por player id");
    confirmed("reactive.get_value", 0x1ECDE25, BindingKind::Function, "self,out,MethodInfo em RDX; callsite do team");
    add(bindings_, "health.decode", BindingKind::Function, "6000.3.29f1: nao confirmado");
    confirmed("metadata.initialize", 0x13F3983, BindingKind::Function, "lazy MethodInfo init; call de Camera.main");
    confirmed("metadata.team_method_slot", 0x31CB830, BindingKind::StaticField, "Reactive<int> MethodInfo slot do getter de team");
    add(bindings_, "metadata.string_method_slot", BindingKind::StaticField, "6000.3.29f1: nao confirmado");
    add(bindings_, "metadata.health_method_slot", BindingKind::StaticField, "6000.3.29f1: nao confirmado");
    confirmed("camera.world_to_screen", 0x2B81880, BindingKind::Function, "WorldToScreenPoint(Vector3) wrapper eye=2");
    confirmed("camera.get_main", 0x2B822F1, BindingKind::Function, "Camera.main");
    confirmed("camera.pixel_width", 0x2B80250, BindingKind::Function, "pixelWidth");
    confirmed("camera.pixel_height", 0x2B802E4, BindingKind::Function, "pixelHeight");
    confirmed("transform.get_position", 0x2BD059A, BindingKind::Function, "Transform.position");
    confirmed("transform.world_to_local", 0x2BD102F, BindingKind::Function, "Matrix4x4 hidden-sret SysV");
    confirmed("transform.transform_point", 0x2BD1B67, BindingKind::Function, "TransformPoint(Vector3)");
    confirmed("gameobject.get_transform", 0x2BC30E8, BindingKind::Function, "GameObject.transform");
    confirmed("hitbox.raycast", 0x1A5D102, BindingKind::Function, "O8097A2E6D overload; Ray stack +0x100 em r13");
    confirmed("hitbox.threshold_raycast", 0x1A5CDC3, BindingKind::Function, "O8097A2E6D overload; Ray stack +0x100 em r12");
    confirmed("hitbox.geometry.center", 0x20, BindingKind::Field, "Geometry local center; movss no raycast");
    confirmed("hitbox.geometry.transform", 0x38, BindingKind::Field, "Geometry cached Transform; mov rsi,[rdi+0x38]");
    confirmed("hitbox.entry.bodypart", 0x20, BindingKind::Field, "BodyPart enum; loop de 0x1B55B08");
    confirmed("hitbox.entry.geometry", 0x28, BindingKind::Field, "Geometry pointer; loop de 0x1B55B08");
    confirmed("frame.late_update", 0x1AB06AC, BindingKind::Function, "LateUpdate; carrega this+0x40");
    confirmed("esp.audio_event", 0x1721FBB, BindingKind::Function, "chama GameObject.get_transform");
    add(bindings_, "esp.bomb_update", BindingKind::Function, "6000.3.29f1: nao confirmado");

    add(bindings_, "weapon.prepared_shot_ray", BindingKind::Function, "silent aim pendente");
    add(bindings_, "weapon.spread", BindingKind::Function, "no spread pendente");
    add(bindings_, "weapon.recoil", BindingKind::Function, "recoil pendente");
    add(bindings_, "weapon.wall_shot", BindingKind::Function, "wall shot pendente");
    add(bindings_, "weapon.shot_result", BindingKind::Function, "magic bullet pendente");
    add(bindings_, "aim_assist.parameters", BindingKind::Function, "aim assist pendente");
    add(bindings_, "movement.noclip", BindingKind::Function, "pendente");
    add(bindings_, "movement.position", BindingKind::Function, "pendente");
    add(bindings_, "movement.speed", BindingKind::Field, "pendente");
    add(bindings_, "movement.collision", BindingKind::Function, "pendente");
    add(bindings_, "player.god_mode", BindingKind::Function, "pendente");
    add(bindings_, "player.anti_freeze", BindingKind::Function, "pendente");
    add(bindings_, "player.flash", BindingKind::Function, "pendente");
    add(bindings_, "player.smoke", BindingKind::Function, "pendente");
    add(bindings_, "player.occlusion", BindingKind::Function, "pendente");
    add(bindings_, "skin.catalog", BindingKind::Metadata, "pendente");
    add(bindings_, "skin.apply", BindingKind::Function, "pendente");
    add(bindings_, "skin.refresh", BindingKind::Function, "pendente");
    add(bindings_, "quality.set_target_fps", BindingKind::Function, "pendente");
    add(bindings_, "quality.set_vsync", BindingKind::Function, "pendente");
    add(bindings_, "quality.set_lod_bias", BindingKind::Function, "pendente");
    add(bindings_, "quality.set_mipmap_limit", BindingKind::Function, "pendente");
    add(bindings_, "mesh.lod", BindingKind::Function, "pendente");
}

bool OffsetRegistry::load_ini(const std::string& path, std::string& error) {
    std::ifstream file(path);
    if (!file) {
        error = "nao foi possivel abrir " + path;
        return false;
    }

    std::string line;
    std::size_t line_no = 0;
    while (std::getline(file, line)) {
        ++line_no;
        const auto hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        line = trim(line);
        if (line.empty() || line.front() == '[') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));

        // Formato: chave = modulo,offset,kind
        std::stringstream ss(value);
        std::string module, offset_text, kind_text;
        std::getline(ss, module, ',');
        std::getline(ss, offset_text, ',');
        std::getline(ss, kind_text, ',');
        module = trim(module);
        offset_text = trim(offset_text);
        kind_text = trim(kind_text);
        if (module.empty()) module = "libil2cpp.so";

        auto* binding = find(key);
        if (!binding) {
            OffsetBinding extra;
            extra.key = key;
            bindings_.emplace(key, std::move(extra));
            binding = find(key);
        }
        binding->module = module;
        binding->kind = kind_text.empty() ? binding->kind : parse_binding_kind(kind_text);
        const auto parsed = parse_offset(offset_text);
        binding->offset = parsed.value_or(0);
    }
    error.clear();
    return true;
}

bool OffsetRegistry::save_ini(const std::string& path, std::string& error) const {
    std::ofstream file(path, std::ios::trunc);
    if (!file) {
        error = "nao foi possivel gravar " + path;
        return false;
    }
    file << "# V25 -> Waydroid offset profile\n"
            "# Formato: chave = modulo,offset,kind\n"
            "# offset vazio/0 = ainda nao confirmado por RE.\n\n";
    for (const auto& binding : all()) {
        file << binding.key << " = " << binding.module << ',';
        if (binding.offset != 0) file << "0x" << std::hex << binding.offset << std::dec;
        file << ',' << binding_kind_name(binding.kind);
        if (!binding.note.empty()) file << " # " << binding.note;
        file << '\n';
    }
    error.clear();
    return true;
}

const OffsetBinding* OffsetRegistry::find(const std::string& key) const {
    const auto it = bindings_.find(key);
    return it == bindings_.end() ? nullptr : &it->second;
}

OffsetBinding* OffsetRegistry::find(const std::string& key) {
    const auto it = bindings_.find(key);
    return it == bindings_.end() ? nullptr : &it->second;
}

bool OffsetRegistry::set(const std::string& key, const std::string& module,
                         std::uintptr_t offset, BindingKind kind) {
    auto* binding = find(key);
    if (!binding) return false;
    binding->module = module.empty() ? "libil2cpp.so" : module;
    binding->offset = offset;
    if (kind != BindingKind::Unknown) binding->kind = kind;
    return true;
}

std::vector<OffsetBinding> OffsetRegistry::all() const {
    std::vector<OffsetBinding> result;
    result.reserve(bindings_.size());
    for (const auto& [_, binding] : bindings_) result.push_back(binding);
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.key < b.key;
    });
    return result;
}

std::size_t OffsetRegistry::resolved_count() const {
    std::size_t count = 0;
    for (const auto& [_, binding] : bindings_) count += binding.resolved() ? 1U : 0U;
    return count;
}

} // namespace V25Port
