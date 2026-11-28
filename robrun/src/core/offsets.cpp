#include "core/offsets.hpp"

#include <cstdio>

#include "core/json_lite.hpp"

namespace rr {
namespace {

OffsetTable g_offsets;

const OffsetField kFields[] = {
    {"entity_list", &OffsetTable::entity_list, AddrKind::Rva,
     "pointer-scan from a confirmed entity base, or xref the per-frame actor iteration"},
    {"entity_count", &OffsetTable::entity_count, AddrKind::Rva,
     "int32 sitting next to entity_list; watch it change as actors spawn"},
    {"local_player", &OffsetTable::local_player, AddrKind::Rva,
     "pointer that changes on respawn and matches your own pawn in the list"},
    {"view_matrix", &OffsetTable::view_matrix, AddrKind::Rva,
     "breakpoint on the constant-buffer upload before the first draw call"},
    {"ent_position", &OffsetTable::ent_position, AddrKind::FileOffset,
     "three contiguous floats that move when you move; confirm in ReClass"},
    {"ent_head_position", &OffsetTable::ent_head_position, AddrKind::FileOffset,
     "bone or capsule-top vector; leave unknown to derive from position + model_height"},
    {"ent_health", &OffsetTable::ent_health, AddrKind::FileOffset,
     "float or int32 that drops on damage; Cheat Engine value scan"},
    {"ent_max_health", &OffsetTable::ent_max_health, AddrKind::FileOffset,
     "constant near ent_health"},
    {"ent_team", &OffsetTable::ent_team, AddrKind::FileOffset,
     "small int that differs between you and an opponent and matches a squadmate"},
    {"ent_name", &OffsetTable::ent_name, AddrKind::FileOffset,
     "inline char array or char* ; set layout.name_is_pointer accordingly"},
    {"ent_class_id", &OffsetTable::ent_class_id, AddrKind::FileOffset,
     "int or pointer that is identical across entities of one kind"},
    {"ent_is_alive", &OffsetTable::ent_is_alive, AddrKind::FileOffset,
     "byte that flips on death; leave unknown to fall back to health > 0"},
    {"ent_is_loot", &OffsetTable::ent_is_loot, AddrKind::FileOffset,
     "byte flag on pickup actors; leave unknown and use loot_class_id instead"},
    {"ent_loot_timer", &OffsetTable::ent_loot_timer, AddrKind::FileOffset,
     "float that counts while a pickup is held; required for instant loot"},
    {"ent_loot_name", &OffsetTable::ent_loot_name, AddrKind::FileOffset,
     "display string on the pickup actor"},
    {"loot_class_id", &OffsetTable::loot_class_id, AddrKind::Value,
     "the ent_class_id value observed on a pickup actor"},
    {"local_position", &OffsetTable::local_position, AddrKind::FileOffset,
     "same field as ent_position when the local pawn shares the class"},
    {"local_velocity", &OffsetTable::local_velocity, AddrKind::FileOffset,
     "three floats that go to zero when you stand still"},
    {"local_view_angles", &OffsetTable::local_view_angles, AddrKind::FileOffset,
     "two or three floats that change only when you turn; note pitch sign"},
    {"local_move_mode", &OffsetTable::local_move_mode, AddrKind::FileOffset,
     "small enum that changes between walking, falling and swimming"},
    {"local_gravity_scale", &OffsetTable::local_gravity_scale, AddrKind::FileOffset,
     "float, usually 1.0 while grounded"},
    {"local_interact_range", &OffsetTable::local_interact_range, AddrKind::FileOffset,
     "float compared against pickup distance; found by scanning at the edge of a prompt"},
    {"entity_stride", &OffsetTable::entity_stride, AddrKind::Size,
     "difference between two consecutive entries in the entity array"},
    {"noclip_mode_on", &OffsetTable::noclip_mode_on, AddrKind::Value,
     "the local_move_mode value observed while flying or swimming"},
    {"camera_position", &OffsetTable::camera_position, AddrKind::Rva,
     "world-space Vec3 of the active camera; override to detach the view from the pawn"},
    {"sky_enabled", &OffsetTable::sky_enabled, AddrKind::Rva,
     "byte that toggles the sky box; 0 = no sky, 1 = normal"},
    {"sky_brightness", &OffsetTable::sky_brightness, AddrKind::Rva,
     "float multiplier applied to the entire sky; 1.0 = normal"},
    {"sky_color", &OffsetTable::sky_color, AddrKind::Rva,
     "first float of the sky zenith colour (R,G,B)"},
    {"sky_horizon_color", &OffsetTable::sky_horizon_color, AddrKind::Rva,
     "first float of the horizon colour blend (R,G,B)"},
    {"sky_rotation", &OffsetTable::sky_rotation, AddrKind::Rva,
     "float rotation of the sky box; check whether the game uses degrees or radians"},
    {"sun_enabled", &OffsetTable::sun_enabled, AddrKind::Rva,
     "byte that toggles the sun / directional light"},
    {"fog_enabled", &OffsetTable::fog_enabled, AddrKind::Rva,
     "byte that toggles the global fog; 0 = no fog, 1 = normal"},
    {"fog_density", &OffsetTable::fog_density, AddrKind::Rva,
     "float exponential-fog density; small values, typically 0.001-0.1"},
    {"fog_start_distance", &OffsetTable::fog_start_distance, AddrKind::Rva,
     "float linear-fog start in world units"},
    {"fog_opacity", &OffsetTable::fog_opacity, AddrKind::Rva,
     "float 0-1 ceiling for fog alpha"},
    {"fog_color", &OffsetTable::fog_color, AddrKind::Rva,
     "first float of the fog colour (R,G,B)"},
    {"ent_role", &OffsetTable::ent_role, AddrKind::FileOffset,
     "int32 role enum on the pawn: 0=police 1=criminal 2=civilian; watch it differ between roles"},
    {"ent_is_knocked", &OffsetTable::ent_is_knocked, AddrKind::FileOffset,
     "byte flag set when the entity is knocked/downed but not dead"},
    {"ent_knockout_timer", &OffsetTable::ent_knockout_timer, AddrKind::FileOffset,
     "float counting down while knocked; use with the scene clock to filter stale state"},
    {"ent_weapon_name", &OffsetTable::ent_weapon_name, AddrKind::FileOffset,
     "char[] or char* holding the current weapon name; set layout.name_is_pointer accordingly"},
    {"ent_armor", &OffsetTable::ent_armor, AddrKind::FileOffset,
     "float armor / shield value; watch it change on hit"},
    {"ent_loot_value", &OffsetTable::ent_loot_value, AddrKind::FileOffset,
     "float or int representing the item's currency value"},
    {"fence_cash_class_id", &OffsetTable::fence_cash_class_id, AddrKind::Value,
     "ent_class_id value observed on fence/cash pickup actors"},
    {"vehicle_class_id", &OffsetTable::vehicle_class_id, AddrKind::Value,
     "ent_class_id value observed on driveable vehicle actors"},
};

constexpr std::size_t kFieldCount = sizeof(kFields) / sizeof(kFields[0]);

AddrKind KindFromString(const std::string& s, AddrKind fallback) {
    if (s == "file" || s == "fileoffset" || s == "file_offset") return AddrKind::FileOffset;
    if (s == "rva") return AddrKind::Rva;
    if (s == "va" || s == "runtimeva" || s == "runtime_va") return AddrKind::RuntimeVa;
    if (s == "size" || s == "stride") return AddrKind::Size;
    if (s == "value") return AddrKind::Value;
    if (s == "unknown") return AddrKind::Unknown;
    return fallback;
}

Tier TierFromString(const std::string& s, Tier fallback) {
    if (s == "confirmed") return Tier::Confirmed;
    if (s == "derived") return Tier::Derived;
    if (s == "unknown") return Tier::Unknown;
    return fallback;
}

}  // namespace

OffsetTable& Offsets() { return g_offsets; }

const OffsetField* OffsetFields(std::size_t& count) {
    count = kFieldCount;
    return kFields;
}

const char* ToString(AddrKind k) {
    switch (k) {
        case AddrKind::FileOffset: return "file";
        case AddrKind::Rva: return "rva";
        case AddrKind::RuntimeVa: return "va";
        case AddrKind::Size: return "size";
        case AddrKind::Value: return "value";
        case AddrKind::Unknown: break;
    }
    return "unknown";
}

const char* ToString(Tier t) {
    switch (t) {
        case Tier::Confirmed: return "confirmed";
        case Tier::Derived: return "derived";
        case Tier::Unknown: break;
    }
    return "unknown";
}

bool LoadOffsets(const std::string& path, std::string& error) {
    std::string text;
    if (!json::ReadFile(path, text, error)) {
        return false;
    }
    const auto parsed = json::Parse(text);
    if (!parsed.has_value()) {
        error = "offsets file is not a flat JSON object: " + path;
        return false;
    }
    const json::Object& o = *parsed;

    g_offsets.build_label = json::GetStr(o, "build", "unknown");
    g_offsets.list_is_array_of_pointers =
        json::GetBool(o, "layout.list_is_array_of_pointers", g_offsets.list_is_array_of_pointers);
    g_offsets.name_is_pointer = json::GetBool(o, "layout.name_is_pointer", g_offsets.name_is_pointer);
    g_offsets.layout_confirmed = json::GetBool(o, "layout.confirmed", false);

    for (std::size_t i = 0; i < kFieldCount; ++i) {
        const OffsetField& f = kFields[i];
        const std::string key(f.key);
        if (!json::Has(o, key)) {
            continue;
        }
        Offset entry;
        entry.value = json::GetU64(o, key, 0);
        entry.kind = KindFromString(json::GetStr(o, key + ".kind", ""), f.expected);
        entry.build = json::GetStr(o, key + ".build", g_offsets.build_label);
        entry.source = json::GetStr(o, key + ".source", path);
        entry.verified_live = json::GetBool(o, key + ".verified", false);

        // A value with no explicit tier is a hypothesis, never a confirmed read.
        const Tier implied = entry.value != 0 ? Tier::Derived : Tier::Unknown;
        entry.tier = TierFromString(json::GetStr(o, key + ".tier", ""), implied);
        if (entry.tier != Tier::Unknown && entry.value == 0 && entry.kind != AddrKind::Value) {
            // Zero is only a real value for AddrKind::Value; elsewhere treat it as unset.
            entry.tier = Tier::Unknown;
            entry.kind = AddrKind::Unknown;
        }
        g_offsets.*f.member = entry;
    }
    return true;
}

bool SaveOffsetTemplate(const std::string& path, std::string& error) {
    json::Writer w;
    w.Str("build", g_offsets.build_label);
    w.Bool("layout.list_is_array_of_pointers", g_offsets.list_is_array_of_pointers);
    w.Bool("layout.name_is_pointer", g_offsets.name_is_pointer);
    w.Bool("layout.confirmed", g_offsets.layout_confirmed);
    for (std::size_t i = 0; i < kFieldCount; ++i) {
        const OffsetField& f = kFields[i];
        const Offset& e = g_offsets.*f.member;
        const std::string key(f.key);
        w.Hex(key, e.value);
        w.Str(key + ".kind", ToString(e.kind != AddrKind::Unknown ? e.kind : f.expected));
        w.Str(key + ".tier", ToString(e.tier));
        w.Str(key + ".build", e.build);
        w.Str(key + ".source", e.source);
        w.Bool(key + ".verified", e.verified_live);
        w.Str(key + ".note", f.note);
    }
    return json::WriteFile(path, w.Finish(), error);
}

std::vector<std::string> DescribeOffsets() {
    std::vector<std::string> out;
    out.reserve(kFieldCount + 1);
    out.emplace_back("build: " + g_offsets.build_label);
    for (std::size_t i = 0; i < kFieldCount; ++i) {
        const OffsetField& f = kFields[i];
        const Offset& e = g_offsets.*f.member;
        char buf[320];
        std::snprintf(buf, sizeof(buf), "%-22s %-7s %-9s 0x%llX  %s%s", f.key,
                      ToString(e.kind), ToString(e.tier),
                      static_cast<unsigned long long>(e.value), e.build.c_str(),
                      e.stale() ? "  [not verified live]" : "");
        out.emplace_back(buf);
    }
    return out;
}

std::size_t UnknownOffsetCount() {
    std::size_t n = 0;
    for (std::size_t i = 0; i < kFieldCount; ++i) {
        if (!(g_offsets.*kFields[i].member).known()) {
            ++n;
        }
    }
    return n;
}

}  // namespace rr
