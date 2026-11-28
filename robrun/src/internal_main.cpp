#include <windows.h>

#include <cstdio>
#include <fstream>
#include <string>

#include "core/offsets.hpp"
#include "core/settings.hpp"
#include "features/features.hpp"
#include "game/world.hpp"
#include "imgui.h"
#include "platform/input.hpp"
#include "platform/process.hpp"
#include "ui/menu.hpp"
#include "ui/present_hook.hpp"

// Injected build: the menu is drawn inside RobRun's own swapchain, so there is
// no second window, no click-through and nothing for the compositor to do.
// Reads and writes go through memcpy after a VirtualQuery check instead of
// ReadProcessMemory, which also means no process handle is ever opened.

namespace {

HMODULE g_module = nullptr;
std::string g_directory;
std::string g_settings_path;
std::string g_offsets_path;
std::string g_log_path;

rr::Process g_process;
rr::World g_world;
rr::Hotkeys g_keys;
rr::Mouse g_mouse;
rr::AimState g_aim;
rr::MovementState g_movement;
rr::LootState g_loot;
rr::FreecamState g_freecam;
rr::SkyState g_sky;
rr::MenuContext g_menu;

bool g_requested_writable = false;

void Log(const std::string& line) {
    if (g_log_path.empty()) {
        return;
    }
    std::ofstream out(g_log_path, std::ios::app);
    if (!out) {
        return;
    }
    out << line << '\n';
}

std::string ModuleDirectory(HMODULE module) {
    wchar_t path[MAX_PATH] = {};
    if (GetModuleFileNameW(module, path, MAX_PATH) == 0) {
        return {};
    }
    std::wstring full(path);
    const std::size_t slash = full.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return {};
    }
    return rr::Narrow(full.substr(0, slash + 1));
}

void Reattach() {
    std::string error;
    rr::Settings& settings = rr::Config();
    if (g_process.AttachSelf(settings.misc.writable, error)) {
        g_requested_writable = settings.misc.writable;
        g_menu.last_message = "in-process: " + g_process.ImageName();
    } else {
        g_menu.last_message = error;
    }
    Log("[attach] " + g_menu.last_message);
}

// Runs on the render thread, inside the Present hook, with an ImGui frame open.
void OnFrame(HWND window, int width, int height) {
    (void)window;
    rr::Settings& settings = rr::Config();

    g_keys.Poll();

    if (g_keys.Pressed(settings.misc.menu_key)) {
        rr::SetMenuOpen(!rr::MenuOpen());
    }
    if (g_keys.Pressed(settings.misc.panic_key) || g_menu.quit_requested) {
        g_mouse.ReleaseAll();
        settings.move.noclip = false;
        settings.loot.range_override = false;
        settings.camera.freecam.enabled = false;
        settings.camera.sky.mode = 0;
        settings.camera.fog.mode = 0;
        rr::RunMovement(g_world, settings, g_process, g_keys, g_movement);
        rr::RunFreecam(g_world, settings, g_process, g_keys, g_freecam);
        rr::RunSky(settings, g_process, g_sky);
        rr::RunLoot(g_world, settings, g_process, g_loot, nullptr, width, height);
        rr::RequestHookUnload();
        return;
    }

    if (g_menu.reattach_requested || g_requested_writable != settings.misc.writable) {
        g_menu.reattach_requested = false;
        g_mouse.ReleaseAll();
        Reattach();
    }

    g_world.Refresh(g_process, settings);
    if (g_world.StatusChanged()) {
        for (const std::string& line : g_world.Status()) {
            Log("[world] " + line);
        }
    }

    ImDrawList* background = ImGui::GetBackgroundDrawList();
    rr::RunEsp(g_world, settings, background, width, height);
    rr::RunLoot(g_world, settings, g_process, g_loot, background, width, height);
    rr::RunMovement(g_world, settings, g_process, g_keys, g_movement);
    rr::RunFreecam(g_world, settings, g_process, g_keys, g_freecam);
    rr::RunSky(settings, g_process, g_sky);
    rr::RunAimbot(g_world, settings, g_process, g_keys, g_mouse, g_aim, background, width, height);

    if (settings.misc.draw_crosshair) {
        rr::DrawCrosshair(width, height);
    }
    rr::DrawWatermark(g_menu, ImGui::GetIO().Framerate);
    rr::DrawStatusPanel(g_menu);
    if (rr::MenuOpen()) {
        rr::DrawMenu(g_menu);
    }
}

DWORD WINAPI Worker(LPVOID parameter) {
    g_module = static_cast<HMODULE>(parameter);
    g_directory = ModuleDirectory(g_module);
    g_settings_path = g_directory + "settings.json";
    g_offsets_path = g_directory + "offsets.json";
    g_log_path = g_directory + "robrun_int.log";

    Log("--- robrun internal start");

    std::string error;
    if (rr::LoadSettings(g_settings_path, error)) {
        Log("[init] settings loaded from " + g_settings_path);
    } else {
        Log("[init] " + error + " (using defaults)");
    }
    if (rr::LoadOffsets(g_offsets_path, error)) {
        Log("[init] offsets loaded, " + std::to_string(rr::UnknownOffsetCount()) +
            " entries still unknown");
    } else {
        Log("[init] " + error);
        Log("[init] every offset is unknown; CONFIG -> save offsets template writes a fillable "
            "offsets.json next to this module");
    }

    Reattach();

    g_menu.settings = &rr::Config();
    g_menu.world = &g_world;
    g_menu.process = &g_process;
    g_menu.aim = &g_aim;
    g_menu.movement = &g_movement;
    g_menu.loot = &g_loot;
    g_menu.freecam = &g_freecam;
    g_menu.sky = &g_sky;
    g_menu.settings_path = g_settings_path;
    g_menu.offsets_path = g_offsets_path;

    if (!rr::InstallPresentHook(&OnFrame, error)) {
        Log("[fatal] " + error);
        FreeLibraryAndExitThread(g_module, 0);
        return 0;
    }
    Log("[init] present hook installed; INSERT toggles the menu, END unloads");

    while (!rr::HookTeardownComplete()) {
        Sleep(50);
    }
    // Quiescence before unmapping: every hook body has returned, plus a drain
    // window for a thread still on its way out of this module's code.
    while (!rr::HookQuiescent()) {
        Sleep(10);
    }
    Sleep(400);

    if (rr::SaveSettings(g_settings_path, error)) {
        Log("[exit] settings written");
    } else {
        Log("[exit] " + error);
    }
    Log("--- robrun internal unloaded");

    g_process.Detach();
    FreeLibraryAndExitThread(g_module, 0);
    return 0;
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, &Worker, module, 0, nullptr);
        if (thread == nullptr) {
            return FALSE;
        }
        CloseHandle(thread);
    }
    return TRUE;
}
