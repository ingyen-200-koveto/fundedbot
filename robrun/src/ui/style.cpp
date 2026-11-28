#include "ui/style.hpp"

#include <cmath>

namespace rr {

void ApplyPurpleStyle() {
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 8.0f;
    st.FrameRounding = 5.0f;
    st.GrabRounding = 4.0f;
    st.PopupRounding = 6.0f;
    st.ScrollbarRounding = 5.0f;
    st.ChildRounding = 6.0f;
    st.WindowBorderSize = 1.0f;
    st.FrameBorderSize = 0.0f;
    st.ItemSpacing = {8.0f, 5.0f};
    st.FramePadding = {8.0f, 4.0f};
    st.WindowPadding = {10.0f, 10.0f};

    ImVec4* c = st.Colors;
    c[ImGuiCol_WindowBg]          = ImVec4(0.09f, 0.07f, 0.14f, 0.97f);
    c[ImGuiCol_ChildBg]           = ImVec4(0.11f, 0.09f, 0.17f, 0.80f);
    c[ImGuiCol_PopupBg]           = ImVec4(0.10f, 0.08f, 0.15f, 0.95f);
    c[ImGuiCol_Border]            = ImVec4(0.35f, 0.20f, 0.60f, 0.50f);
    c[ImGuiCol_BorderShadow]      = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_FrameBg]           = ImVec4(0.15f, 0.11f, 0.24f, 0.80f);
    c[ImGuiCol_FrameBgHovered]    = ImVec4(0.22f, 0.14f, 0.38f, 0.80f);
    c[ImGuiCol_FrameBgActive]     = ImVec4(0.30f, 0.16f, 0.52f, 0.90f);
    c[ImGuiCol_TitleBg]           = ImVec4(0.10f, 0.07f, 0.18f, 1.00f);
    c[ImGuiCol_TitleBgActive]     = ImVec4(0.14f, 0.09f, 0.26f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed]  = ImVec4(0.09f, 0.06f, 0.14f, 0.70f);
    c[ImGuiCol_MenuBarBg]         = ImVec4(0.10f, 0.07f, 0.17f, 1.00f);
    c[ImGuiCol_ScrollbarBg]       = ImVec4(0.08f, 0.06f, 0.12f, 0.60f);
    c[ImGuiCol_ScrollbarGrab]     = ImVec4(0.35f, 0.20f, 0.65f, 0.80f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.50f, 0.28f, 0.90f, 0.80f);
    c[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.60f, 0.33f, 1.00f, 0.90f);
    c[ImGuiCol_CheckMark]         = ImVec4(0.72f, 0.46f, 1.00f, 1.00f);
    c[ImGuiCol_SliderGrab]        = ImVec4(0.60f, 0.32f, 1.00f, 0.90f);
    c[ImGuiCol_SliderGrabActive]  = ImVec4(0.75f, 0.42f, 1.00f, 1.00f);
    c[ImGuiCol_Button]            = ImVec4(0.22f, 0.13f, 0.40f, 0.90f);
    c[ImGuiCol_ButtonHovered]     = ImVec4(0.38f, 0.20f, 0.68f, 0.95f);
    c[ImGuiCol_ButtonActive]      = ImVec4(0.50f, 0.26f, 0.88f, 1.00f);
    c[ImGuiCol_Header]            = ImVec4(0.30f, 0.16f, 0.55f, 0.60f);
    c[ImGuiCol_HeaderHovered]     = ImVec4(0.45f, 0.22f, 0.78f, 0.70f);
    c[ImGuiCol_HeaderActive]      = ImVec4(0.55f, 0.28f, 0.92f, 0.80f);
    c[ImGuiCol_Separator]         = ImVec4(0.35f, 0.18f, 0.60f, 0.40f);
    c[ImGuiCol_SeparatorHovered]  = ImVec4(0.50f, 0.26f, 0.88f, 0.60f);
    c[ImGuiCol_SeparatorActive]   = ImVec4(0.65f, 0.34f, 1.00f, 0.80f);
    c[ImGuiCol_ResizeGrip]        = ImVec4(0.40f, 0.20f, 0.72f, 0.40f);
    c[ImGuiCol_ResizeGripHovered] = ImVec4(0.55f, 0.28f, 0.90f, 0.60f);
    c[ImGuiCol_ResizeGripActive]  = ImVec4(0.68f, 0.36f, 1.00f, 0.80f);
    c[ImGuiCol_Tab]               = ImVec4(0.14f, 0.09f, 0.26f, 0.90f);
    c[ImGuiCol_TabHovered]        = ImVec4(0.38f, 0.20f, 0.68f, 0.90f);
    c[ImGuiCol_TabActive]         = ImVec4(0.30f, 0.16f, 0.55f, 1.00f);
    c[ImGuiCol_TabUnfocused]      = ImVec4(0.10f, 0.07f, 0.18f, 0.90f);
    c[ImGuiCol_TabUnfocusedActive]= ImVec4(0.20f, 0.12f, 0.36f, 1.00f);
    c[ImGuiCol_TextSelectedBg]    = ImVec4(0.45f, 0.22f, 0.80f, 0.40f);
    c[ImGuiCol_Text]              = ImVec4(0.90f, 0.86f, 1.00f, 1.00f);
    c[ImGuiCol_TextDisabled]      = ImVec4(0.50f, 0.44f, 0.60f, 1.00f);
    c[ImGuiCol_NavHighlight]      = ImVec4(0.65f, 0.34f, 1.00f, 0.80f);
    c[ImGuiCol_DragDropTarget]    = ImVec4(0.72f, 0.46f, 1.00f, 0.90f);
}

