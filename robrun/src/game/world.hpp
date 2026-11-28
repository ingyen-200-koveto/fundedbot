#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/offsets.hpp"
#include "core/settings.hpp"
#include "math/math.hpp"
#include "platform/process.hpp"

namespace rr {

struct Entity {
    std::uintptr_t base = 0;
    Vec3 position{};
    Vec3 head{};
    bool head_is_derived = false;
    float health = 0.0f;
    float max_health = 0.0f;
    int team = -1;
    std::uint32_t class_id = 0;
    bool alive = false;
    bool is_loot = false;
    bool loot_timer_valid = false;
    float loot_timer = 0.0f;
    float distance = 0.0f;
    std::string name;
    // --- extended fields (gated on caps) ---
    int role = -1;              // -1=unknown 0=police 1=criminal 2=civilian
    bool is_knocked = false;
    float knockout_timer = 0.0f;
    std::string weapon_name;
    float armor = 0.0f;
    bool is_vehicle = false;
    float loot_value = 0.0f;
};

struct LocalPlayer {
    bool valid = false;
    std::uintptr_t base = 0;
    Vec3 position{};
    Vec3 view_angles{};
    bool angles_valid = false;
    int team = -1;
    float health = 0.0f;
};

// What the current offset table does and does not support. Features read these
// instead of touching the table, so a missing value disables exactly one thing.
struct Capability {
    bool entities = false;        // entity list walkable
    bool view_matrix = false;     // screen projection available
    bool local = false;           // local pawn resolved
    bool positions = false;       // entity world positions readable
    bool health = false;
    bool teams = false;
    bool names = false;
    bool loot_flagged = false;    // loot entities identifiable
    bool loot_timer = false;      // instant loot writable
    bool interact_range = false;
    bool local_position = false;  // position-fly noclip writable
    bool move_mode = false;       // move-mode noclip writable
    bool gravity = false;
    bool angles = false;          // angular aim available
    // --- extended caps ---
    bool roles = false;
    bool knocked = false;
    bool armor_field = false;
    bool weapons = false;
    bool vehicles = false;
    bool fence_cash = false;
    bool loot_value = false;
};

class World {
public:
    void Refresh(const Process& process, const Settings& settings);

    const std::vector<Entity>& Entities() const { return entities_; }
    const LocalPlayer& Local() const { return local_; }
    const Matrix4& ViewProjection() const { return view_projection_; }
    bool HasViewMatrix() const { return view_matrix_valid_; }
    const Capability& Caps() const { return caps_; }
    const std::vector<std::string>& Status() const { return status_; }
    bool StatusChanged();
    std::uint64_t Frame() const { return frame_; }
    const Entity* FindByBase(std::uintptr_t base) const;

private:
    void BuildCapabilities(const Process& process);
    bool ReadEntity(const Process& process, const Settings& settings, std::uintptr_t base,
                    Entity& out) const;
    void ReadLocal(const Process& process, const Settings& settings);
    void ReadViewMatrix(const Process& process);
    void PushStatus(std::string line);

    std::vector<Entity> entities_;
    LocalPlayer local_{};
    Matrix4 view_projection_{};
    bool view_matrix_valid_ = false;
    Capability caps_{};
    std::vector<std::string> status_;
    std::vector<std::string> previous_status_;
    bool status_dirty_ = false;
    std::uint64_t frame_ = 0;
};

}  // namespace rr
