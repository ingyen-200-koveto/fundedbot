#include "game/world.hpp"

#include <algorithm>
#include <cstdio>

namespace rr {
namespace {

constexpr std::size_t kPointerSize = sizeof(std::uintptr_t);

UpAxis AxisOf(const Settings& s) {
    return s.misc.up_axis == 1 ? UpAxis::Y : UpAxis::Z;
}

// A field offset is only usable as a displacement from an object base.
bool FieldOf(const Offset& o, std::uint64_t& out) {
    if (!o.known()) {
        return false;
    }
    if (o.kind != AddrKind::FileOffset && o.kind != AddrKind::Size) {
        return false;  // module globals are addresses, not displacements
    }
    out = o.value;
    return true;
}

bool ReadFieldVec3(const Process& p, std::uintptr_t base, const Offset& o, float limit,
                   Vec3& out) {
    std::uint64_t field = 0;
    if (!FieldOf(o, field)) {
        return false;
    }
    Vec3 value{};
    if (!p.Read(base + static_cast<std::uintptr_t>(field), value)) {
        return false;
    }
    if (!PlausibleCoord(value, limit)) {
        return false;
    }
    out = value;
    return true;
}

bool ReadFieldFloat(const Process& p, std::uintptr_t base, const Offset& o, float& out) {
    std::uint64_t field = 0;
    if (!FieldOf(o, field)) {
        return false;
    }
    float value = 0.0f;
    if (!p.Read(base + static_cast<std::uintptr_t>(field), value)) {
        return false;
    }
    if (!std::isfinite(value)) {
        return false;
    }
    out = value;
    return true;
}

bool ReadFieldI32(const Process& p, std::uintptr_t base, const Offset& o, std::int32_t& out) {
    std::uint64_t field = 0;
    if (!FieldOf(o, field)) {
        return false;
    }
    return p.Read(base + static_cast<std::uintptr_t>(field), out);
}

bool ReadFieldU32(const Process& p, std::uintptr_t base, const Offset& o, std::uint32_t& out) {
    std::uint64_t field = 0;
    if (!FieldOf(o, field)) {
        return false;
    }
    return p.Read(base + static_cast<std::uintptr_t>(field), out);
}

bool ReadFieldByte(const Process& p, std::uintptr_t base, const Offset& o, std::uint8_t& out) {
    std::uint64_t field = 0;
    if (!FieldOf(o, field)) {
        return false;
    }
    return p.Read(base + static_cast<std::uintptr_t>(field), out);
}

}  // namespace

void World::PushStatus(std::string line) { status_.emplace_back(std::move(line)); }

bool World::StatusChanged() {
    const bool changed = status_dirty_;
    status_dirty_ = false;
    return changed;
}

const Entity* World::FindByBase(std::uintptr_t base) const {
    if (base == 0) {
        return nullptr;
    }
    for (const Entity& e : entities_) {
        if (e.base == base) {
            return &e;
        }
    }
    return nullptr;
}

void World::BuildCapabilities(const Process& process) {
    const OffsetTable& t = Offsets();
    Capability c{};

    c.entities = t.entity_list.known() && process.Resolve(t.entity_list) != 0;
    if (c.entities && !t.list_is_array_of_pointers && !t.entity_stride.known()) {
        c.entities = false;
        PushStatus("entity list: inline array selected but entity_stride is unknown");
    }
    if (!t.entity_list.known()) {
        PushStatus("entity list: entity_list unknown - ESP and aim have no targets");
    }

    c.view_matrix = t.view_matrix.known() && process.Resolve(t.view_matrix) != 0;
    if (!t.view_matrix.known()) {
        PushStatus("projection: view_matrix unknown - screen drawing and screen-FOV aim are off");
    }

    c.local = t.local_player.known() && process.Resolve(t.local_player) != 0;
    if (!t.local_player.known()) {
        PushStatus("local pawn: local_player unknown - team checks and noclip are off");
    }

    c.positions = t.ent_position.known();
    if (!c.positions) {
        PushStatus("entity fields: ent_position unknown - no world positions");
    }
    c.health = t.ent_health.known();
    c.teams = t.ent_team.known();
    c.names = t.ent_name.known();
    c.loot_flagged = t.ent_is_loot.known() || (t.ent_class_id.known() && t.loot_class_id.known());
    if (!c.loot_flagged) {
        PushStatus("loot: needs ent_is_loot, or ent_class_id plus loot_class_id - loot ESP is off");
    }
    c.loot_timer = t.ent_loot_timer.known();
    if (!c.loot_timer) {
        PushStatus("loot: ent_loot_timer unknown - instant loot is off");
    }
    c.interact_range = t.local_interact_range.known();
    c.local_position = t.local_position.known() || t.ent_position.known();
    c.move_mode = t.local_move_mode.known() && t.noclip_mode_on.known();
    if (!c.move_mode) {
        PushStatus("noclip: needs local_move_mode and noclip_mode_on - move-mode path is off");
    }
    c.gravity = t.local_gravity_scale.known();
    c.angles = t.local_view_angles.known();
    if (!c.angles) {
        PushStatus("aim: local_view_angles unknown - angular FOV mode is off");
    }
    if (!t.ent_head_position.known() && c.positions) {
        PushStatus("esp: ent_head_position unknown - head derived from position + misc.model_height");
    }
    if (!process.Writable()) {
        PushStatus("handle: opened read-only - noclip, instant loot and range override are off");
    }
    // extended caps
    c.roles = t.ent_role.known();
    c.knocked = t.ent_is_knocked.known();
    c.armor_field = t.ent_armor.known();
    c.weapons = t.ent_weapon_name.known();
    c.vehicles = t.vehicle_class_id.known();
    c.fence_cash = t.fence_cash_class_id.known();
    c.loot_value = t.ent_loot_value.known();
    caps_ = c;
}

void World::ReadViewMatrix(const Process& process) {
    view_matrix_valid_ = false;
    const std::uintptr_t addr = process.Resolve(Offsets().view_matrix);
    if (addr == 0) {
        return;
    }
    Matrix4 m{};
    if (!process.ReadRaw(addr, &m, sizeof(m))) {
        return;
    }
    bool all_zero = true;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (!std::isfinite(m.m[r][c])) {
                return;
            }
            if (m.m[r][c] != 0.0f) {
                all_zero = false;
            }
        }
    }
    if (all_zero) {
        return;  // a zero matrix projects everything to the centre of the screen
    }
    view_projection_ = m;
    view_matrix_valid_ = true;
}