void DrawMannequin(ImDrawList* draw, const EspSettings& esp, float cx, float cy, float h) {
    // Simple 2D stick figure illustrating box style and health bar placement.
    const float w = h * esp.box_ratio;
    const float x1 = cx - w * 0.5f;
    const float x2 = cx + w * 0.5f;
    const float y1 = cy - h * 0.5f;
    const float y2 = cy + h * 0.5f;

    const ImU32 col = IM_COL32(242, 67, 67, 220);
    const float thick = esp.line_thickness;

    if (esp.box) {
        if (esp.corner_boxes) {
            const float lx = w * 0.25f, ly = h * 0.25f;
            draw->AddLine({x1, y1}, {x1 + lx, y1}, col, thick);
            draw->AddLine({x1, y1}, {x1, y1 + ly}, col, thick);
            draw->AddLine({x2, y1}, {x2 - lx, y1}, col, thick);
            draw->AddLine({x2, y1}, {x2, y1 + ly}, col, thick);
            draw->AddLine({x1, y2}, {x1 + lx, y2}, col, thick);
            draw->AddLine({x1, y2}, {x1, y2 - ly}, col, thick);
            draw->AddLine({x2, y2}, {x2 - lx, y2}, col, thick);
            draw->AddLine({x2, y2}, {x2, y2 - ly}, col, thick);
        } else {
            draw->AddRect({x1, y1}, {x2, y2}, col, 0.0f, 0, thick);
        }
    }

    // health bar preview
    if (esp.health_bar) {
        constexpr float kThick = 4.0f, kGap = 2.0f;
        constexpr float kRatio = 0.65f;
        const ImU32 fg = IM_COL32(80, 220, 80, 220);
        const ImU32 bg = IM_COL32(0, 0, 0, 160);
        if (esp.health_bar_side == 0 || esp.health_bar_side == 1) {
            const float bx = esp.health_bar_side == 0 ? x2 + kGap : x1 - kGap - kThick;
            draw->AddRectFilled({bx, y1}, {bx + kThick, y2}, bg);
            draw->AddRectFilled({bx, y2 - h * kRatio}, {bx + kThick, y2}, fg);
        } else if (esp.health_bar_side == 2) {
            const float by = y1 - kGap - kThick;
            draw->AddRectFilled({x1, by}, {x2, by + kThick}, bg);
            draw->AddRectFilled({x1, by}, {x1 + w * kRatio, by + kThick}, fg);
        } else {
            const float by = y2 + kGap;
            draw->AddRectFilled({x1, by}, {x2, by + kThick}, bg);
            draw->AddRectFilled({x1, by}, {x1 + w * kRatio, by + kThick}, fg);
        }
    }

    // simple stick figure
    const float head_r = h * 0.08f;
    draw->AddCircle({cx, y1 + head_r}, head_r, IM_COL32(220, 200, 255, 160), 8, 1.0f);
    draw->AddLine({cx, y1 + head_r * 2.0f}, {cx, cy + h * 0.10f},
                  IM_COL32(220, 200, 255, 120), 1.0f);
    draw->AddLine({cx - w * 0.22f, cy - h * 0.10f}, {cx + w * 0.22f, cy - h * 0.10f},
                  IM_COL32(220, 200, 255, 120), 1.0f);
    draw->AddLine({cx, cy + h * 0.10f}, {cx - w * 0.14f, y2 - h * 0.05f},
                  IM_COL32(220, 200, 255, 120), 1.0f);
    draw->AddLine({cx, cy + h * 0.10f}, {cx + w * 0.14f, y2 - h * 0.05f},
                  IM_COL32(220, 200, 255, 120), 1.0f);
}

}  // namespace rr
