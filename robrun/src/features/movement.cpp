#include "features/features.hpp"

#include <algorithm>

namespace rr {
namespace {

UpAxis AxisOf(const Settings& s) { return s.misc.up_axis == 1 ? UpAxis::Y : UpAxis::Z; }

const Offset& LocalPositionField() {
    const OffsetTable& t = Offsets();
    return t.local_position.known() ? t.local_position : t.ent_position;
}

void RestoreSaved(const Process& process, const World& world, MovementState& state) {
    const OffsetTable& t = Offsets();
    const LocalPlayer& local = world.Local();
    if (!local.valid || !process.Writable()) {
        state.have_saved_mode = false;
        state.have_saved_gravity = false;
        state.active = false;
        return;
    }
    if (state.have_saved_mode && t.local_move_mode.known()) {
        process.Write(local.base + static_cast<std::uintptr_t>(t.local_move_mode.value),
                      state.saved_mode);
    }
    if (state.have_saved_gravity && t.local_gravity_scale.known()) {
        process.Write(local.base + static_cast<std::uintptr_t>(t.local_gravity_scale.value),
                      state.saved_gravity);
    }
    state.have_saved_mode = false;
    state.have_saved_gravity = false;
    state.active = false;
}

}  // namespace

void RunMovement(const World& world, const Settings& settings, const Process& process,
                 const Hotkeys& keys, MovementState& state) {
    const MovementSettings& move = settings.move;
    const OffsetTable& t = Offsets();
    const LocalPlayer& local = world.Local();

    if (!move.noclip) {
        if (state.active) {
            RestoreSaved(process, world, state);
        }
        return;
    }

    if (!process.Writable()) {
        state.last_reason = "handle is read-only; enable misc.writable";
        return;
    }
    if (!local.valid) {
        state.last_reason = "local pawn not resolved";
        return;
    }

    const NoclipMode mode = static_cast<NoclipMode>(move.mode);

    if (move.zero_gravity && t.local_gravity_scale.known()) {
        const std::uintptr_t addr =
            local.base + static_cast<std::uintptr_t>(t.local_gravity_scale.value);
        if (!state.have_saved_gravity) {
            float original = 0.0f;
            if (process.Read(addr, original) && std::isfinite(original)) {
                state.saved_gravity = original;  // restore the real value, never a guessed 1.0f
                state.have_saved_gravity = true;
            }
        }
        if (state.have_saved_gravity) {
            const float zero = 0.0f;
            process.Write(addr, zero);
        }
    } else if (!move.zero_gravity && state.have_saved_gravity && t.local_gravity_scale.known()) {
        process.Write(local.base + static_cast<std::uintptr_t>(t.local_gravity_scale.value),
                      state.saved_gravity);
        state.have_saved_gravity = false;
    }

    if (mode == NoclipMode::MoveModeWrite) {
        if (!world.Caps().move_mode) {
            state.last_reason = "needs local_move_mode and noclip_mode_on";
            return;
        }
        const std::uintptr_t addr =
            local.base + static_cast<std::uintptr_t>(t.local_move_mode.value);
        if (!state.have_saved_mode) {
            std::uint32_t original = 0;
            if (!process.Read(addr, original)) {
                state.last_reason = "could not read local_move_mode";
                return;
            }
            state.saved_mode = original;
            state.have_saved_mode = true;
        }
        const std::uint32_t wanted = static_cast<std::uint32_t>(t.noclip_mode_on.value);
        process.Write(addr, wanted);
        state.active = true;
        state.last_reason.clear();
        return;
    }

    // PositionFly: writes the local position directly, so it needs one field
    // only. Movement is in view space when view angles are readable, world
    // space otherwise.
    const Offset& position_field = LocalPositionField();
    if (!position_field.known()) {
        state.last_reason = "needs local_position or ent_position";
        return;
    }
    const std::uintptr_t addr = local.base + static_cast<std::uintptr_t>(position_field.value);

    Vec3 current{};
    if (!process.Read(addr, current) || !PlausibleCoord(current, settings.misc.coord_limit)) {
        state.last_reason = "position read failed";
        return;
    }

    const UpAxis axis = AxisOf(settings);
    Vec3 forward{};
    Vec3 right{};
    if (local.angles_valid) {
        forward = ForwardFromAngles(local.view_angles, axis);
        right = RightFromAngles(local.view_angles, axis);
    } else {
        forward = axis == UpAxis::Z ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
        right = axis == UpAxis::Z ? Vec3{0.0f, -1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
    }
    const Vec3 up = UpVector(axis);

    Vec3 wish{};
    if (keys.Down(move.key_forward)) {
        wish += forward;
    }
    if (keys.Down(move.key_back)) {
        wish += forward * -1.0f;
    }
    if (keys.Down(move.key_right)) {
        wish += right;
    }
    if (keys.Down(move.key_left)) {
        wish += right * -1.0f;
    }
    if (keys.Down(move.key_up)) {
        wish += up;
    }
    if (keys.Down(move.key_down)) {
        wish += up * -1.0f;
    }

    state.active = true;
    state.last_reason.clear();

    const Vec3 direction = Normalized(wish);
    if (Length(direction) < 0.5f) {
        // Hold position instead of falling: rewrite the same coordinates.
        process.Write(addr, current);
        return;
    }

    const float speed = std::clamp(move.speed, 0.01f, 1000.0f);
    const Vec3 next = current + direction * speed;
    if (!PlausibleCoord(next, settings.misc.coord_limit)) {
        state.last_reason = "computed position out of bounds; write skipped";
        return;
    }
    process.Write(addr, next);
}

}  // namespace rr
