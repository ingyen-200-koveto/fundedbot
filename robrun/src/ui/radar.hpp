#pragma once

#include "game/world.hpp"
#include "core/settings.hpp"
#include "imgui.h"

namespace rr {

// Draws a floating radar window with a 2D top-down minimap.
// Call once per frame while an ImGui frame is open.
void DrawRadar(const World& world, const Settings& settings);

}  // namespace rr
