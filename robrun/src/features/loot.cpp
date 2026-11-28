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

bool PassesValueFilter(const Entity& e, const LootSettings& loot, bool is_fence_cash) {
    if (is_fence_cash) {
        return true;  // cash always shown when fence_cash_esp is on
    }
    if (loot.min_loot_value > 0.0f) {
        if (e.loot_value <= 0.0f && loot.hide_unpriced) {
            return false;
        }
        if (e.loot_value > 0.0f && e.loot_value < loot.min_loot_value) {
            return false;
        }
    } else if (loot.hide_unpriced && e.loot_value <= 0.0f) {
        return false;
    }
    return true;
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
    const ImU32 cash_color = ToColor(loot.fence_cash_color);

    // fast reveal multiplier: how much we reduce the timer per frame
    // reveal_speed 1 = same as instant (zero), 5 = moderate, 20 = very fast
    const float reveal_dt = (loot.fast_reveal && can_write_timer)
        ? (loot.reveal_speed / 20.0f)
        : 0.0f;

    int zeroed = 0;
    for (const Entity& e : world.Entities()) {
        if (!e.is_loot) {
            continue;
        }

        const bool in_range =
            !world.Local().valid || loot.max_distance <= 0.0f || e.distance <= loot.max_distance;

        // detect fence cash
        const bool is_fence_cash = caps.fence_cash && t.fence_cash_class_id.known() &&
                                   e.class_id == static_cast<std::uint32_t>(t.fence_cash_class_id.value);

        // value filter (skip for fence cash)
        if (caps.loot_value && !is_fence_cash) {
            if (!PassesValueFilter(e, loot, false)) {
                continue;
            }
        }

        // instant loot (zero timer)
        if (loot.instant && can_write_timer && in_range && e.loot_timer_valid) {
            const std::uintptr_t addr =
                e.base + static_cast<std::uintptr_t>(t.ent_loot_timer.value);
            float live = 0.0f;
            if (process.Read(addr, live) && std::isfinite(live) && live > 0.0f) {
                const float zero = 0.0f;
                if (process.Write(addr, zero)) {
                    ++zeroed;
                }
            }
        } else if (loot.fast_reveal && reveal_dt > 0.0f && in_range && e.loot_timer_valid) {
            // fast reveal: reduce timer by multiplied amount each frame
            const std::uintptr_t addr =
                e.base + static_cast<std::uintptr_t>(t.ent_loot_timer.value);
            float live = 0.0f;
            if (process.Read(addr, live) && std::isfinite(live) && live > 0.0f) {
                const float reduced = std::max(0.0f, live - live * reveal_dt);
                process.Write(addr, reduced);
                ++zeroed;
            }
        }

        if (!draw_loot || !in_range) {
            continue;
        }
        Vec2 screen{};
        if (!WorldToScreen(vp, layout, e.position, width, height, screen)) {
            continue;
        }

        const ImU32 dot_color = is_fence_cash ? cash_color : color;
        draw->AddCircleFilled(ImVec2(screen.x, screen.y), 3.0f, dot_color, 8);

        if (loot.names) {
            char label_buf[64];
            if (is_fence_cash && caps.loot_value && e.loot_value > 0.0f) {
                std::snprintf(label_buf, sizeof(label_buf), "$%.0f", e.loot_value);
            } else {
                const char* base_label = e.name.empty() ? "loot" : e.name.c_str();
                if (caps.loot_value && e.loot_value > 0.0f) {
                    std::snprintf(label_buf, sizeof(label_buf), "%s $%.0f", base_label, e.loot_value);
                } else {
                    std::snprintf(label_buf, sizeof(label_buf), "%s", base_label);
                }
            }
            const ImVec2 size = ImGui::CalcTextSize(label_buf);
            DrawOutlinedText(draw, ImVec2(screen.x - size.x * 0.5f, screen.y - size.y - 3.0f),
                             dot_color, label_buf);
        }
        if (world.Local().valid) {
            char dist_buf[24];
            std::snprintf(dist_buf, sizeof(dist_buf), "%.0fm", e.distance);
            const ImVec2 dsz = ImGui::CalcTextSize(dist_buf);
            DrawOutlinedText(draw, ImVec2(screen.x - dsz.x * 0.5f, screen.y + 3.0f),
                             IM_COL32(180, 180, 180, 180), dist_buf);
        }
    }
    state.zeroed_last_frame = zeroed;
    if (zeroed > 0) {
        state.last_reason.clear();
    }
}

}  // namespace rr
