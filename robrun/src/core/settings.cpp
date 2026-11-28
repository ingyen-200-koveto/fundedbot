#include "core/settings.hpp"

#include <algorithm>
#include <cstring>

#include "core/json_lite.hpp"

namespace rr {
namespace {

Settings g_settings;

void WriteColor(json::Writer& w, const std::string& prefix, const float (&c)[4]) {
    w.Num(prefix + ".r", c[0]);
    w.Num(prefix + ".g", c[1]);
    w.Num(prefix + ".b", c[2]);
    w.Num(prefix + ".a", c[3]);
}

void ReadColor(const json::Object& o, const std::string& prefix, float (&c)[4]) {
    c[0] = static_cast<float>(json::GetNum(o, prefix + ".r", c[0]));
    c[1] = static_cast<float>(json::GetNum(o, prefix + ".g", c[1]));
    c[2] = static_cast<float>(json::GetNum(o, prefix + ".b", c[2]));
    c[3] = static_cast<float>(json::GetNum(o, prefix + ".a", c[3]));
    for (float& v : c) {
        v = std::clamp(v, 0.0f, 1.0f);
    }
}

}  // namespace

Settings& Config() { return g_settings; }

bool SaveSettings(const std::string& path, std::string& error) {
    const Settings& s = g_settings;
    json::Writer w;

    w.Bool("esp.enabled", s.esp.enabled);
    w.Bool("esp.box", s.esp.box);
    w.Bool("esp.snapline", s.esp.snapline);
    w.Bool("esp.health_bar", s.esp.health_bar);
    w.Bool("esp.name", s.esp.name);
    w.Bool("esp.distance", s.esp.distance);
    w.Bool("esp.team_check", s.esp.team_check);
    w.Bool("esp.dead_players", s.esp.dead_players);
    w.Num("esp.max_distance", s.esp.max_distance);
    w.Num("esp.box_ratio", s.esp.box_ratio);
    w.Num("esp.line_thickness", s.esp.line_thickness);
    WriteColor(w, "esp.enemy", s.esp.enemy_color);
    WriteColor(w, "esp.team", s.esp.team_color);
    WriteColor(w, "esp.text", s.esp.text_color);

    w.Bool("aim.enabled", s.aim.enabled);
    w.Int("aim.key", s.aim.key);
    w.Int("aim.fov_mode", s.aim.fov_mode);
    w.Num("aim.fov_pixels", s.aim.fov_pixels);
    w.Num("aim.fov_degrees", s.aim.fov_degrees);
    w.Num("aim.smoothing", s.aim.smoothing);
    w.Num("aim.pixels_per_count", s.aim.pixels_per_count);
    w.Num("aim.counts_per_degree", s.aim.counts_per_degree);
    w.Bool("aim.invert_pitch", s.aim.invert_pitch);
    w.Bool("aim.target_head", s.aim.target_head);
    w.Bool("aim.team_check", s.aim.team_check);
    w.Bool("aim.dead_check", s.aim.dead_check);
    w.Bool("aim.sticky_target", s.aim.sticky_target);
    w.Num("aim.max_distance", s.aim.max_distance);
    w.Bool("aim.draw_fov", s.aim.draw_fov);
    w.Int("aim.max_counts_per_frame", s.aim.max_counts_per_frame);

    w.Bool("move.noclip", s.move.noclip);
    w.Int("move.mode", s.move.mode);
    w.Bool("move.zero_gravity", s.move.zero_gravity);
    w.Num("move.speed", s.move.speed);
    w.Int("move.key_forward", s.move.key_forward);
    w.Int("move.key_back", s.move.key_back);
    w.Int("move.key_left", s.move.key_left);
    w.Int("move.key_right", s.move.key_right);
    w.Int("move.key_up", s.move.key_up);
    w.Int("move.key_down", s.move.key_down);

    w.Bool("loot.esp", s.loot.esp);
    w.Bool("loot.names", s.loot.names);
    w.Bool("loot.instant", s.loot.instant);
    w.Bool("loot.range_override", s.loot.range_override);
    w.Num("loot.range", s.loot.range);
    w.Num("loot.max_distance", s.loot.max_distance);
    WriteColor(w, "loot.color", s.loot.color);

    w.Bool("cam.freecam.enabled", s.camera.freecam.enabled);
    w.Int("cam.freecam.key", s.camera.freecam.key);
    w.Num("cam.freecam.speed", s.camera.freecam.speed);
    w.Num("cam.freecam.boost", s.camera.freecam.boost_multiplier);
    w.Int("cam.freecam.key_forward", s.camera.freecam.key_forward);
    w.Int("cam.freecam.key_back", s.camera.freecam.key_back);
    w.Int("cam.freecam.key_left", s.camera.freecam.key_left);
    w.Int("cam.freecam.key_right", s.camera.freecam.key_right);
    w.Int("cam.freecam.key_up", s.camera.freecam.key_up);
    w.Int("cam.freecam.key_down", s.camera.freecam.key_down);
    w.Int("cam.freecam.key_boost", s.camera.freecam.key_boost);

    w.Int("cam.sky.mode", s.camera.sky.mode);
    w.Num("cam.sky.brightness", s.camera.sky.brightness);
    w.Num("cam.sky.rotation", s.camera.sky.rotation);
    w.Bool("cam.sky.sun_enabled", s.camera.sky.sun_enabled);
    WriteColor(w, "cam.sky.color", s.camera.sky.color);
    WriteColor(w, "cam.sky.horizon", s.camera.sky.horizon);

    w.Int("cam.fog.mode", s.camera.fog.mode);
    w.Num("cam.fog.density", s.camera.fog.density);
    w.Num("cam.fog.start_distance", s.camera.fog.start_distance);
    w.Num("cam.fog.opacity", s.camera.fog.opacity);
    WriteColor(w, "cam.fog.color", s.camera.fog.color);

    w.Int("misc.menu_key", s.misc.menu_key);
    w.Int("misc.panic_key", s.misc.panic_key);
    w.Int("misc.max_entities", s.misc.max_entities);
    w.Int("misc.up_axis", s.misc.up_axis);
    w.Int("misc.matrix_layout", s.misc.matrix_layout);
    w.Num("misc.model_height", s.misc.model_height);
    w.Num("misc.coord_limit", s.misc.coord_limit);
    w.Bool("misc.writable", s.misc.writable);
    w.Bool("misc.show_status", s.misc.show_status);
    w.Bool("misc.draw_crosshair", s.misc.draw_crosshair);
    w.Bool("misc.draw_watermark", s.misc.draw_watermark);
    w.Str("misc.process", s.misc.process);

    return json::WriteFile(path, w.Finish(), error);
}

bool LoadSettings(const std::string& path, std::string& error) {
    std::string text;
    if (!json::ReadFile(path, text, error)) {
        return false;
    }
    const auto parsed = json::Parse(text);
    if (!parsed.has_value()) {
        error = "settings file is not a flat JSON object: " + path;
        return false;
    }
    const json::Object& o = *parsed;
    Settings& s = g_settings;

    s.esp.enabled = json::GetBool(o, "esp.enabled", s.esp.enabled);
    s.esp.box = json::GetBool(o, "esp.box", s.esp.box);
    s.esp.snapline = json::GetBool(o, "esp.snapline", s.esp.snapline);
    s.esp.health_bar = json::GetBool(o, "esp.health_bar", s.esp.health_bar);
    s.esp.name = json::GetBool(o, "esp.name", s.esp.name);
    s.esp.distance = json::GetBool(o, "esp.distance", s.esp.distance);
    s.esp.team_check = json::GetBool(o, "esp.team_check", s.esp.team_check);
    s.esp.dead_players = json::GetBool(o, "esp.dead_players", s.esp.dead_players);
    s.esp.max_distance = static_cast<float>(json::GetNum(o, "esp.max_distance", s.esp.max_distance));
    s.esp.box_ratio = static_cast<float>(json::GetNum(o, "esp.box_ratio", s.esp.box_ratio));
    s.esp.line_thickness =
        static_cast<float>(json::GetNum(o, "esp.line_thickness", s.esp.line_thickness));
    ReadColor(o, "esp.enemy", s.esp.enemy_color);
    ReadColor(o, "esp.team", s.esp.team_color);
    ReadColor(o, "esp.text", s.esp.text_color);

    s.aim.enabled = json::GetBool(o, "aim.enabled", s.aim.enabled);
    s.aim.key = static_cast<int>(json::GetInt(o, "aim.key", s.aim.key));
    s.aim.fov_mode = static_cast<int>(json::GetInt(o, "aim.fov_mode", s.aim.fov_mode));
    s.aim.fov_pixels = static_cast<float>(json::GetNum(o, "aim.fov_pixels", s.aim.fov_pixels));
    s.aim.fov_degrees = static_cast<float>(json::GetNum(o, "aim.fov_degrees", s.aim.fov_degrees));
    s.aim.smoothing = static_cast<float>(json::GetNum(o, "aim.smoothing", s.aim.smoothing));
    s.aim.pixels_per_count =
        static_cast<float>(json::GetNum(o, "aim.pixels_per_count", s.aim.pixels_per_count));
    s.aim.counts_per_degree =
        static_cast<float>(json::GetNum(o, "aim.counts_per_degree", s.aim.counts_per_degree));
    s.aim.invert_pitch = json::GetBool(o, "aim.invert_pitch", s.aim.invert_pitch);
    s.aim.target_head = json::GetBool(o, "aim.target_head", s.aim.target_head);
    s.aim.team_check = json::GetBool(o, "aim.team_check", s.aim.team_check);
    s.aim.dead_check = json::GetBool(o, "aim.dead_check", s.aim.dead_check);
    s.aim.sticky_target = json::GetBool(o, "aim.sticky_target", s.aim.sticky_target);
    s.aim.max_distance = static_cast<float>(json::GetNum(o, "aim.max_distance", s.aim.max_distance));
    s.aim.draw_fov = json::GetBool(o, "aim.draw_fov", s.aim.draw_fov);
    s.aim.max_counts_per_frame =
        static_cast<int>(json::GetInt(o, "aim.max_counts_per_frame", s.aim.max_counts_per_frame));

    s.move.noclip = json::GetBool(o, "move.noclip", s.move.noclip);
    s.move.mode = static_cast<int>(json::GetInt(o, "move.mode", s.move.mode));
    s.move.zero_gravity = json::GetBool(o, "move.zero_gravity", s.move.zero_gravity);
    s.move.speed = static_cast<float>(json::GetNum(o, "move.speed", s.move.speed));
    s.move.key_forward = static_cast<int>(json::GetInt(o, "move.key_forward", s.move.key_forward));
    s.move.key_back = static_cast<int>(json::GetInt(o, "move.key_back", s.move.key_back));
    s.move.key_left = static_cast<int>(json::GetInt(o, "move.key_left", s.move.key_left));
    s.move.key_right = static_cast<int>(json::GetInt(o, "move.key_right", s.move.key_right));
    s.move.key_up = static_cast<int>(json::GetInt(o, "move.key_up", s.move.key_up));
    s.move.key_down = static_cast<int>(json::GetInt(o, "move.key_down", s.move.key_down));

    s.loot.esp = json::GetBool(o, "loot.esp", s.loot.esp);
    s.loot.names = json::GetBool(o, "loot.names", s.loot.names);
    s.loot.instant = json::GetBool(o, "loot.instant", s.loot.instant);
    s.loot.range_override = json::GetBool(o, "loot.range_override", s.loot.range_override);
    s.loot.range = static_cast<float>(json::GetNum(o, "loot.range", s.loot.range));
    s.loot.max_distance =
        static_cast<float>(json::GetNum(o, "loot.max_distance", s.loot.max_distance));
    ReadColor(o, "loot.color", s.loot.color);

    s.camera.freecam.enabled = json::GetBool(o, "cam.freecam.enabled", s.camera.freecam.enabled);
    s.camera.freecam.key =
        static_cast<int>(json::GetInt(o, "cam.freecam.key", s.camera.freecam.key));
    s.camera.freecam.speed =
        static_cast<float>(json::GetNum(o, "cam.freecam.speed", s.camera.freecam.speed));
    s.camera.freecam.boost_multiplier =
        static_cast<float>(json::GetNum(o, "cam.freecam.boost", s.camera.freecam.boost_multiplier));
    s.camera.freecam.key_forward =
        static_cast<int>(json::GetInt(o, "cam.freecam.key_forward", s.camera.freecam.key_forward));
    s.camera.freecam.key_back =
        static_cast<int>(json::GetInt(o, "cam.freecam.key_back", s.camera.freecam.key_back));
    s.camera.freecam.key_left =
        static_cast<int>(json::GetInt(o, "cam.freecam.key_left", s.camera.freecam.key_left));
    s.camera.freecam.key_right =
        static_cast<int>(json::GetInt(o, "cam.freecam.key_right", s.camera.freecam.key_right));
    s.camera.freecam.key_up =
        static_cast<int>(json::GetInt(o, "cam.freecam.key_up", s.camera.freecam.key_up));
    s.camera.freecam.key_down =
        static_cast<int>(json::GetInt(o, "cam.freecam.key_down", s.camera.freecam.key_down));
    s.camera.freecam.key_boost =
        static_cast<int>(json::GetInt(o, "cam.freecam.key_boost", s.camera.freecam.key_boost));

    s.camera.sky.mode =
        static_cast<int>(json::GetInt(o, "cam.sky.mode", s.camera.sky.mode));
    s.camera.sky.brightness =
        static_cast<float>(json::GetNum(o, "cam.sky.brightness", s.camera.sky.brightness));
    s.camera.sky.rotation =
        static_cast<float>(json::GetNum(o, "cam.sky.rotation", s.camera.sky.rotation));
    s.camera.sky.sun_enabled =
        json::GetBool(o, "cam.sky.sun_enabled", s.camera.sky.sun_enabled);
    ReadColor(o, "cam.sky.color", s.camera.sky.color);
    ReadColor(o, "cam.sky.horizon", s.camera.sky.horizon);

    s.camera.fog.mode =
        static_cast<int>(json::GetInt(o, "cam.fog.mode", s.camera.fog.mode));
    s.camera.fog.density =
        static_cast<float>(json::GetNum(o, "cam.fog.density", s.camera.fog.density));
    s.camera.fog.start_distance =
        static_cast<float>(json::GetNum(o, "cam.fog.start_distance", s.camera.fog.start_distance));
    s.camera.fog.opacity =
        static_cast<float>(json::GetNum(o, "cam.fog.opacity", s.camera.fog.opacity));
    ReadColor(o, "cam.fog.color", s.camera.fog.color);

    s.misc.menu_key = static_cast<int>(json::GetInt(o, "misc.menu_key", s.misc.menu_key));
    s.misc.panic_key = static_cast<int>(json::GetInt(o, "misc.panic_key", s.misc.panic_key));
    s.misc.max_entities =
        static_cast<int>(json::GetInt(o, "misc.max_entities", s.misc.max_entities));
    s.misc.up_axis = static_cast<int>(json::GetInt(o, "misc.up_axis", s.misc.up_axis));
    s.misc.matrix_layout =
        static_cast<int>(json::GetInt(o, "misc.matrix_layout", s.misc.matrix_layout));
    s.misc.model_height =
        static_cast<float>(json::GetNum(o, "misc.model_height", s.misc.model_height));
    s.misc.coord_limit = static_cast<float>(json::GetNum(o, "misc.coord_limit", s.misc.coord_limit));
    s.misc.writable = json::GetBool(o, "misc.writable", s.misc.writable);
    s.misc.show_status = json::GetBool(o, "misc.show_status", s.misc.show_status);
    s.misc.draw_crosshair = json::GetBool(o, "misc.draw_crosshair", s.misc.draw_crosshair);
    s.misc.draw_watermark = json::GetBool(o, "misc.draw_watermark", s.misc.draw_watermark);

    const std::string process = json::GetStr(o, "misc.process", s.misc.process);
    std::memset(s.misc.process, 0, sizeof(s.misc.process));
    const std::size_t copy = std::min(process.size(), sizeof(s.misc.process) - 1);
    std::memcpy(s.misc.process, process.data(), copy);

    s.misc.max_entities = std::clamp(s.misc.max_entities, 1, 65536);
    s.misc.up_axis = std::clamp(s.misc.up_axis, 0, 1);
    s.misc.matrix_layout = std::clamp(s.misc.matrix_layout, 0, 1);
    s.aim.smoothing = std::clamp(s.aim.smoothing, 1.0f, 200.0f);
    s.aim.max_counts_per_frame = std::clamp(s.aim.max_counts_per_frame, 1, 4000);
    s.esp.box_ratio = std::clamp(s.esp.box_ratio, 0.05f, 2.0f);
    s.camera.sky.mode = std::clamp(s.camera.sky.mode, 0, 2);
    s.camera.fog.mode = std::clamp(s.camera.fog.mode, 0, 2);
    if (!(s.misc.coord_limit > 0.0f)) {
        s.misc.coord_limit = 1.0e7f;
    }
    return true;
}

}  // namespace rr
