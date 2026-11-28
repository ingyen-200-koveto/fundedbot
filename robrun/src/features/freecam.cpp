#include "features/features.hpp"

#include <algorithm>
#include <cmath>

namespace rr {
namespace {

UpAxis AxisOf(const Settings& s) { return s.misc.up_axis == 1 ? UpAxis::Y : UpAxis::Z; }

// Choose the best address to use as the camera position.
// Prefers camera_position, falls back to local_position, then ent_position.
std::uintptr_t CameraAddr(const Process& process, const World& world) {
    const OffsetTable& t = Offsets();
    const LocalPlayer& local = world.Local();

    if (t.camera_position.known()) {
        return process.Base() + static_cast<std::uintptr_t>(t.camera_position.value);
    }
    if (t.local_position.known() && local.valid) {
        return local.base + static_cast<std::uintptr_t>(t.local_position.value);
    }
    if (t.ent_position.known() && local.valid) {
        return local.base + static_cast<std::uintptr_t>(t.ent_position.value);
    }
    return 0;
}

void RestorePosition(const Process& process, FreecamState& state, const World& world) {
    if (!state.have_saved) {
        return;
    }
    const std::uintptr_t addr = CameraAddr(process, world);
    if (addr != 0) {
        process.Write(addr, state.saved_position);
    }
    state.have_saved = false;
    state.active = false;
}

}  // namespace

void RunFreecam(const World& world, const Settings& settings, const Process& process,
                const Hotkeys& keys, FreecamState& state) {
    const FreecamSettings& fc = settings.camera.freecam;

    if (!fc.enabled) {
        if (state.active) {
            RestorePosition(process, state, world);
        }
        return;
    }

    if (keys.Pressed(fc.key)) {
        state.active = !state.active;
        if (state.active) {
            const std::uintptr_t addr = CameraAddr(process, world);
            if (addr == 0) {
                state.active = false;
                state.last_reason = "needs camera_position, local_position, or ent_position offset";
                return;
            }
            if (!process.Writable()) {
                state.active = false;
                state.last_reason = "handle is read-only; enable misc.writable";
                return;
            }
            Vec3 current{};
            if (!process.Read(addr, current) ||
                !PlausibleCoord(current, settings.misc.coord_limit)) {
                state.active = false;
                state.last_reason = "initial position read failed";
                return;
            }
            state.saved_position = current;
            state.position = current;
            state.have_saved = true;
        } else {
            RestorePosition(process, state, world);
            state.last_reason.clear();
            return;
        }
    }

    if (!state.active) {
        return;
    }

    if (!process.Writable()) {
        RestorePosition(process, state, world);
        state.last_reason = "handle is read-only; enable misc.writable";
        return;
    }

    const std::uintptr_t addr = CameraAddr(process, world);
    if (addr == 0) {
        RestorePosition(process, state, world);
        state.last_reason = "camera address lost";
        return;
    }

    const LocalPlayer& local = world.Local();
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
    if (keys.Down(fc.key_forward)) wish += forward;
    if (keys.Down(fc.key_back))    wish += forward * -1.0f;
    if (keys.Down(fc.key_right))   wish += right;
    if (keys.Down(fc.key_left))    wish += right * -1.0f;
    if (keys.Down(fc.key_up))      wish += up;
    if (keys.Down(fc.key_down))    wish += up * -1.0f;

    const Vec3 dir = Normalized(wish);
    if (Length(dir) > 0.5f) {
        const float boost = keys.Down(fc.key_boost) ? fc.boost_multiplier : 1.0f;
        const float speed = std::clamp(fc.speed, 0.01f, 1000.0f) * boost;
        const Vec3 next = state.position + dir * speed;
        if (PlausibleCoord(next, settings.misc.coord_limit)) {
            state.position = next;
        }
    }

    process.Write(addr, state.position);
    state.last_reason.clear();
}

}  // namespace rr
