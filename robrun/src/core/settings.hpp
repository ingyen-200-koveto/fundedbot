#pragma once

// Runtime settings. Nothing here is build-dependent; anything that is lives in
// core/offsets.hpp. Virtual-key codes are stored as plain ints so this header
// stays free of <Windows.h> and can be unit-built on any host.

#include <cstdint>
#include <string>

namespace rr {

enum class FovMode : int { ScreenPixels = 0, AngularDegrees = 1 };
enum class NoclipMode : int { MoveModeWrite = 0, PositionFly = 1 };

struct EspSettings {
    bool enabled = false;
    bool box = true;
    bool snapline = false;
    bool health_bar = true;
    bool name = true;
    bool distance = true;
    bool team_check = true;
    bool dead_players = false;
    float max_distance = 300.0f;   // world units, uncalibrated
    float box_ratio = 0.45f;       // width / height
    float line_thickness = 1.5f;
    float enemy_color[4] = {0.95f, 0.26f, 0.26f, 1.0f};
    float team_color[4] = {0.32f, 0.70f, 1.00f, 1.0f};
    float text_color[4] = {0.95f, 0.95f, 0.95f, 1.0f};
};

struct AimSettings {
    bool enabled = false;
    int key = 0x02;                 // VK_RBUTTON
    int fov_mode = static_cast<int>(FovMode::ScreenPixels);
    float fov_pixels = 180.0f;
    float fov_degrees = 8.0f;
    float smoothing = 6.0f;         // 1.0 = snap, higher = slower
    float pixels_per_count = 1.0f;  // uncalibrated: screen-space mode scale
    float counts_per_degree = 1.0f; // uncalibrated: angular mode scale
    bool invert_pitch = false;      // pitch sign convention is build-dependent
    bool target_head = true;
    bool team_check = true;
    bool dead_check = true;
    bool sticky_target = true;
    float max_distance = 300.0f;
    bool draw_fov = true;
    int max_counts_per_frame = 120; // clamp so a bad scale cannot whip the view
};

struct MovementSettings {
    bool noclip = false;
    int mode = static_cast<int>(NoclipMode::MoveModeWrite);
    bool zero_gravity = false;
    float speed = 6.0f;             // world units per frame in PositionFly
    int key_forward = 0x57;         // W
    int key_back = 0x53;            // S
    int key_left = 0x41;            // A
    int key_right = 0x44;           // D
    int key_up = 0x20;              // VK_SPACE
    int key_down = 0x11;            // VK_CONTROL
};

struct LootSettings {
    bool esp = true;
    bool names = true;
    bool instant = false;
    bool range_override = false;
    float range = 1000.0f;
    float max_distance = 200.0f;
    float color[4] = {1.00f, 0.84f, 0.22f, 1.0f};
};

struct MiscSettings {
    int menu_key = 0x2D;            // VK_INSERT
    int panic_key = 0x23;           // VK_END
    int max_entities = 1024;        // our own loop bound, not a game value
    int up_axis = 0;                // 0 = Z up, 1 = Y up
    int matrix_layout = 0;          // 0 = row major, 1 = column major
    float model_height = 1.8f;      // derived head offset, uncalibrated
    float coord_limit = 1.0e7f;     // plausibility bound on any read position
    bool writable = false;          // open the handle with write access
    bool show_status = true;
    bool draw_crosshair = false;
    bool draw_watermark = true;
    char process[64] = "RobRun.exe";   // assumption, confirm in System Informer
};

struct Settings {
    EspSettings esp;
    AimSettings aim;
    MovementSettings move;
    LootSettings loot;
    MiscSettings misc;
};

Settings& Config();

bool LoadSettings(const std::string& path, std::string& error);
bool SaveSettings(const std::string& path, std::string& error);

}  // namespace rr
