#include "features/features.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "math/math.hpp"
#include "imgui.h"

namespace rr {
namespace {

static MatrixLayout LayoutOf(const Settings& s) {
    return s.misc.matrix_layout == 1 ? MatrixLayout::ColumnMajor : MatrixLayout::RowMajor;
}

// ---- color helpers ---------------------------------------------------------

static ImU32 ToU32(const float c[4]) {
    return IM_COL32(
        static_cast<int>(c[0] * 255.0f),
        static_cast<int>(c[1] * 255.0f),
        static_cast<int>(c[2] * 255.0f),
        static_cast<int>(c[3] * 255.0f));
}

static ImU32 ScaleAlpha(ImU32 col, float alpha) {
    const ImU32 a = static_cast<ImU32>(((col >> 24) & 0xFF) * alpha);
    return (col & 0x00FFFFFFu) | (a << 24);
}

// ---- text helpers ----------------------------------------------------------

static void DrawOutlinedText(ImDrawList* draw, ImFont* font, float size, ImVec2 pos, ImU32 col,
                             const char* text, bool outline) {
    if (outline) {
        const ImU32 shadow = IM_COL32(0, 0, 0, 200);
        draw->AddText(font, size, {pos.x + 1, pos.y + 1}, shadow, text);
        draw->AddText(font, size, {pos.x - 1, pos.y + 1}, shadow, text);
    }
    draw->AddText(font, size, pos, col, text);
}

// ---- box styles ------------------------------------------------------------

static void DrawFullBox(ImDrawList* draw, float x1, float y1, float x2, float y2, ImU32 col,
                        float thickness) {
    draw->AddRect({x1, y1}, {x2, y2}, col, 0.0f, 0, thickness);
}

static void DrawCornerBox(ImDrawList* draw, float x1, float y1, float x2, float y2, ImU32 col,
                          float thickness) {
    const float lx = (x2 - x1) * 0.25f;
    const float ly = (y2 - y1) * 0.25f;
    draw->AddLine({x1, y1}, {x1 + lx, y1}, col, thickness);
    draw->AddLine({x1, y1}, {x1, y1 + ly}, col, thickness);
    draw->AddLine({x2, y1}, {x2 - lx, y1}, col, thickness);
    draw->AddLine({x2, y1}, {x2, y1 + ly}, col, thickness);
    draw->AddLine({x1, y2}, {x1 + lx, y2}, col, thickness);
    draw->AddLine({x1, y2}, {x1, y2 - ly}, col, thickness);
    draw->AddLine({x2, y2}, {x2 - lx, y2}, col, thickness);
    draw->AddLine({x2, y2}, {x2, y2 - ly}, col, thickness);
}

// ---- health bar ------------------------------------------------------------

static void DrawHealthBar(ImDrawList* draw, float x1, float y1, float x2, float y2,
                          float health, float max_health, int side, bool is_knocked) {
    if (max_health <= 0.0f) return;
    const float ratio = std::max(0.0f, std::min(1.0f, health / max_health));
    const ImU32 bg = IM_COL32(0, 0, 0, 160);
    ImU32 fg;
    if (is_knocked) {
        fg = IM_COL32(242, 179, 51, 220);
    } else if (ratio > 0.5f) {
        const int g = static_cast<int>(255.0f * (2.0f * (ratio - 0.5f)));
        fg = IM_COL32(255 - g, 255, 0, 220);
    } else {
        const int r = static_cast<int>(255.0f * (2.0f * ratio));
        fg = IM_COL32(255, r, 0, 220);
    }
    constexpr float kThick = 4.0f, kGap = 2.0f;
    if (side == 0 || side == 1) {
        const float bx = (side == 0) ? (x2 + kGap) : (x1 - kGap - kThick);
        const float h = y2 - y1;
        draw->AddRectFilled({bx, y1}, {bx + kThick, y2}, bg);
        draw->AddRectFilled({bx, y2 - h * ratio}, {bx + kThick, y2}, fg);
    } else if (side == 2) {
        const float by = y1 - kGap - kThick;
        const float w = x2 - x1;
        draw->AddRectFilled({x1, by}, {x2, by + kThick}, bg);
        draw->AddRectFilled({x1, by}, {x1 + w * ratio, by + kThick}, fg);
    } else {
        const float by = y2 + kGap;
        const float w = x2 - x1;
        draw->AddRectFilled({x1, by}, {x2, by + kThick}, bg);
        draw->AddRectFilled({x1, by}, {x1 + w * ratio, by + kThick}, fg);
    }
}

// ---- skeleton --------------------------------------------------------------

static void DrawSkeleton(ImDrawList* draw, float cx, float y_feet, float y_head, ImU32 col) {
    const float total_h = y_feet - y_head;
    if (total_h < 8.0f) return;
    auto ly = [&](float t) { return y_head + total_h * t; };
    const float head_r = total_h * 0.08f;
    draw->AddCircle({cx, y_head + head_r}, head_r, col, 8, 1.2f);
    const float neck_y  = ly(0.18f);
    const float chest_y = ly(0.35f);
    const float hip_y   = ly(0.55f);
    const float kl_y    = ly(0.78f);
    const float sw      = total_h * 0.18f;
    const float hw      = total_h * 0.12f;
    draw->AddLine({cx, neck_y}, {cx, hip_y}, col, 1.2f);
    draw->AddLine({cx - sw, chest_y}, {cx + sw, chest_y}, col, 1.2f);
    draw->AddLine({cx - sw, chest_y}, {cx - sw * 1.1f, ly(0.50f)}, col, 1.2f);
    draw->AddLine({cx + sw, chest_y}, {cx + sw * 1.1f, ly(0.50f)}, col, 1.2f);
    draw->AddLine({cx - hw, hip_y}, {cx + hw, hip_y}, col, 1.2f);
    draw->AddLine({cx - hw, hip_y}, {cx - hw * 0.8f, kl_y}, col, 1.2f);
    draw->AddLine({cx + hw, hip_y}, {cx + hw * 0.8f, kl_y}, col, 1.2f);
    draw->AddLine({cx - hw * 0.8f, kl_y}, {cx - hw * 0.5f, y_feet}, col, 1.2f);
    draw->AddLine({cx + hw * 0.8f, kl_y}, {cx + hw * 0.5f, y_feet}, col, 1.2f);
}

// ---- role filter -----------------------------------------------------------

static bool PassesRoleFilter(int role, int filter) {
    if (role < 0 || role > 2) return (filter & 0x08) != 0;
    return (filter & (1 << role)) != 0;
}

} // namespace

bool IsHostile(const World& world, const Entity& entity, bool team_check) {
    if (!team_check) return true;
    if (!world.Local().valid) return true;
    const int lt = world.Local().team;
    if (lt < 0 || entity.team < 0) return true;
    return entity.team != lt;
}

void RunEsp(const World& world, const Settings& settings, ImDrawList* draw, int width,
            int height) {
    if (!settings.esp.enabled || draw == nullptr) return;
    if (!world.HasViewMatrix()) return;

    const EspSettings& esp = settings.esp;
    const MatrixLayout layout = LayoutOf(settings);
    const Matrix4& vp = world.ViewProjection();
    ImFont* font = ImGui::GetFont();
    const float font_sz = std::max(9.0f, std::min(18.0f, esp.text_size));
    const ImU32 text_col = ToU32(esp.text_color);

    for (const Entity& e : world.Entities()) {
        if (e.is_loot) continue;
        if (!e.alive && !esp.dead_players) continue;
        if (world.Caps().roles && !PassesRoleFilter(e.role, esp.role_filter)) continue;
        if (e.is_vehicle && e.distance > esp.vehicle_range) continue;
        if (!e.is_vehicle && e.distance > esp.max_distance) continue;

        Vec2 feet2d{}, head2d{};
        if (!WorldToScreen(vp, layout, e.position, width, height, feet2d)) continue;
        if (!WorldToScreen(vp, layout, e.head,     width, height, head2d)) continue;

        const float box_height = feet2d.y - head2d.y;
        if (box_height < 4.0f) continue;
        const float box_width = box_height * esp.box_ratio;
        const float x1 = head2d.x - box_width * 0.5f;
        const float x2 = head2d.x + box_width * 0.5f;
        const float y1 = head2d.y;
        const float y2 = feet2d.y;
        const float cx = head2d.x;

        const bool hostile = IsHostile(world, e, esp.team_check);
        const bool is_knocked = world.Caps().knocked && e.is_knocked;
        ImU32 col;
        if (!e.alive)         col = IM_COL32(130, 130, 130, 180);
        else if (is_knocked)  col = ToU32(esp.knocked_color);
        else if (e.is_vehicle)col = ToU32(esp.vehicle_color);
        else if (hostile)     col = ToU32(esp.enemy_color);
        else                  col = ToU32(esp.team_color);

        // low-health pulse
        if (esp.low_health_warning && e.alive && !is_knocked &&
            e.max_health > 0.0f &&
            (e.health / e.max_health) * 100.0f <= esp.low_health_threshold) {
            const float pulse = 0.6f + 0.4f * std::sin(
                static_cast<float>(ImGui::GetTime()) * 6.0f);
            col = ScaleAlpha(col, pulse);
        }

        if (esp.skeleton && e.alive) DrawSkeleton(draw, cx, y2, y1, ScaleAlpha(col, 0.6f));

        if (esp.box) {
            if (esp.corner_boxes) DrawCornerBox(draw, x1, y1, x2, y2, col, esp.line_thickness);
            else                   DrawFullBox  (draw, x1, y1, x2, y2, col, esp.line_thickness);
        }

        if (esp.health_bar && e.alive)
            DrawHealthBar(draw, x1, y1, x2, y2, e.health, e.max_health,
                          esp.health_bar_side, is_knocked);

        if (esp.snapline) {
            draw->AddLine({static_cast<float>(width) * 0.5f, static_cast<float>(height)},
                          {feet2d.x, feet2d.y}, ScaleAlpha(col, 0.5f), 1.0f);
        }

        float label_y = y1 - font_sz - 2.0f;

        if (esp.name && !e.name.empty() && e.distance <= esp.name_distance) {
            DrawOutlinedText(draw, font, font_sz, {cx - font_sz * 2.0f, label_y},
                             text_col, e.name.c_str(), esp.text_outline);
            label_y -= font_sz + 1.0f;
        }

        if (esp.knocked_label && is_knocked) {
            DrawOutlinedText(draw, font, font_sz - 1.0f, {cx - font_sz * 1.5f, label_y},
                             ToU32(esp.knocked_color), "[KNOCKED]", esp.text_outline);
            label_y -= font_sz + 1.0f;
        }

        if (e.distance <= esp.weapon_distance) {
            if (world.Caps().weapons && !e.weapon_name.empty()) {
                DrawOutlinedText(draw, font, font_sz - 1.0f, {cx - font_sz * 2.5f, label_y},
                                 IM_COL32(220, 180, 100, 220),
                                 e.weapon_name.c_str(), esp.text_outline);
                label_y -= font_sz + 1.0f;
            }
            if (world.Caps().armor_field && e.armor > 0.0f) {
                char armor_buf[32];
                std::snprintf(armor_buf, sizeof(armor_buf), "ARM %.0f", e.armor);
                DrawOutlinedText(draw, font, font_sz - 1.0f, {cx - font_sz * 2.0f, label_y},
                                 IM_COL32(100, 180, 255, 220),
                                 armor_buf, esp.text_outline);
                label_y -= font_sz + 1.0f;
            }
        }
        (void)label_y;

        if (esp.distance) {
            char dist_buf[24];
            std::snprintf(dist_buf, sizeof(dist_buf), "%.0fm", e.distance);
            DrawOutlinedText(draw, font, font_sz - 2.0f,
                             {cx - font_sz * 1.0f, y2 + 2.0f},
                             ScaleAlpha(text_col, 0.7f), dist_buf, esp.text_outline);
        }
    }
}

} // namespace rr
