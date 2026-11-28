#include <windows.h>

#include <chrono>
#include <cstdio>
#include <string>

#include "core/offsets.hpp"
#include "core/settings.hpp"
#include "features/features.hpp"
#include "game/world.hpp"
#include "imgui.h"
#include "platform/input.hpp"
#include "platform/process.hpp"
#include "ui/menu.hpp"
#include "ui/mobile.hpp"
#include "ui/overlay.hpp"
#include "ui/radar.hpp"

namespace {

void PrintStatus(const rr::World& world) {
    for (const std::string& line : world.Status()) {
        std::printf("[world] %s\n", line.c_str());
    }
    std::fflush(stdout);
}

}  // namespace

int main() {
    std::printf("robrun external -- read-only until misc.writable is enabled\n");

    std::string error;
    if (rr::LoadSettings("settings.json", error)) {
        std::printf("[init] settings.json loaded\n");
    } else {
        std::printf("[init] %s (using defaults)\n", error.c_str());
    }
    if (rr::LoadOffsets("offsets.json", error)) {
        std::printf("[init] offsets.json loaded, %zu entries still unknown\n",
                    rr::UnknownOffsetCount());
    } else {
        std::printf("[init] %s\n", error.c_str());
        std::printf("[init] every offset is unknown; open CONFIG and press "
                    "\"save offsets template\" to get a fillable offsets.json\n");
    }

    rr::Settings& settings = rr::Config();
    rr::Process process;
    if (!process.Attach(settings.misc.process, settings.misc.writable, error)) {
        std::printf("[init] attach failed: %s\n", error.c_str());
    } else {
        std::printf("[init] attached to %s pid %lu base 0x%llX size 0x%llX\n",
                    settings.misc.process, static_cast<unsigned long>(process.Pid()),
                    static_cast<unsigned long long>(process.Base()),
                    static_cast<unsigned long long>(process.ImageSize()));
    }

    rr::Overlay overlay;
    if (!overlay.Create(error)) {
        std::printf("[fatal] overlay: %s\n", error.c_str());
        return 1;
    }
    std::printf("[init] overlay up at %dx%d\n", overlay.Width(), overlay.Height());

    rr::World world;
    rr::Hotkeys keys;
    rr::Mouse mouse;
    rr::AimState aim_state;
    rr::MovementState movement_state;
    rr::LootState loot_state;
    rr::FreecamState freecam_state;
    rr::SkyState sky_state;

    rr::MenuContext menu;
    menu.settings = &settings;
    menu.world = &world;
    menu.process = &process;
    menu.aim = &aim_state;
    menu.movement = &movement_state;
    menu.loot = &loot_state;
    menu.freecam = &freecam_state;
    menu.sky = &sky_state;

    // Mobile HTTP server
    rr::MobileServer mobile_server;
    rr::MobileStatus mobile_status;
    bool mobile_was_enabled = false;

    bool menu_open = true;
    overlay.SetInteractive(true, nullptr);

    auto last_frame = std::chrono::steady_clock::now();
    float fps = 0.0f;
    int run = 0;

    while (overlay.PumpMessages()) {
        keys.Poll();

        if (keys.Pressed(settings.misc.panic_key) || menu.quit_requested) {
            break;
        }
        if (keys.Pressed(settings.misc.menu_key)) {
            menu_open = !menu_open;
            overlay.SetInteractive(menu_open, rr::TargetWindow(process.Pid()));
        }
        if (menu.reattach_requested) {
            menu.reattach_requested = false;
            mouse.ReleaseAll();
            process.Detach();
            if (process.Attach(settings.misc.process, settings.misc.writable, error)) {
                menu.last_message = "attached to " + std::string(settings.misc.process);
            } else {
                menu.last_message = error;
            }
            std::printf("[attach] %s\n", menu.last_message.c_str());
        }
        if (process.Attached() && process.Writable() != settings.misc.writable) {
            // The access mask is fixed at OpenProcess, so the toggle needs a re-attach.
            menu.reattach_requested = true;
        }
        if (process.Attached() && !process.Alive()) {
            std::printf("[attach] target exited\n");
            mouse.ReleaseAll();
            process.Detach();
        }

        // mobile server lifecycle
        if (settings.misc.mobile_enabled && !mobile_was_enabled) {
            std::string err;
            if (mobile_server.Start(settings.misc.mobile_port, mobile_status, err)) {
                menu.mobile_running = true;
                menu.mobile_url = mobile_server.GetUrl();
                std::printf("[mobile] server started: %s\n", menu.mobile_url.c_str());
            } else {
                std::printf("[mobile] %s\n", err.c_str());
            }
            mobile_was_enabled = true;
        } else if (!settings.misc.mobile_enabled && mobile_was_enabled) {
            mobile_server.Stop();
            menu.mobile_running = false;
            mobile_was_enabled = false;
        }
        if (mobile_server.Running()) {
            rr::ApplyMobileToggles(settings, mobile_status);
            rr::UpdateMobileStatus(settings, mobile_status, fps,
                                   static_cast<int>(world.Entities().size()));
        }

        world.Refresh(process, settings);
        if (world.StatusChanged()) {
            PrintStatus(world);
        }

        if (!overlay.BeginFrame()) {
            continue;
        }

        const int width = overlay.Width();
        const int height = overlay.Height();
        ImDrawList* background = ImGui::GetBackgroundDrawList();

        rr::RunEsp(world, settings, background, width, height);
        rr::RunLoot(world, settings, process, loot_state, background, width, height);
        rr::RunMovement(world, settings, process, keys, movement_state);
        rr::RunFreecam(world, settings, process, keys, freecam_state);
        rr::RunSky(settings, process, sky_state);
        rr::RunAimbot(world, settings, process, keys, mouse, aim_state, background, width, height);

        if (settings.misc.draw_crosshair) {
            rr::DrawCrosshair(width, height);
        }
        menu.last_fps = fps;
        rr::DrawWatermark(menu, fps);
        rr::DrawStatusPanel(menu);
        rr::DrawRadar(world, settings);
        if (menu_open) {
            rr::DrawMenu(menu);
        }

        overlay.EndFrame();

        const auto now = std::chrono::steady_clock::now();
        const float seconds = std::chrono::duration<float>(now - last_frame).count();
        last_frame = now;
        if (seconds > 0.0f) {
            fps = fps > 0.0f ? (fps * 0.9f + (1.0f / seconds) * 0.1f) : 1.0f / seconds;
        }
        ++run;

        // overlay FPS cap
        if (settings.misc.overlay_fps > 0) {
            const float frame_budget_ms = 1000.0f / static_cast<float>(settings.misc.overlay_fps);
            const float elapsed_ms = std::chrono::duration<float, std::milli>(
                std::chrono::steady_clock::now() - last_frame).count();
            const float sleep_ms = frame_budget_ms - elapsed_ms;
            if (sleep_ms > 1.0f) {
                Sleep(static_cast<DWORD>(sleep_ms));
            }
        }
    }

    // One cleanup path for both the panic key and a normal unload.
    mouse.ReleaseAll();
    settings.move.noclip = false;
    settings.loot.range_override = false;
    settings.camera.freecam.enabled = false;
    settings.camera.sky.mode = 0;
    settings.camera.fog.mode = 0;
    rr::RunMovement(world, settings, process, keys, movement_state);
    rr::RunFreecam(world, settings, process, keys, freecam_state);
    rr::RunSky(settings, process, sky_state);
    rr::RunLoot(world, settings, process, loot_state, nullptr, overlay.Width(), overlay.Height());

    if (rr::SaveSettings("settings.json", error)) {
        std::printf("[exit] settings.json written after %d frames\n", run);
    } else {
        std::printf("[exit] %s\n", error.c_str());
    }
    overlay.Destroy();
    process.Detach();
    return 0;
}
