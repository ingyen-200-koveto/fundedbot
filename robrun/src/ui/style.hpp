#pragma once

#include "imgui.h"
#include "core/settings.hpp"

namespace rr {

void ApplyPurpleStyle();

// Draws a simple 2D mannequin preview in an ImDrawList child context.
// cx/cy = center, h = total height in pixels.
void DrawMannequin(ImDrawList* draw, const EspSettings& esp, float cx, float cy, float h);

}  // namespace rr
