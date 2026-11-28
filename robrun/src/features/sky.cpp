#include "features/features.hpp"

#include <cstdint>

namespace rr {
namespace {

// Resolve an Rva-typed offset to an absolute address in the target process.
std::uintptr_t GlobalAddr(const Process& process, const Offset& off) {
    if (!off.known() || off.kind == AddrKind::Unknown) {
        return 0;
    }
    return process.Base() + static_cast<std::uintptr_t>(off.value);
}

void WriteRgb(const Process& process, std::uintptr_t addr, const float (&c)[4]) {
    if (addr == 0) return;
    process.Write(addr + 0,  c[0]);
    process.Write(addr + 4,  c[1]);
    process.Write(addr + 8,  c[2]);
}

}  // namespace

void RunSky(const Settings& settings, const Process& process, SkyState& state) {
    if (!process.Writable()) {
        const bool wants_change =
            settings.camera.sky.mode != 0 || settings.camera.fog.mode != 0;
        if (wants_change) {
            state.last_reason = "handle is read-only; enable misc.writable";
        } else {
            state.last_reason.clear();
        }
        return;
    }

    const OffsetTable& t = Offsets();

    // -------------------------------------------------------------------------
    // Sky
    // -------------------------------------------------------------------------
    const SkyMode sky_mode = static_cast<SkyMode>(settings.camera.sky.mode);

    if (sky_mode != SkyMode::Original) {
        if (!state.sky_modified) {
            if (t.sky_brightness.known()) {
                process.Read(GlobalAddr(process, t.sky_brightness),
                             state.saved_sky_brightness);
                state.have_saved_sky_brightness = true;
            }
            state.sky_modified = true;
        }

        if (sky_mode == SkyMode::NoSky) {
            const std::uintptr_t en = GlobalAddr(process, t.sky_enabled);
            if (en != 0) {
                std::uint8_t off_val = 0;
                process.Write(en, off_val);
            } else {
                const std::uintptr_t br = GlobalAddr(process, t.sky_brightness);
                if (br != 0) {
                    const float zero = 0.0f;
                    process.Write(br, zero);
                }
            }
        } else {
            // Custom
            const std::uintptr_t br = GlobalAddr(process, t.sky_brightness);
            if (br != 0) {
                process.Write(br, settings.camera.sky.brightness);
            }
            WriteRgb(process, GlobalAddr(process, t.sky_color),
                     settings.camera.sky.color);
            WriteRgb(process, GlobalAddr(process, t.sky_horizon_color),
                     settings.camera.sky.horizon);
            const std::uintptr_t rot = GlobalAddr(process, t.sky_rotation);
            if (rot != 0) {
                process.Write(rot, settings.camera.sky.rotation);
            }
            const std::uintptr_t sun = GlobalAddr(process, t.sun_enabled);
            if (sun != 0) {
                std::uint8_t sun_val =
                    settings.camera.sky.sun_enabled ? std::uint8_t(1) : std::uint8_t(0);
                process.Write(sun, sun_val);
            }
            const std::uintptr_t en = GlobalAddr(process, t.sky_enabled);
            if (en != 0) {
                std::uint8_t on_val = 1;
                process.Write(en, on_val);
            }
        }
    } else if (state.sky_modified) {
        if (state.have_saved_sky_brightness && t.sky_brightness.known()) {
            process.Write(GlobalAddr(process, t.sky_brightness),
                          state.saved_sky_brightness);
        }
        const std::uintptr_t en = GlobalAddr(process, t.sky_enabled);
        if (en != 0) {
            std::uint8_t on_val = 1;
            process.Write(en, on_val);
        }
        const std::uintptr_t sun = GlobalAddr(process, t.sun_enabled);
        if (sun != 0) {
            std::uint8_t on_val = 1;
            process.Write(sun, on_val);
        }
        state.sky_modified = false;
        state.have_saved_sky_brightness = false;
    }

    // -------------------------------------------------------------------------
    // Fog
    // -------------------------------------------------------------------------
    const FogMode fog_mode = static_cast<FogMode>(settings.camera.fog.mode);

    if (fog_mode != FogMode::Original) {
        if (!state.fog_modified) {
            if (t.fog_density.known()) {
                process.Read(GlobalAddr(process, t.fog_density),
                             state.saved_fog_density);
                state.have_saved_fog_density = true;
            }
            state.fog_modified = true;
        }

        if (fog_mode == FogMode::NoFog) {
            const std::uintptr_t en = GlobalAddr(process, t.fog_enabled);
            if (en != 0) {
                std::uint8_t off_val = 0;
                process.Write(en, off_val);
            } else {
                const std::uintptr_t dens = GlobalAddr(process, t.fog_density);
                if (dens != 0) {
                    const float zero = 0.0f;
                    process.Write(dens, zero);
                }
            }
        } else {
            // Custom
            const std::uintptr_t dens = GlobalAddr(process, t.fog_density);
            if (dens != 0) {
                process.Write(dens, settings.camera.fog.density);
            }
            const std::uintptr_t start = GlobalAddr(process, t.fog_start_distance);
            if (start != 0) {
                process.Write(start, settings.camera.fog.start_distance);
            }
            const std::uintptr_t opac = GlobalAddr(process, t.fog_opacity);
            if (opac != 0) {
                process.Write(opac, settings.camera.fog.opacity);
            }
            WriteRgb(process, GlobalAddr(process, t.fog_color),
                     settings.camera.fog.color);
            const std::uintptr_t en = GlobalAddr(process, t.fog_enabled);
            if (en != 0) {
                std::uint8_t on_val = 1;
                process.Write(en, on_val);
            }
        }
    } else if (state.fog_modified) {
        if (state.have_saved_fog_density && t.fog_density.known()) {
            process.Write(GlobalAddr(process, t.fog_density),
                          state.saved_fog_density);
        }
        const std::uintptr_t en = GlobalAddr(process, t.fog_enabled);
        if (en != 0) {
            std::uint8_t on_val = 1;
            process.Write(en, on_val);
        }
        state.fog_modified = false;
        state.have_saved_fog_density = false;
    }

    state.last_reason.clear();
}

}  // namespace rr
