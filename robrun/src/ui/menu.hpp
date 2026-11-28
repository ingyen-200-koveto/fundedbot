#pragma once

#include <string>

#include "core/settings.hpp"
#include "features/features.hpp"
#include "game/world.hpp"
#include "platform/process.hpp"

namespace rr {

struct MenuContext {
    Settings* settings = nullptr;
    const World* world = nullptr;
    const Process* process = nullptr;
    const AimState* aim = nullptr;
    const MovementState* movement = nullptr;
    const LootState* loot = nullptr;
    const FreecamState* freecam = nullptr;
    const SkyState* sky = nullptr;
    std::string settings_path = "settings.json";
    std::string offsets_path = "offsets.json";
    std::string last_message;
    bool reattach_requested = false;
    bool quit_requested = false;
    // ui state
    int active_category = 0;
    char search_buf[128] = {};
    bool search_open = false;
    std::string mobile_url;
    bool mobile_running = false;
    float last_fps = 0.0f;
};

void DrawMenu(MenuContext& ctx);
void DrawStatusPanel(const MenuContext& ctx);
void DrawWatermark(const MenuContext& ctx, float fps);
void DrawCrosshair(int width, int height);

}  // namespace rr
