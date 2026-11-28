#include "features/features.hpp"

#include <algorithm>
#include <cmath>

namespace rr {
namespace {

MatrixLayout LayoutOf(const Settings& s) {
    return s.misc.matrix_layout == 1 ? MatrixLayout::ColumnMajor : MatrixLayout::RowMajor;
}

UpAxis AxisOf(const Settings& s) { return s.misc.up_axis == 1 ? UpAxis::Y : UpAxis::Z; }

bool Eligible(const World& world, const Settings& settings, AimState& state, const Entity& e) {
    if (e.is_loot) {
        return false;
    }
    if (settings.aim.dead_check && !e.alive) {
        return false;
    }
    if (settings.aim.skip_knocked && world.Caps().knocked && e.is_knocked) {
        state.skip_knocked_last_frame = true;
        state.diag_skip_reason = "knocked: " + (e.name.empty() ? "?" : e.name);
        return false;
    }
    if (!IsHostile(world, e, settings.aim.team_check)) {
        return false;
    }
    if (settings.aim.max_distance > 0.0f && world.Local().valid &&
        e.distance > settings.aim.max_distance) {
        return false;
    }
    return true;
}

Vec3 AimPoint(const Settings& settings, const Entity& e) {
    return settings.aim.target_head ? e.head : e.position;
}

// Re-reads the two fields that decide whether a target is still worth input,
// immediately before any mouse event is emitted.
bool StillValid(const Process& process, const Settings& settings, const Entity& e) {
    const OffsetTable& t = Offsets();
    if (t.ent_health.known() && settings.aim.dead_check) {
        float health = 0.0f;
        if (!process.Read(e.base + static_cast<std::uintptr_t>(t.ent_health.value), health)) {
            return false;
        }
        if (!std::isfinite(health) || health <= 0.0f) {
            return false;
        }
    }
    if (t.ent_position.known()) {
        Vec3 position{};
        if (!process.Read(e.base + static_cast<std::uintptr_t>(t.ent_position.value), position)) {
            return false;
        }
        if (!PlausibleCoord(position, settings.misc.coord_limit)) {
            return false;
        }
    }
    return true;
}

}  // namespace

void RunAimbot(const World& world, const Settings& settings, const Process& process,
               const Hotkeys& keys, Mouse& mouse, AimState& state, ImDrawList* draw, int width,
               int height) {
    const AimSettings& aim = settings.aim;
    const FovMode mode = static_cast<FovMode>(aim.fov_mode);
    const ImVec2 centre(static_cast<float>(width) * 0.5f, static_cast<float>(height) * 0.5f);

    if (draw != nullptr && aim.enabled && aim.draw_fov) {
        if (mode == FovMode::ScreenPixels && aim.fov_pixels > 1.0f) {
            draw->AddCircle(centre, aim.fov_pixels, IM_COL32(200, 200, 200, 70), 64, 1.0f);
        }
    }

    const bool holding = aim.enabled && keys.Down(aim.key);
    if (!holding) {
        if (state.engaged) {
            mouse.ResetAccumulator();
        }
        state.engaged = false;
        state.locked = 0;
        return;
    }

    // Input only goes out while the target's own window owns the foreground.
    if (!TargetWindowFocused(process.Pid())) {
        state.engaged = false;
        state.locked = 0;
        state.last_reason = "target window not focused";
        mouse.ResetAccumulator();
        return;
    }

    const Capability& caps = world.Caps();
    if (mode == FovMode::ScreenPixels && (!world.HasViewMatrix() || !caps.view_matrix)) {
        state.last_reason = "screen FOV mode needs view_matrix";
        return;
    }
    if (mode == FovMode::AngularDegrees && (!caps.angles || !world.Local().angles_valid)) {
        state.last_reason = "angular FOV mode needs local_view_angles";
        return;
    }
    if (!caps.entities || !caps.positions) {
        state.last_reason = "no entity positions";
        return;
    }

    const MatrixLayout layout = LayoutOf(settings);
    const UpAxis axis = AxisOf(settings);
    const Matrix4& vp = world.ViewProjection();
    const LocalPlayer& local = world.Local();

    const Entity* best = nullptr;
    float best_score = 0.0f;
    Vec2 best_screen{};
    Vec3 best_angles{};

    state.skip_knocked_last_frame = false;
    for (const Entity& e : world.Entities()) {
        if (!Eligible(world, settings, state, e)) {
            continue;
        }
        const Vec3 point = AimPoint(settings, e);

        if (mode == FovMode::ScreenPixels) {
            Vec2 screen{};
            if (!WorldToScreen(vp, layout, point, width, height, screen)) {
                continue;
            }
            const float score = ScreenDistance({centre.x, centre.y}, screen);
            if (score > aim.fov_pixels) {
                continue;
            }
            if (best == nullptr || score < best_score) {
                best = &e;
                best_score = score;
                best_screen = screen;
            }
        } else {
            if (!local.valid) {
                continue;
            }
            const Vec3 wanted = CalcAngles(local.position, point, axis);
            const float score = AngularDistance(local.view_angles, wanted);
            if (score > aim.fov_degrees) {
                continue;
            }
            if (best == nullptr || score < best_score) {
                best = &e;
                best_score = score;
                best_angles = wanted;
            }
        }
    }

    // Sticky: keep last frame's target while it is still inside the cone.
    if (aim.sticky_target && state.locked != 0 && best != nullptr && best->base != state.locked) {
        const Entity* held = world.FindByBase(state.locked);
        if (held != nullptr && Eligible(world, settings, state, *held)) {
            const Vec3 point = AimPoint(settings, *held);
            if (mode == FovMode::ScreenPixels) {
                Vec2 screen{};
                if (WorldToScreen(vp, layout, point, width, height, screen) &&
                    ScreenDistance({centre.x, centre.y}, screen) <= aim.fov_pixels) {
                    best = held;
                    best_screen = screen;
                }
            } else if (local.valid) {
                const Vec3 wanted = CalcAngles(local.position, point, axis);
                if (AngularDistance(local.view_angles, wanted) <= aim.fov_degrees) {
                    best = held;
                    best_angles = wanted;
                }
            }
        }
    }

    if (best == nullptr) {
        state.engaged = false;
        state.locked = 0;
        mouse.ResetAccumulator();
        return;
    }

    if (!StillValid(process, settings, *best)) {
        state.engaged = false;
        state.locked = 0;
        state.last_reason = "target failed revalidation";
        mouse.ResetAccumulator();
        return;
    }
    if (!TargetWindowFocused(process.Pid())) {
        state.engaged = false;
        state.locked = 0;
        mouse.ResetAccumulator();
        return;
    }

    state.locked = best->base;
    state.engaged = true;
    state.last_reason.clear();

    const float smoothing = std::max(1.0f, aim.smoothing);
    float dx = 0.0f;
    float dy = 0.0f;

    if (mode == FovMode::ScreenPixels) {
        // pixels_per_count is uncalibrated: it is the conversion between screen
        // pixels and mouse counts on this build and this sensitivity setting.
        dx = ((best_screen.x - centre.x) / smoothing) * aim.pixels_per_count;
        dy = ((best_screen.y - centre.y) / smoothing) * aim.pixels_per_count;
    } else {
        const Vec3 stepped = ApproachAngles(local.view_angles, best_angles, smoothing);
        Vec3 delta = AngleDelta(local.view_angles, stepped);
        if (aim.invert_pitch) {
            delta.x = -delta.x;
        }
        // counts_per_degree is uncalibrated: measure it once per sensitivity.
        dx = delta.y * aim.counts_per_degree;
        dy = delta.x * aim.counts_per_degree;
    }

    if (draw != nullptr && aim.draw_fov && mode == FovMode::ScreenPixels) {
        draw->AddLine(centre, ImVec2(best_screen.x, best_screen.y), IM_COL32(255, 80, 80, 140),
                      1.0f);
    }

    // Target interpolation and network latency are not modelled: the aim point
    // is wherever the replicated position was when this frame was read.
    mouse.Move(dx, dy, aim.max_counts_per_frame);
}

}  // namespace rr
