#pragma once

#include <cstdint>
#include <string>

namespace rr {

enum class FovMode : int { ScreenPixels = 0, AngularDegrees = 1 };
enum class NoclipMode : int { MoveModeWrite = 0, PositionFly = 1 };
enum class SkyMode : int { Original = 0, NoSky = 1, Custom = 2 };
enum class FogMode : int { Original = 0, NoFog = 1, Custom = 2 };

struct EspSettings {
    bool enabled = false;
    bool box = true;
    bool corner_boxes = false;
    bool snapline = false;
    bool health_bar = true;
    int health_bar_side = 0;        // 0=right 1=left 2=top 3=bottom
    bool name = true;
    bool distance = true;
    bool team_check = true;
    bool dead_players = false;
    bool knocked_label = true;
    bool skeleton = false;
    bool text_outline = true;
    float text_size = 12.0f;        // 9–18 px
    float max_distance = 300.0f;
    float name_distance = 500.0f;
    float weapon_distance = 150.0f;
    float vehicle_range = 300.0f;
    float box_ratio = 0.45f;
    float line_thickness = 1.5f;
    int role_filter = 0x0F;         // bitmask: 1=police 2=criminal 4=civilian 8=other
    bool low_health_warning = false;
    float low_health_threshold = 25.0f;
    float enemy_color[4] = {0.95f, 0.26f, 0.26f, 1.0f};
    float team_color[4] = {0.32f, 0.70f, 1.00f, 1.0f};
    float text_color[4] = {0.95f, 0.95f, 0.95f, 1.0f};
    float knocked_color[4] = {0.95f, 0.70f, 0.20f, 1.0f};
    float vehicle_color[4] = {0.40f, 0.90f, 0.40f, 1.0f};
};

struct AimSettings {
    bool enabled = false;
    int key = 0x02;
    int fov_mode = static_cast<int>(FovMode::ScreenPixels);
    float fov_pixels = 180.0f;
    float fov_degrees = 8.0f;
    float smoothing = 6.0f;         // 1=snap, 2–20 progressively softens
    float pixels_per_count = 1.0f;
    float counts_per_degree = 1.0f;
    bool invert_pitch = false;
    bool target_head = true;
    bool team_check = true;
    bool dead_check = true;
    bool skip_knocked = false;
    bool sticky_target = true;
    float max_distance = 300.0f;
    bool draw_fov = true;
    int max_counts_per_frame = 120;
};

struct MovementSettings {
    bool noclip = false;
    int mode = static_cast<int>(NoclipMode::MoveModeWrite);
    bool zero_gravity = false;
    float speed = 6.0f;
    int key_forward = 0x57;
    int key_back = 0x53;
    int key_left = 0x41;
    int key_right = 0x44;
    int key_up = 0x20;
    int key_down = 0x11;
};

struct LootSettings {
    bool esp = true;
    bool names = true;
    bool instant = false;
    bool range_override = false;
    float range = 1000.0f;
    float max_distance = 200.0f;
    float color[4] = {1.00f, 0.84f, 0.22f, 1.0f};
    bool fast_reveal = false;
    float reveal_speed = 5.0f;      // 1–20x scan speed
    bool fence_cash_esp = true;
    float min_loot_value = 0.0f;    // 0 = no filter
    bool hide_unpriced = false;
    float fence_cash_color[4] = {0.40f, 1.00f, 0.40f, 1.0f};
};

struct FreecamSettings {
    bool enabled = false;
    int key = 0x78;
    float speed = 8.0f;
    float boost_multiplier = 4.0f;
    int key_forward = 0x57;
    int key_back = 0x53;
    int key_left = 0x41;
    int key_right = 0x44;
    int key_up = 0x20;
    int key_down = 0x11;
    int key_boost = 0x10;
};

struct SkySettings {
    int mode = static_cast<int>(SkyMode::Original);
    float color[4] = {0.53f, 0.81f, 0.98f, 1.0f};
    float horizon[4] = {0.70f, 0.90f, 1.00f, 1.0f};
    float brightness = 1.0f;
    float rotation = 0.0f;
    bool sun_enabled = true;
};

struct FogSettings {
    int mode = static_cast<int>(FogMode::Original);
    float density = 0.01f;
    float start_distance = 100.0f;
    float opacity = 1.0f;
    float color[4] = {0.80f, 0.85f, 0.90f, 1.0f};
};

struct CameraSettings {
    FreecamSettings freecam;
    SkySettings sky;
    FogSettings fog;
};

struct MiscSettings {
    int menu_key = 0x2D;
    int panic_key = 0x23;
    int max_entities = 1024;
    int up_axis = 0;
    int matrix_layout = 0;
    float model_height = 1.8f;
    float coord_limit = 1.0e7f;
    bool writable = false;
    bool show_status = true;
    bool draw_crosshair = false;
    bool draw_watermark = true;
    int overlay_fps = 125;          // 30–240
    bool perf_hud = false;
    bool radar_enabled = false;
    float radar_scale = 1.0f;       // 0.5–1.5
    bool mobile_enabled = false;
    int mobile_port = 7272;
    char process[64] = "RobRun.exe";
};

struct Settings {
    EspSettings esp;
    AimSettings aim;
    MovementSettings move;
    LootSettings loot;
    CameraSettings camera;
    MiscSettings misc;
};

Settings& Config();

bool LoadSettings(const std::string& path, std::string& error);
bool SaveSettings(const std::string& path, std::string& error);

}  // namespace rr