void World::ReadLocal(const Process& process, const Settings& settings) {
    local_ = LocalPlayer{};
    const OffsetTable& t = Offsets();
    const std::uintptr_t slot = process.Resolve(t.local_player);
    if (slot == 0) {
        return;
    }
    const auto base = process.ReadPointer(slot);
    if (!base.has_value()) {
        return;
    }
    local_.base = *base;
    local_.valid = true;

    const float limit = settings.misc.coord_limit;
    if (!ReadFieldVec3(process, local_.base, t.local_position, limit, local_.position)) {
        ReadFieldVec3(process, local_.base, t.ent_position, limit, local_.position);
    }
    Vec3 angles{};
    if (ReadFieldVec3(process, local_.base, t.local_view_angles, 1.0e4f, angles)) {
        local_.view_angles = NormalizeAngles(angles);
        local_.angles_valid = true;
    }
    std::int32_t team = -1;
    if (ReadFieldI32(process, local_.base, t.ent_team, team)) {
        local_.team = team;
    }
    ReadFieldFloat(process, local_.base, t.ent_health, local_.health);
}

bool World::ReadEntity(const Process& process, const Settings& settings, std::uintptr_t base,
                       Entity& out) const {
    const OffsetTable& t = Offsets();
    const float limit = settings.misc.coord_limit;

    out = Entity{};
    out.base = base;

    if (!ReadFieldVec3(process, base, t.ent_position, limit, out.position)) {
        return false;  // no position means nothing downstream can use this entity
    }

    if (!ReadFieldVec3(process, base, t.ent_head_position, limit, out.head)) {
        // Derived from a confirmed structure: feet plus a configured model height.
        out.head = out.position + UpVector(AxisOf(settings)) * settings.misc.model_height;
        out.head_is_derived = true;
    }

    ReadFieldFloat(process, base, t.ent_health, out.health);
    ReadFieldFloat(process, base, t.ent_max_health, out.max_health);

    std::int32_t team = -1;
    if (ReadFieldI32(process, base, t.ent_team, team)) {
        out.team = team;
    }
    ReadFieldU32(process, base, t.ent_class_id, out.class_id);

    std::uint8_t alive_byte = 0;
    if (ReadFieldByte(process, base, t.ent_is_alive, alive_byte)) {
        out.alive = alive_byte != 0;
    } else {
        out.alive = out.health > 0.0f;
    }

    std::uint8_t loot_byte = 0;
    if (ReadFieldByte(process, base, t.ent_is_loot, loot_byte)) {
        out.is_loot = loot_byte != 0;
    } else if (t.ent_class_id.known() && t.loot_class_id.known()) {
        out.is_loot = out.class_id == static_cast<std::uint32_t>(t.loot_class_id.value);
    }

    float timer = 0.0f;
    if (ReadFieldFloat(process, base, t.ent_loot_timer, timer)) {
        out.loot_timer = timer;
        out.loot_timer_valid = true;
    }

    const Offset& name_field = out.is_loot && t.ent_loot_name.known() ? t.ent_loot_name : t.ent_name;
    std::uint64_t name_offset = 0;
    if (FieldOf(name_field, name_offset)) {
        const std::uintptr_t name_addr = base + static_cast<std::uintptr_t>(name_offset);
        if (t.name_is_pointer) {
            const auto ptr = process.ReadPointer(name_addr);
            if (ptr.has_value()) {
                process.ReadString(*ptr, 48, out.name);
            }
        } else {
            process.ReadString(name_addr, 48, out.name);
        }
    }

    // --- extended fields (gated on caps) ---
    if (caps_.roles) {
        std::int32_t role = -1;
        if (ReadFieldI32(process, base, t.ent_role, role)) {
            out.role = role;
        }
    }
    if (caps_.knocked) {
        std::uint8_t kn = 0;
        if (ReadFieldByte(process, base, t.ent_is_knocked, kn)) {
            out.is_knocked = kn != 0;
        }
        ReadFieldFloat(process, base, t.ent_knockout_timer, out.knockout_timer);
    }
    if (caps_.armor_field) {
        ReadFieldFloat(process, base, t.ent_armor, out.armor);
    }
    if (caps_.weapons) {
        std::uint64_t woff = 0;
        if (FieldOf(t.ent_weapon_name, woff)) {
            const std::uintptr_t waddr = base + static_cast<std::uintptr_t>(woff);
            if (t.name_is_pointer) {
                const auto ptr = process.ReadPointer(waddr);
                if (ptr.has_value()) {
                    process.ReadString(*ptr, 32, out.weapon_name);
                }
            } else {
                process.ReadString(waddr, 32, out.weapon_name);
            }
        }
    }
    if (caps_.vehicles && t.vehicle_class_id.known()) {
        out.is_vehicle = out.class_id == static_cast<std::uint32_t>(t.vehicle_class_id.value);
    }
    if (caps_.loot_value) {
        ReadFieldFloat(process, base, t.ent_loot_value, out.loot_value);
    }
    if (caps_.fence_cash && t.fence_cash_class_id.known()) {
        // fence cash objects have a special class id; loot_value holds the amount
        if (out.class_id == static_cast<std::uint32_t>(t.fence_cash_class_id.value)) {
            out.is_loot = true;
        }
    }

    if (local_.valid) {
        out.distance = Distance(local_.position, out.position);
    }
    return true;
}

