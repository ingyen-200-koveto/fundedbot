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
    draw->AddText(ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, 190), text);
    draw->AddText(at, color, text);
}

void ApplyRangeOverride(const World& world, const Settings& settings, const Process& process,
                        LootState& state) {
    const OffsetTable& t = Offsets();
    const LocalPlayer& local = world.Local();
    if (!local.valid || !t.local_interact_range.known()) {
        return;
    }
    const std::uintptr_t addr =
        local.base + static_cast<std::uintptr_t>(t.local_interact_range.value);

    if (settings.loot.range_override) {
        if (!state.have_saved_range) {
            float original = 0.0f;
            if (process.Read(addr, original) && std::isfinite(original)) {
                state.saved_range = original;
                state.have_saved_range = true;
            } else {
                return;
            }
        }
        const float wanted = std::clamp(settings.loot.range, 1.0f, 1.0e6f);
        process.Write(addr, wanted);
        state.range_active = true;
        return;
    }

    if (state.have_saved_range) {
        process.Write(addr, state.saved_range);
        state.have_saved_range = false;
    }
    state.range_active = false;
}

}  // namespace

void RunLoot(const World& world, const Settings& settings, const Process& process,
             LootState& state, ImDrawList* draw, int width, int height) {
    const LootSettings& loot = settings.loot;
    const Capability& caps = world.Caps();
    const OffsetTable& t = Offsets();

    if (process.Writable()) {
        ApplyRangeOverride(world, settings, process, state);
    } else if (loot.range_override) {
        state.last_reason = "handle is read-only; enable misc.writable";
    }

    const bool can_write_timer = process.Writable() && caps.loot_timer;
    if (loot.instant && !can_write_timer) {
        state.last_reason = caps.loot_timer ? "handle is read-only; enable misc.writable"
                                            : "ent_loot_timer unknown";
    }

    const bool draw_loot = draw != nullptr && loot.esp && world.HasViewMatrix() && caps.entities &&
                           caps.positions;
    const MatrixLayout layout = LayoutOf(settings);
    const Matrix4& vp = world.ViewProjection();
    const ImU32 color = ToColor(loot.color);

    int zeroed = 0;
    for (const Entity& e : world.Entities()) {
        if (!e.is_loot) {
            continue;
        }
        const bool in_range =
            !world.Local().valid || loot.max_distance <= 0.0f || e.distance <= loot.max_distance;

        if (loot.instant && can_write_timer && in_range) {
            const std::uintptr_t addr =
                e.base + static_cast<std::uintptr_t>(t.ent_loot_timer.value);
            float live = 0.0f;
            if (process.Read(addr, live) && std::isfinite(live) && live > 0.0f) {
                const float zero = 0.0f;
                if (process.Write(addr, zero)) {
                    ++zeroed;
                }
            }
        }

        if (!draw_loot || !in_range) {
            continue;
        }
        Vec2 screen{};
        if (!WorldToScreen(vp, layout, e.position, width, height, screen)) {
            continue;
        }
        draw->AddCircleFilled(ImVec2(screen.x, screen.y), 2.5f, color, 8);
        if (loot.names) {
            const char* label = e.name.empty() ? "loot" : e.name.c_str();
            const ImVec2 size = ImGui::CalcTextSize(label);
            DrawOutlinedText(draw, ImVec2(screen.x - size.x * 0.5f, screen.y - size.y - 3.0f),
                             color, label);
        }
        if (loot.names && world.Local().valid) {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "%.0f", e.distance);
            const ImVec2 size = ImGui::CalcTextSize(buf);
            DrawOutlinedText(draw, ImVec2(screen.x - size.x * 0.5f, screen.y + 3.0f), color, buf);
        }
    }
    state.zeroed_last_frame = zeroed;
    if (zeroed > 0) {
        state.last_reason.clear();
    }
}

}  // namespace rr
