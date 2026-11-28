#pragma once

// Every build-dependent number for the target lives here and nowhere else.
// Nothing in this file is a value read off a real build: no dump was supplied,
// so every entry ships as Tier::Unknown and its feature is gated at runtime.
// Fill them from offsets.json (CONFIG tab -> Save offsets template) or edit the
// defaults once a dump exists. Provenance travels with the value.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rr {

enum class AddrKind : std::uint8_t {
    Unknown,
    FileOffset,   // byte position inside the file on disk
    Rva,          // module-relative, add the runtime image base
    RuntimeVa,    // absolute address in the target process
    Size,         // a stride or structure size in bytes
    Value,        // a raw game value (enum member, class id)
};

enum class Tier : std::uint8_t {
    Unknown,      // not supplied; feature gated off
    Derived,      // computed from a confirmed structure, or supplied without a build tag
    Confirmed,    // read from a dump of the running build
};

struct Offset {
    std::uint64_t value = 0;
    AddrKind kind = AddrKind::Unknown;
    Tier tier = Tier::Unknown;
    std::string build = "n/a";
    std::string source = "not supplied";
    bool verified_live = false;

    bool known() const { return tier != Tier::Unknown; }
    bool stale() const { return tier != Tier::Unknown && !verified_live; }
};

struct OffsetTable {
    // --- module globals, expressed as RVA unless the JSON says otherwise -----
    Offset entity_list;        // -> pointer to the entity array
    Offset entity_count;       // -> int32 live entity count
    Offset local_player;       // -> pointer to the local pawn
    Offset view_matrix;        // -> 4x4 float view-projection

    // --- entity-relative field offsets --------------------------------------
    Offset ent_position;
    Offset ent_head_position;
    Offset ent_health;
    Offset ent_max_health;
    Offset ent_team;
    Offset ent_name;
    Offset ent_class_id;
    Offset ent_is_alive;

    // --- loot ---------------------------------------------------------------
    Offset ent_is_loot;
    Offset ent_loot_timer;
    Offset ent_loot_name;
    Offset loot_class_id;      // AddrKind::Value, matched against ent_class_id

    // --- local pawn only ----------------------------------------------------
    Offset local_position;
    Offset local_velocity;
    Offset local_view_angles;
    Offset local_move_mode;
    Offset local_gravity_scale;
    Offset local_interact_range;

    // --- layout -------------------------------------------------------------
    Offset entity_stride;      // AddrKind::Size
    Offset noclip_mode_on;     // AddrKind::Value, written into local_move_mode

    // --- camera (freecam) ---------------------------------------------------
    Offset camera_position;    // Rva to world-space Vec3 of the active camera

    // --- sky / environment --------------------------------------------------
    Offset sky_enabled;        // FileOffset bool byte: 1 = on, 0 = off
    Offset sky_brightness;     // FileOffset float multiplier
    Offset sky_color;          // FileOffset first float of zenith colour (R,G,B)
    Offset sky_horizon_color;  // FileOffset first float of horizon colour (R,G,B)
    Offset sky_rotation;       // FileOffset float rotation (degrees or radians)
    Offset sun_enabled;        // FileOffset bool byte for sun visibility

    // --- fog ----------------------------------------------------------------
    Offset fog_enabled;        // FileOffset bool byte: 1 = on, 0 = off
    Offset fog_density;        // FileOffset float exponential density
    Offset fog_start_distance; // FileOffset float linear-fog start world units
    Offset fog_opacity;        // FileOffset float 0-1 max alpha
    Offset fog_color;          // FileOffset first float of fog colour (R,G,B)

    // --- extended entity fields ---------------------------------------------
    Offset ent_role;           // FileOffset int32: 0=police 1=criminal 2=civilian
    Offset ent_is_knocked;     // FileOffset bool byte: 1 = knocked
    Offset ent_knockout_timer; // FileOffset float: seconds remaining in knocked state
    Offset ent_weapon_name;    // FileOffset char[] or char* current weapon name
    Offset ent_armor;          // FileOffset float current armor value
    Offset ent_loot_value;     // FileOffset float display value (currency)

    // --- extended class ids -------------------------------------------------
    Offset fence_cash_class_id; // AddrKind::Value, matched against ent_class_id
    Offset vehicle_class_id;    // AddrKind::Value, matched against ent_class_id

    // Structural facts about the container, not addresses. Defaults are
    // assumptions and only take effect once the offsets they describe are known.
    bool list_is_array_of_pointers = true;
    bool name_is_pointer = true;
    bool layout_confirmed = false;

    std::string build_label = "unknown";
};

struct OffsetField {
    const char* key;
    Offset OffsetTable::* member;
    AddrKind expected;
    const char* note;
};

OffsetTable& Offsets();

const OffsetField* OffsetFields(std::size_t& count);

const char* ToString(AddrKind k);
const char* ToString(Tier t);

bool LoadOffsets(const std::string& path, std::string& error);
bool SaveOffsetTemplate(const std::string& path, std::string& error);

// One line per entry: key, kind, tier, value, build. For the CONFIG tab.
std::vector<std::string> DescribeOffsets();

// Count of entries that are still Tier::Unknown.
std::size_t UnknownOffsetCount();

}  // namespace rr
