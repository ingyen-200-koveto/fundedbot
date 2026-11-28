#include "core/settings.hpp"

#include <algorithm>

#include "core/json_lite.hpp"

namespace rr {

static Settings g_config;

Settings& Config() { return g_config; }

// ---- tiny helpers ----------------------------------------------------------

static void WriteColor(json::Writer& w, const std::string& key, const float c[4]) {
    w.Num(key + ".r", c[0]);
    w.Num(key + ".g", c[1]);
    w.Num(key + ".b", c[2]);
    w.Num(key + ".a", c[3]);
}

static void ReadColor(const json::Object& o, const std::string& key, float c[4]) {
    c[0] = static_cast<float>(json::GetNum(o, key + ".r", c[0]));
    c[1] = static_cast<float>(json::GetNum(o, key + ".g", c[1]));
    c[2] = static_cast<float>(json::GetNum(o, key + ".b", c[2]));
    c[3] = static_cast<float>(json::GetNum(o, key + ".a", c[3]));
}

static bool ReadBool(const json::Object& o, const std::string& key, bool def) {
    return json::GetBool(o, key, def);
}
static int ReadInt(const json::Object& o, const std::string& key, int def) {
    return static_cast<int>(json::GetInt(o, key, def));
}
static float ReadFloat(const json::Object& o, const std::string& key, float def) {
    return static_cast<float>(json::GetNum(o, key, def));
}

// ---- serialise -------------------------------------------------------------

static std::string Serialise(const Settings& s) {
    json::Writer w;

    // --- esp ---
    w.Bool("esp.enabled", s.esp.enabled);
    w.Bool("esp.box", s.esp.box);
    w.Bool("esp.corner_boxes", s.esp.corner_boxes);
    w.Bool("esp.snapline", s.esp.snapline);
    w.Bool("esp.health_bar", s.esp.health_bar);
    w.Int("esp.health_bar_side", s.esp.health_bar_side);
    w.Bool("esp.name", s.esp.name);
    w.Bool("esp.distance", s.esp.distance);
    w.Bool("esp.team_check", s.esp.team_check);
    w.Bool("esp.dead_players", s.esp.dead_players);
    w.Bool("esp.knocked_label", s.esp.knocked_label);
    w.Bool("esp.skeleton", s.esp.skeleton);
    w.Bool("esp.text_outline", s.esp.text_outline);
    w.Num("esp.text_size", s.esp.text_size);
    w.Num("esp.max_distance", s.esp.max_distance);
    w.Num("esp.name_distance", s.esp.name_distance);
    w.Num("esp.weapon_distance", s.esp.weapon_distance);
    w.Num("esp.vehicle_range", s.esp.vehicle_range);
    w.Num("esp.box_ratio", s.esp.box_ratio);
    w.Num("esp.line_thickness", s.esp.line_thickness);
    w.Int("esp.role_filter", s.esp.role_filter);
    w.Bool("esp.low_health_warning", s.esp.low_health_warning);
    w.Num("esp.low_health_threshold", s.esp.low_health_threshold);
    WriteColor(w, "esp.enemy_color", s.esp.enemy_color);
    WriteColor(w, "esp.team_color", s.esp.team_color);
    WriteColor(w, "esp.text_color", s.esp.text_color);
    WriteColor(w, "esp.knocked_color", s.esp.knocked_color);
    WriteColor(w, "esp.vehicle_color", s.esp.vehicle_color);

    // --- aim ---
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
    w.Bool("aim.skip_knocked", s.aim.skip_knocked);
    w.Bool("aim.sticky_target", s.aim.sticky_target);
    w.Num("aim.max_distance", s.aim.max_distance);
    w.Bool("aim.draw_fov", s.aim.draw_fov);
    w.Int("aim.max_counts_per_frame", s.aim.max_counts_per_frame);

    // --- move ---
    w.Bool("move.noclip", s.move.noclip);
    w.Int("move.mode", s.move.mode);
    w.Bool("move.zero_gravity", s.move.zero_gravity);
    w.Num("move.speed", s.move.speed);

    // --- loot ---
    w.Bool("loot.esp", s.loot.esp);
    w.Bool("loot.names", s.loot.names);
    w.Bool("loot.instant", s.loot.instant);
    w.Bool("loot.range_override", s.loot.range_override);
    w.Num("loot.range", s.loot.range);
    w.Num("loot.max_distance", s.loot.max_distance);
    w.Bool("loot.fast_reveal", s.loot.fast_reveal);
    w.Num("loot.reveal_speed", s.loot.reveal_speed);
    w.Bool("loot.fence_cash_esp", s.loot.fence_cash_esp);
    w.Num("loot.min_loot_value", s.loot.min_loot_value);
    w.Bool("loot.hide_unpriced", s.loot.hide_unpriced);
    WriteColor(w, "loot.color", s.loot.color);
    WriteColor(w, "loot.fence_cash_color", s.loot.fence_cash_color);

    // --- camera ---
    w.Bool("cam.freecam.enabled", s.camera.freecam.enabled);
    w.Int("cam.freecam.key", s.camera.freecam.key);
    w.Num("cam.freecam.speed", s.camera.freecam.speed);
    w.Num("cam.freecam.boost_multiplier", s.camera.freecam.boost_multiplier);

    w.Int("cam.sky.mode", s.camera.sky.mode);
    WriteColor(w, "cam.sky.color", s.camera.sky.color);
    WriteColor(w, "cam.sky.horizon", s.camera.sky.horizon);
    w.Num("cam.sky.brightness", s.camera.sky.brightness);
    w.Num("cam.sky.rotation", s.camera.sky.rotation);
    w.Bool("cam.sky.sun_enabled", s.camera.sky.sun_enabled);

    w.Int("cam.fog.mode", s.camera.fog.mode);
    w.Num("cam.fog.density", s.camera.fog.density);
    w.Num("cam.fog.start_distance", s.camera.fog.start_distance);
    w.Num("cam.fog.opacity", s.camera.fog.opacity);
    WriteColor(w, "cam.fog.color", s.camera.fog.color);

    // --- misc ---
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
    w.Int("misc.overlay_fps", s.misc.overlay_fps);
    w.Bool("misc.perf_hud", s.misc.perf_hud);
    w.Bool("misc.radar_enabled", s.misc.radar_enabled);
    w.Num("misc.radar_scale", s.misc.radar_scale);
    w.Bool("misc.mobile_enabled", s.misc.mobile_enabled);
    w.Int("misc.mobile_port", s.misc.mobile_port);
    w.Str("misc.process", s.misc.process);

    return w.Finish();
}

// ---- deserialise -----------------------------------------------------------

static void Deserialise(const json::Object& o, Settings& s) {
    s.esp.enabled = ReadBool(o, "esp.enabled", s.esp.enabled);
    s.esp.box = ReadBool(o, "esp.box", s.esp.box);
    s.esp.corner_boxes = ReadBool(o, "esp.corner_boxes", s.esp.corner_boxes);
    s.esp.snapline = ReadBool(o, "esp.snapline", s.esp.snapline);
    s.esp.health_bar = ReadBool(o, "esp.health_bar", s.esp.health_bar);
    s.esp.health_bar_side = ReadInt(o, "esp.health_bar_side", s.esp.health_bar_side);
    s.esp.name = ReadBool(o, "esp.name", s.esp.name);
    s.esp.distance = ReadBool(o, "esp.distance", s.esp.distance);
    s.esp.team_check = ReadBool(o, "esp.team_check", s.esp.team_check);
    s.esp.dead_players = ReadBool(o, "esp.dead_players", s.esp.dead_players);
    s.esp.knocked_label = ReadBool(o, "esp.knocked_label", s.esp.knocked_label);
    s.esp.skeleton = ReadBool(o, "esp.skeleton", s.esp.skeleton);
    s.esp.text_outline = ReadBool(o, "esp.text_outline", s.esp.text_outline);
    s.esp.text_size = ReadFloat(o, "esp.text_size", s.esp.text_size);
    s.esp.max_distance = ReadFloat(o, "esp.max_distance", s.esp.max_distance);
    s.esp.name_distance = ReadFloat(o, "esp.name_distance", s.esp.name_distance);
    s.esp.weapon_distance = ReadFloat(o, "esp.weapon_distance", s.esp.weapon_distance);
    s.esp.vehicle_range = ReadFloat(o, "esp.vehicle_range", s.esp.vehicle_range);
    s.esp.box_ratio = ReadFloat(o, "esp.box_ratio", s.esp.box_ratio);
    s.esp.line_thickness = ReadFloat(o, "esp.line_thickness", s.esp.line_thickness);
    s.esp.role_filter = ReadInt(o, "esp.role_filter", s.esp.role_filter);
    s.esp.low_health_warning = ReadBool(o, "esp.low_health_warning", s.esp.low_health_warning);
    s.esp.low_health_threshold = ReadFloat(o, "esp.low_health_threshold", s.esp.low_health_threshold);
    ReadColor(o, "esp.enemy_color", s.esp.enemy_color);
    ReadColor(o, "esp.team_color", s.esp.team_color);
    ReadColor(o, "esp.text_color", s.esp.text_color);
    ReadColor(o, "esp.knocked_color", s.esp.knocked_color);
    ReadColor(o, "esp.vehicle_color", s.esp.vehicle_color);

    s.aim.enabled = ReadBool(o, "aim.enabled", s.aim.enabled);
    s.aim.key = ReadInt(o, "aim.key", s.aim.key);
    s.aim.fov_mode = ReadInt(o, "aim.fov_mode", s.aim.fov_mode);
    s.aim.fov_pixels = ReadFloat(o, "aim.fov_pixels", s.aim.fov_pixels);
    s.aim.fov_degrees = ReadFloat(o, "aim.fov_degrees", s.aim.fov_degrees);
    s.aim.smoothing = ReadFloat(o, "aim.smoothing", s.aim.smoothing);
    s.aim.pixels_per_count = ReadFloat(o, "aim.pixels_per_count", s.aim.pixels_per_count);
    s.aim.counts_per_degree = ReadFloat(o, "aim.counts_per_degree", s.aim.counts_per_degree);
    s.aim.invert_pitch = ReadBool(o, "aim.invert_pitch", s.aim.invert_pitch);
    s.aim.target_head = ReadBool(o, "aim.target_head", s.aim.target_head);
    s.aim.team_check = ReadBool(o, "aim.team_check", s.aim.team_check);
    s.aim.dead_check = ReadBool(o, "aim.dead_check", s.aim.dead_check);
    s.aim.skip_knocked = ReadBool(o, "aim.skip_knocked", s.aim.skip_knocked);
    s.aim.sticky_target = ReadBool(o, "aim.sticky_target", s.aim.sticky_target);
    s.aim.max_distance = ReadFloat(o, "aim.max_distance", s.aim.max_distance);
    s.aim.draw_fov = ReadBool(o, "aim.draw_fov", s.aim.draw_fov);
    s.aim.max_counts_per_frame = ReadInt(o, "aim.max_counts_per_frame", s.aim.max_counts_per_frame);

    s.move.noclip = ReadBool(o, "move.noclip", s.move.noclip);
    s.move.mode = ReadInt(o, "move.mode", s.move.mode);
    s.move.zero_gravity = ReadBool(o, "move.zero_gravity", s.move.zero_gravity);
    s.move.speed = ReadFloat(o, "move.speed", s.move.speed);

    s.loot.esp = ReadBool(o, "loot.esp", s.loot.esp);
    s.loot.names = ReadBool(o, "loot.names", s.loot.names);
    s.loot.instant = ReadBool(o, "loot.instant", s.loot.instant);
    s.loot.range_override = ReadBool(o, "loot.range_override", s.loot.range_override);
    s.loot.range = ReadFloat(o, "loot.range", s.loot.range);
    s.loot.max_distance = ReadFloat(o, "loot.max_distance", s.loot.max_distance);
    s.loot.fast_reveal = ReadBool(o, "loot.fast_reveal", s.loot.fast_reveal);
    s.loot.reveal_speed = ReadFloat(o, "loot.reveal_speed", s.loot.reveal_speed);
    s.loot.fence_cash_esp = ReadBool(o, "loot.fence_cash_esp", s.loot.fence_cash_esp);
    s.loot.min_loot_value = ReadFloat(o, "loot.min_loot_value", s.loot.min_loot_value);
    s.loot.hide_unpriced = ReadBool(o, "loot.hide_unpriced", s.loot.hide_unpriced);
    ReadColor(o, "loot.color", s.loot.color);
    ReadColor(o, "loot.fence_cash_color", s.loot.fence_cash_color);

    s.camera.freecam.enabled = ReadBool(o, "cam.freecam.enabled", s.camera.freecam.enabled);
    s.camera.freecam.key = ReadInt(o, "cam.freecam.key", s.camera.freecam.key);
    s.camera.freecam.speed = ReadFloat(o, "cam.freecam.speed", s.camera.freecam.speed);
    s.camera.freecam.boost_multiplier =
        ReadFloat(o, "cam.freecam.boost_multiplier", s.camera.freecam.boost_multiplier);

    s.camera.sky.mode = ReadInt(o, "cam.sky.mode", s.camera.sky.mode);
    ReadColor(o, "cam.sky.color", s.camera.sky.color);
    ReadColor(o, "cam.sky.horizon", s.camera.sky.horizon);
    s.camera.sky.brightness = ReadFloat(o, "cam.sky.brightness", s.camera.sky.brightness);
    s.camera.sky.rotation = ReadFloat(o, "cam.sky.rotation", s.camera.sky.rotation);
    s.camera.sky.sun_enabled = ReadBool(o, "cam.sky.sun_enabled", s.camera.sky.sun_enabled);

    s.camera.fog.mode = ReadInt(o, "cam.fog.mode", s.camera.fog.mode);
    s.camera.fog.density = ReadFloat(o, "cam.fog.density", s.camera.fog.density);
    s.camera.fog.start_distance = ReadFloat(o, "cam.fog.start_distance", s.camera.fog.start_distance);
    s.camera.fog.opacity = ReadFloat(o, "cam.fog.opacity", s.camera.fog.opacity);
    ReadColor(o, "cam.fog.color", s.camera.fog.color);

    s.misc.menu_key = ReadInt(o, "misc.menu_key", s.misc.menu_key);
    s.misc.panic_key = ReadInt(o, "misc.panic_key", s.misc.panic_key);
    s.misc.max_entities = ReadInt(o, "misc.max_entities", s.misc.max_entities);
    s.misc.up_axis = ReadInt(o, "misc.up_axis", s.misc.up_axis);
    s.misc.matrix_layout = ReadInt(o, "misc.matrix_layout", s.misc.matrix_layout);
    s.misc.model_height = ReadFloat(o, "misc.model_height", s.misc.model_height);
    s.misc.coord_limit = ReadFloat(o, "misc.coord_limit", s.misc.coord_limit);
    s.misc.writable = ReadBool(o, "misc.writable", s.misc.writable);
    s.misc.show_status = ReadBool(o, "misc.show_status", s.misc.show_status);
    s.misc.draw_crosshair = ReadBool(o, "misc.draw_crosshair", s.misc.draw_crosshair);
    s.misc.draw_watermark = ReadBool(o, "misc.draw_watermark", s.misc.draw_watermark);
    s.misc.overlay_fps = ReadInt(o, "misc.overlay_fps", s.misc.overlay_fps);
    s.misc.perf_hud = ReadBool(o, "misc.perf_hud", s.misc.perf_hud);
    s.misc.radar_enabled = ReadBool(o, "misc.radar_enabled", s.misc.radar_enabled);
    s.misc.radar_scale = ReadFloat(o, "misc.radar_scale", s.misc.radar_scale);
    s.misc.mobile_enabled = ReadBool(o, "misc.mobile_enabled", s.misc.mobile_enabled);
    s.misc.mobile_port = ReadInt(o, "misc.mobile_port", s.misc.mobile_port);

    if (json::Has(o, "misc.process")) {
        const std::string ps = json::GetStr(o, "misc.process", s.misc.process);
        if (!ps.empty() && ps.size() < sizeof(s.misc.process)) {
            std::copy(ps.begin(), ps.end(), s.misc.process);
            s.misc.process[ps.size()] = '\0';
        }
    }
}

// ---- public API ------------------------------------------------------------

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
    Deserialise(*parsed, g_config);
    return true;
}

bool SaveSettings(const std::string& path, std::string& error) {
    return json::WriteFile(path, Serialise(g_config), error);
}

}  // namespace rr
