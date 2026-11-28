#include "ui/radar.hpp"

#include <algorithm>
#include <cmath>

namespace rr {
namespace {

constexpr float kBaseSize = 160.0f;
constexpr float kRange = 200.0f;  // world units visible from center

ImU32 RoleColor(const Entity& e, const World& world, bool hostile) {
    if (!e.alive) return IM_COL32(100, 100, 100, 180);
    if (e.is_loot)  return IM_COL32(255, 220, 50, 220);
    if (e.is_vehicle) return IM_COL32(80, 220, 80, 220);
    return hostile ? IM_COL32(242, 80, 80, 220) : IM_COL32(80, 150, 242, 220);
}

}  // namespace

void DrawRadar(const World& world, const Settings& settings) {
    if (!settings.misc.radar_enabled) {
        return;
    }

    const float scale = std::clamp(settings.misc.radar_scale, 0.5f, 1.5f);
    const float size = kBaseSize * scale;

    ImGui::SetNextWindowSize({size + 16.0f, size + 16.0f}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.75f);
    ImGui::SetNextWindowPos({10.0f, 10.0f}, ImGuiCond_FirstUseEver);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoCollapse;
    if (!ImGui::Begin("##radar", nullptr, flags)) {
        ImGui::End();
        return;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float cx = p.x + size * 0.5f;
    const float cy = p.y + size * 0.5f;
    const float half = size * 0.5f;

    // background
    draw->AddRectFilled({p.x, p.y}, {p.x + size, p.y + size},
                        IM_COL32(10, 8, 20, 200), 6.0f);
    draw->AddRect({p.x, p.y}, {p.x + size, p.y + size},
                  IM_COL32(90, 50, 160, 180), 6.0f, 0, 1.0f);

    // range circles
    for (float r : {0.33f, 0.66f, 1.0f}) {
        draw->AddCircle({cx, cy}, half * r,
                        IM_COL32(90, 50, 160, 50), 48, 1.0f);
    }
    // crosshair
    draw->AddLine({cx - half, cy}, {cx + half, cy}, IM_COL32(90, 50, 160, 60), 1.0f);
    draw->AddLine({cx, cy - half}, {cx, cy + half}, IM_COL32(90, 50, 160, 60), 1.0f);

    const LocalPlayer& local = world.Local();

    // entities
    for (const Entity& e : world.Entities()) {
        if (!local.valid) {
            break;
        }
        const float dx = e.position.x - local.position.x;
        const float dy = e.position.y - local.position.y;
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (dist > kRange) {
            continue;
        }
        // map world offset to radar pixels
        const float rx = cx + (dx / kRange) * half;
        const float ry = cy - (dy / kRange) * half;  // y-flip: world +y is up

        const bool hostile = e.team != local.team ||
                             local.team < 0 || e.team < 0;
        const ImU32 col = RoleColor(e, world, hostile);
        const float dot_r = e.is_loot ? 2.0f : 3.5f;
        draw->AddCircleFilled({rx, ry}, dot_r, col, 8);
    }

    // local player dot (white cross)
    draw->AddCircleFilled({cx, cy}, 4.0f, IM_COL32(255, 255, 255, 240), 8);
    draw->AddLine({cx - 5, cy}, {cx + 5, cy}, IM_COL32(0, 0, 0, 180), 1.5f);
    draw->AddLine({cx, cy - 5}, {cx, cy + 5}, IM_COL32(0, 0, 0, 180), 1.5f);

    ImGui::Dummy({size, size});
    ImGui::End();
}

}  // namespace rr