void World::Refresh(const Process& process, const Settings& settings) {
    ++frame_;
    entities_.clear();
    status_.clear();
    view_matrix_valid_ = false;

    if (!process.Attached() || !process.Alive()) {
        PushStatus("target: not attached");
        caps_ = Capability{};
        if (status_ != previous_status_) {
            previous_status_ = status_;
            status_dirty_ = true;
        }
        return;
    }

    BuildCapabilities(process);
    ReadViewMatrix(process);
    ReadLocal(process, settings);

    if (caps_.entities && caps_.positions) {
        const OffsetTable& t = Offsets();
        const std::uintptr_t list_slot = process.Resolve(t.entity_list);
        const auto list_base = process.ReadPointer(list_slot);
        if (!list_base.has_value()) {
            PushStatus("entity list: pointer at entity_list did not read as a user-space address");
        } else {
            std::size_t count = static_cast<std::size_t>(std::max(1, settings.misc.max_entities));
            const std::uintptr_t count_slot = process.Resolve(t.entity_count);
            if (count_slot != 0) {
                std::int32_t live = 0;
                if (process.Read(count_slot, live) && live > 0) {
                    count = std::min<std::size_t>(static_cast<std::size_t>(live), count);
                }
            }

            std::size_t stride = kPointerSize;
            if (t.entity_stride.known() && t.entity_stride.value != 0) {
                stride = static_cast<std::size_t>(t.entity_stride.value);
            }
            if (stride == 0 || stride > 0x10000) {
                stride = kPointerSize;
            }

            entities_.reserve(std::min<std::size_t>(count, 512));
            std::size_t misses = 0;
            for (std::size_t i = 0; i < count; ++i) {
                const std::uintptr_t slot = *list_base + i * stride;
                std::uintptr_t entity_base = 0;
                if (t.list_is_array_of_pointers) {
                    const auto ptr = process.ReadPointer(slot);
                    if (!ptr.has_value()) {
                        if (++misses > 64) {
                            break;  // walked off the end of the real table
                        }
                        continue;
                    }
                    entity_base = *ptr;
                } else {
                    entity_base = slot;
                }
                if (!PlausiblePointer(entity_base) || entity_base == local_.base) {
                    continue;
                }
                Entity entity;
                if (!ReadEntity(process, settings, entity_base, entity)) {
                    if (++misses > 64) {
                        break;
                    }
                    continue;
                }
                entities_.push_back(std::move(entity));
            }
        }
    }

    if (status_.empty()) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "ok: %zu entities, %zu offsets still unknown",
                      entities_.size(), UnknownOffsetCount());
        PushStatus(buf);
    }
    if (status_ != previous_status_) {
        previous_status_ = status_;
        status_dirty_ = true;
    }
}

}  // namespace rr
