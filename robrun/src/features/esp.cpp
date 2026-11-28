#include "features/features.hpp"

#include <algorithm>
#include <cstdio>

namespace rr {
namespace {

ImU32 ToColor(const float (&c)[4]) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3]));
}

MatrixLayout LayoutOf(const Settings& s) {
    return s.misc.matrix_layout == 1 ? MatrixLayout::ColumnMajor : MatrixLayout::RowMajor;
}

void DrawOutlinedText(ImDrawList* draw, ImVec2 at, ImU32 color, const char* text) {
    const ImU32 shadow = IM_COL32(0, 0, 0, 190);
    draw->AddText(ImVec2(at.x + 1.0f, at.y + 1.0f), shadow, text);
    draw->AddText(at, color, text);
}

}  // namespace

bool IsHostile(const World& world, const Entity& entity, bool team_check) {
    if (!team_check) {
        return true;
    }
    const LocalPlayer& local = world.Local();
    if (!local.valid || local.team < 0 || entity.team < 0) {
        return true;  // no team source means every entity is treated as a target
    }
    return entity.team != local.team;
}

void RunEsp(const World& world, const Settings& settings, ImDrawList* draw, int width,
            int height) {
    if (draw == nullptr || !settings.esp.enabled || !world.HasViewMatrix()) {
        return;
    }
    const Capability& caps = world.Caps();
    if (!caps.entities || !caps.positions) {
        return;
    }

    const ImU32 enemy = ToColor(settings.esp.enemy_color);
    const ImU32 friendly = ToColor(settings.esp.team_color);
    const ImU32 text_color = ToColor(settings.esp.text_color);
    const MatrixLayout layout = LayoutOf(settings);
    const Matrix4& vp = world.ViewProjection();
    const ImVec2 bottom_centre(static_cast<float>(width) * 0.5f, static_cast<float>(height));

    for (const Entity& e : world.Entities()) {
        if (e.is_loot) {
            continue;  // loot drawing lives in RunLoot
        }
        if (!e.alive && !settings.esp.dead_players) {
            continue;
        }
        if (settings.esp.max_distance > 0.0f && e.distance > settings.esp.max_distance &&
            world.Local().valid) {
            continue;
        }

        Vec2 feet{};
        Vec2 head{};
        if (!WorldToScreen(vp, layout, e.position, width, height, feet)) {
            continue;
        }
        if (!WorldToScreen(vp, layout, e.head, width, height, head)) {
            continue;
        }

        const bool hostile = IsHostile(world, e, settings.esp.team_check);
        const ImU32 color = hostile ? enemy : friendly;

        float box_height = feet.y - head.y;
        if (!(box_height > 1.0f)) {
            box_height = 1.0f;
        }
        const float box_width = box_height * settings.esp.box_ratio;
        const float left = head.x - box_width * 0.5f;
        const float right = head.x + box_width * 0.5f;
        const float top = head.y;
        const float bottom = feet.y;

        if (settings.esp.box) {
            draw->AddRect(ImVec2(left - 1.0f, top - 1.0f), ImVec2(right + 1.0f, bottom + 1.0f),
                          IM_COL32(0, 0, 0, 200), 0.0f, 0, settings.esp.line_thickness + 1.0f);
            draw->AddRect(ImVec2(left, top), ImVec2(right, bottom), color, 0.0f, 0,
                          settings.esp.line_thickness);
        }

        if (settings.esp.snapline) {
            draw->AddLine(bottom_centre, ImVec2(feet.x, feet.y), color,
                          settings.esp.line_thickness);
        }

        if (settings.esp.health_bar && e.max_health > 0.0f) {
            const float fraction = std::clamp(e.health / e.max_health, 0.0f, 1.0f);
            const float bar_left = left - 6.0f;
            const float bar_right = left - 2.0f;
            draw->AddRectFilled(ImVec2(bar_left - 1.0f, top - 1.0f),
                                ImVec2(bar_right + 1.0f, bottom + 1.0f), IM_COL32(0, 0, 0, 200));
            const float filled_top = bottom - (bottom - top) * fraction;
            const ImU32 bar = ImGui::ColorConvertFloat4ToU32(
                ImVec4(1.0f - fraction, fraction, 0.15f, 1.0f));
            draw->AddRectFilled(ImVec2(bar_left, filled_top), ImVec2(bar_right, bottom), bar);
        }

        if (settings.esp.name && !e.name.empty()) {
            const ImVec2 size = ImGui::CalcTextSize(e.name.c_str());
            DrawOutlinedText(draw, ImVec2(head.x - size.x * 0.5f, top - size.y - 2.0f), text_color,
                             e.name.c_str());
        }

        if (settings.esp.distance && world.Local().valid) {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "%.0f", e.distance);
            const ImVec2 size = ImGui::CalcTextSize(buf);
            DrawOutlinedText(draw, ImVec2(feet.x - size.x * 0.5f, bottom + 2.0f), text_color, buf);
        }
    }
}

}  // namespace rr
