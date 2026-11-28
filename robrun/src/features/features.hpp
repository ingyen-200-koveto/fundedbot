#pragma once

#include <cstdint>
#include <string>

#include "core/settings.hpp"
#include "game/world.hpp"
#include "imgui.h"
#include "platform/input.hpp"
#include "platform/process.hpp"

namespace rr {

struct AimState {
    std::uintptr_t locked = 0;
    bool engaged = false;
    bool skip_knocked_last_frame = false;
    std::string last_reason;
    std::string diag_skip_reason;
};

struct MovementState {
    bool active = false;
    bool have_saved_mode = false;
    std::uint32_t saved_mode = 0;
    bool have_saved_gravity = false;
    float saved_gravity = 0.0f;
    std::string last_reason;
};

struct LootState {
    bool range_active = false;
    bool have_saved_range = false;
    float saved_range = 0.0f;
    int zeroed_last_frame = 0;
    std::string last_reason;
};

struct FreecamState {
    bool active = false;
    Vec3 position{};
    bool have_saved = false;
    Vec3 saved_position{};
    std::string last_reason;
};

struct SkyState {
    bool sky_modified = false;
    bool fog_modified = false;
    bool have_saved_sky_brightness = false;
    float saved_sky_brightness = 1.0f;
    bool have_saved_fog_density = false;
    float saved_fog_density = 0.01f;
    std::string last_reason;
};

bool IsHostile(const World& world, const Entity& entity, bool team_check);

void RunEsp(const World& world, const Settings& settings, ImDrawList* draw, int width,
            int height);

void RunAimbot(const World& world, const Settings& settings, const Process& process,
               const Hotkeys& keys, Mouse& mouse, AimState& state, ImDrawList* draw, int width,
               int height);

void RunMovement(const World& world, const Settings& settings, const Process& process,
                 const Hotkeys& keys, MovementState& state);

void RunLoot(const World& world, const Settings& settings, const Process& process,
             LootState& state, ImDrawList* draw, int width, int height);

void RunFreecam(const World& world, const Settings& settings, const Process& process,
                const Hotkeys& keys, FreecamState& state);

void RunSky(const Settings& settings, const Process& process, SkyState& state);

}  // namespace rr
