#include "core/settings.hpp"
#include "core/json_lite.hpp"
#include <fstream>
#include <sstream>

namespace rr {

static Settings g_config;

Settings& Config() { return g_config; }

// ---- tiny helpers ----------------------------------------------------------

static void WriteColor(JsonWriter& w, const char* key, const float c[4]) {
    w.Key(key);
    w.BeginArray();
    for (int i = 0; i < 4; ++i) w.Float(c[i]);
    w.EndArray();
}

static void ReadColor(const JsonObject& o, const char* key, float c[4]) {
    const JsonValue* v = o.Find(key);
    if (!v || !v->IsArray() || v->Size() < 4) return;
    for (int i = 0; i < 4; ++i) c[i] = v->At(i).Float(c[i]);
}

static bool ReadBool(const JsonObject& o, const char* key, bool def) {
    const JsonValue* v = o.Find(key);
    return v ? v->Bool(def) : def;
}
static int ReadInt(const JsonObject& o, const char* key, int def) {
    const JsonValue* v = o.Find(key);
    return v ? v->Int(def) : def;
}
static float ReadFloat(const JsonObject& o, const char* key, float def) {
    const JsonValue* v = o.Find(key);
    return v ? v->Float(def) : def;
}

// ---- serialise -------------------------------------------------------------

static std::string Serialise(const Settings& s) {
    JsonWriter w;
    w.BeginObject();

    // --- esp ---
    w.Key("esp"); w.BeginObject();
    w.Key("enabled"); w.Bool(s.esp.enabled);
    w.Key("box"); w.Bool(s.esp.box);
    w.Key("corner_boxes"); w.Bool(s.esp.corner_boxes);
    w.Key("snapline"); w.Bool(s.esp.snapline);
    w.Key("health_bar"); w.Bool(s.esp.health_bar);
    w.Key("health_bar_side"); w.Int(s.esp.health_bar_side);
    w.Key("name"); w.Bool(s.esp.name);
    w.Key("distance"); w.Bool(s.esp.distance);
    w.Key("team_check"); w.Bool(s.esp.team_check);
    w.Key("dead_players"); w.Bool(s.esp.dead_players);
    w.Key("knocked_label"); w.Bool(s.esp.knocked_label);
    w.Key("skeleton"); w.Bool(s.esp.skeleton);
    w.Key("text_outline"); w.Bool(s.esp.text_outline);
    w.Key("text_size"); w.Float(s.esp.text_size);
    w.Key("max_distance"); w.Float(s.esp.max_distance);
    w.Key("name_distance"); w.Float(s.esp.name_distance);
    w.Key("weapon_distance"); w.Float(s.esp.weapon_distance);
    w.Key("vehicle_range"); w.Float(s.esp.vehicle_range);
    w.Key("box_ratio"); w.Float(s.esp.box_ratio);
    w.Key("line_thickness"); w.Float(s.esp.line_thickness);
    w.Key("role_filter"); w.Int(s.esp.role_filter);
    w.Key("low_health_warning"); w.Bool(s.esp.low_health_warning);
    w.Key("low_health_threshold"); w.Float(s.esp.low_health_threshold);
    WriteColor(w, "enemy_color", s.esp.enemy_color);
    WriteColor(w, "team_color", s.esp.team_color);
    WriteColor(w, "text_color", s.esp.text_color);
    WriteColor(w, "knocked_color", s.esp.knocked_color);
    WriteColor(w, "vehicle_color", s.esp.vehicle_color);
    w.EndObject();

    // --- aim ---
    w.Key("aim"); w.BeginObject();
    w.Key("enabled"); w.Bool(s.aim.enabled);
    w.Key("key"); w.Int(s.aim.key);
    w.Key("fov_mode"); w.Int(s.aim.fov_mode);
    w.Key("fov_pixels"); w.Float(s.aim.fov_pixels);
    w.Key("fov_degrees"); w.Float(s.aim.fov_degrees);
    w.Key("smoothing"); w.Float(s.aim.smoothing);
    w.Key("pixels_per_count"); w.Float(s.aim.pixels_per_count);
    w.Key("counts_per_degree"); w.Float(s.aim.counts_per_degree);
    w.Key("invert_pitch"); w.Bool(s.aim.invert_pitch);
    w.Key("target_head"); w.Bool(s.aim.target_head);
    w.Key("team_check"); w.Bool(s.aim.team_check);
    w.Key("dead_check"); w.Bool(s.aim.dead_check);
    w.Key("skip_knocked"); w.Bool(s.aim.skip_knocked);
    w.Key("sticky_target"); w.Bool(s.aim.sticky_target);
    w.Key("max_distance"); w.Float(s.aim.max_distance);
    w.Key("draw_fov"); w.Bool(s.aim.draw_fov);
    w.Key("max_counts_per_frame"); w.Int(s.aim.max_counts_per_frame);
    w.EndObject();

    // --- move ---
    w.Key("move"); w.BeginObject();
    w.Key("noclip"); w.Bool(s.move.noclip);
    w.Key("mode"); w.Int(s.move.mode);
    w.Key("zero_gravity"); w.Bool(s.move.zero_gravity);
    w.Key("speed"); w.Float(s.move.speed);
    w.EndObject();

    // --- loot ---
    w.Key("loot"); w.BeginObject();
    w.Key("esp"); w.Bool(s.loot.esp);
    w.Key("names"); w.Bool(s.loot.names);
    w.Key("instant"); w.Bool(s.loot.instant);
    w.Key("range_override"); w.Bool(s.loot.range_override);
    w.Key("range"); w.Float(s.loot.range);
    w.Key("max_distance"); w.Float(s.loot.max_distance);
    w.Key("fast_reveal"); w.Bool(s.loot.fast_reveal);
    w.Key("reveal_speed"); w.Float(s.loot.reveal_speed);
    w.Key("fence_cash_esp"); w.Bool(s.loot.fence_cash_esp);
    w.Key("min_loot_value"); w.Float(s.loot.min_loot_value);
    w.Key("hide_unpriced"); w.Bool(s.loot.hide_unpriced);
    WriteColor(w, "color", s.loot.color);
    WriteColor(w, "fence_cash_color", s.loot.fence_cash_color);
    w.EndObject();

    // --- camera ---
    w.Key("cam"); w.BeginObject();
    // freecam
    w.Key("freecam"); w.BeginObject();
    w.Key("enabled"); w.Bool(s.camera.freecam.enabled);
    w.Key("key"); w.Int(s.camera.freecam.key);
    w.Key("speed"); w.Float(s.camera.freecam.speed);
    w.Key("boost_multiplier"); w.Float(s.camera.freecam.boost_multiplier);
    w.EndObject();
    // sky
    w.Key("sky"); w.BeginObject();
    w.Key("mode"); w.Int(s.camera.sky.mode);
    WriteColor(w, "color", s.camera.sky.color);
    WriteColor(w, "horizon", s.camera.sky.horizon);
    w.Key("brightness"); w.Float(s.camera.sky.brightness);
    w.Key("rotation"); w.Float(s.camera.sky.rotation);
    w.Key("sun_enabled"); w.Bool(s.camera.sky.sun_enabled);
    w.EndObject();
    // fog
    w.Key("fog"); w.BeginObject();
    w.Key("mode"); w.Int(s.camera.fog.mode);
    w.Key("density"); w.Float(s.camera.fog.density);
    w.Key("start_distance"); w.Float(s.camera.fog.start_distance);
    w.Key("opacity"); w.Float(s.camera.fog.opacity);
    WriteColor(w, "color", s.camera.fog.color);
    w.EndObject();
    w.EndObject();  // cam

    // --- misc ---
    w.Key("misc"); w.BeginObject();
    w.Key("menu_key"); w.Int(s.misc.menu_key);
    w.Key("panic_key"); w.Int(s.misc.panic_key);
    w.Key("max_entities"); w.Int(s.misc.max_entities);
    w.Key("up_axis"); w.Int(s.misc.up_axis);
    w.Key("matrix_layout"); w.Int(s.misc.matrix_layout);
    w.Key("model_height"); w.Float(s.misc.model_height);
    w.Key("coord_limit"); w.Float(s.misc.coord_limit);
    w.Key("writable"); w.Bool(s.misc.writable);
    w.Key("show_status"); w.Bool(s.misc.show_status);
    w.Key("draw_crosshair"); w.Bool(s.misc.draw_crosshair);
    w.Key("draw_watermark"); w.Bool(s.misc.draw_watermark);
    w.Key("overlay_fps"); w.Int(s.misc.overlay_fps);
    w.Key("perf_hud"); w.Bool(s.misc.perf_hud);
    w.Key("radar_enabled"); w.Bool(s.misc.radar_enabled);
    w.Key("radar_scale"); w.Float(s.misc.radar_scale);
    w.Key("mobile_enabled"); w.Bool(s.misc.mobile_enabled);
    w.Key("mobile_port"); w.Int(s.misc.mobile_port);
    w.Key("process"); w.String(s.misc.process);
    w.EndObject();

    w.EndObject();
    return w.Str();
}

// ---- deserialise -----------------------------------------------------------

static void Deserialise(const JsonObject& root, Settings& s) {
    if (const JsonValue* v = root.Find("esp"); v && v->IsObject()) {
        const JsonObject& o = v->Obj();
        s.esp.enabled = ReadBool(o, "enabled", s.esp.enabled);
        s.esp.box = ReadBool(o, "box", s.esp.box);
        s.esp.corner_boxes = ReadBool(o, "corner_boxes", s.esp.corner_boxes);
        s.esp.snapline = ReadBool(o, "snapline", s.esp.snapline);
        s.esp.health_bar = ReadBool(o, "health_bar", s.esp.health_bar);
        s.esp.health_bar_side = ReadInt(o, "health_bar_side", s.esp.health_bar_side);
        s.esp.name = ReadBool(o, "name", s.esp.name);
        s.esp.distance = ReadBool(o, "distance", s.esp.distance);
        s.esp.team_check = ReadBool(o, "team_check", s.esp.team_check);
        s.esp.dead_players = ReadBool(o, "dead_players", s.esp.dead_players);
        s.esp.knocked_label = ReadBool(o, "knocked_label", s.esp.knocked_label);
        s.esp.skeleton = ReadBool(o, "skeleton", s.esp.skeleton);
        s.esp.text_outline = ReadBool(o, "text_outline", s.esp.text_outline);
        s.esp.text_size = ReadFloat(o, "text_size", s.esp.text_size);
        s.esp.max_distance = ReadFloat(o, "max_distance", s.esp.max_distance);
        s.esp.name_distance = ReadFloat(o, "name_distance", s.esp.name_distance);
        s.esp.weapon_distance = ReadFloat(o, "weapon_distance", s.esp.weapon_distance);
        s.esp.vehicle_range = ReadFloat(o, "vehicle_range", s.esp.vehicle_range);
        s.esp.box_ratio = ReadFloat(o, "box_ratio", s.esp.box_ratio);
        s.esp.line_thickness = ReadFloat(o, "line_thickness", s.esp.line_thickness);
        s.esp.role_filter = ReadInt(o, "role_filter", s.esp.role_filter);
        s.esp.low_health_warning = ReadBool(o, "low_health_warning", s.esp.low_health_warning);
        s.esp.low_health_threshold = ReadFloat(o, "low_health_threshold", s.esp.low_health_threshold);
        ReadColor(o, "enemy_color", s.esp.enemy_color);
        ReadColor(o, "team_color", s.esp.team_color);
        ReadColor(o, "text_color", s.esp.text_color);
        ReadColor(o, "knocked_color", s.esp.knocked_color);
        ReadColor(o, "vehicle_color", s.esp.vehicle_color);
    }

    if (const JsonValue* v = root.Find("aim"); v && v->IsObject()) {
        const JsonObject& o = v->Obj();
        s.aim.enabled = ReadBool(o, "enabled", s.aim.enabled);
        s.aim.key = ReadInt(o, "key", s.aim.key);
        s.aim.fov_mode = ReadInt(o, "fov_mode", s.aim.fov_mode);
        s.aim.fov_pixels = ReadFloat(o, "fov_pixels", s.aim.fov_pixels);
        s.aim.fov_degrees = ReadFloat(o, "fov_degrees", s.aim.fov_degrees);
        s.aim.smoothing = ReadFloat(o, "smoothing", s.aim.smoothing);
        s.aim.pixels_per_count = ReadFloat(o, "pixels_per_count", s.aim.pixels_per_count);
        s.aim.counts_per_degree = ReadFloat(o, "counts_per_degree", s.aim.counts_per_degree);
        s.aim.invert_pitch = ReadBool(o, "invert_pitch", s.aim.invert_pitch);
        s.aim.target_head = ReadBool(o, "target_head", s.aim.target_head);
        s.aim.team_check = ReadBool(o, "team_check", s.aim.team_check);
        s.aim.dead_check = ReadBool(o, "dead_check", s.aim.dead_check);
        s.aim.skip_knocked = ReadBool(o, "skip_knocked", s.aim.skip_knocked);
        s.aim.sticky_target = ReadBool(o, "sticky_target", s.aim.sticky_target);
        s.aim.max_distance = ReadFloat(o, "max_distance", s.aim.max_distance);
        s.aim.draw_fov = ReadBool(o, "draw_fov", s.aim.draw_fov);
        s.aim.max_counts_per_frame = ReadInt(o, "max_counts_per_frame", s.aim.max_counts_per_frame);
    }

    if (const JsonValue* v = root.Find("move"); v && v->IsObject()) {
        const JsonObject& o = v->Obj();
        s.move.noclip = ReadBool(o, "noclip", s.move.noclip);
        s.move.mode = ReadInt(o, "mode", s.move.mode);
        s.move.zero_gravity = ReadBool(o, "zero_gravity", s.move.zero_gravity);
        s.move.speed = ReadFloat(o, "speed", s.move.speed);
    }

    if (const JsonValue* v = root.Find("loot"); v && v->IsObject()) {
        const JsonObject& o = v->Obj();
        s.loot.esp = ReadBool(o, "esp", s.loot.esp);
        s.loot.names = ReadBool(o, "names", s.loot.names);
        s.loot.instant = ReadBool(o, "instant", s.loot.instant);
        s.loot.range_override = ReadBool(o, "range_override", s.loot.range_override);
        s.loot.range = ReadFloat(o, "range", s.loot.range);
        s.loot.max_distance = ReadFloat(o, "max_distance", s.loot.max_distance);
        s.loot.fast_reveal = ReadBool(o, "fast_reveal", s.loot.fast_reveal);
        s.loot.reveal_speed = ReadFloat(o, "reveal_speed", s.loot.reveal_speed);
        s.loot.fence_cash_esp = ReadBool(o, "fence_cash_esp", s.loot.fence_cash_esp);
        s.loot.min_loot_value = ReadFloat(o, "min_loot_value", s.loot.min_loot_value);
        s.loot.hide_unpriced = ReadBool(o, "hide_unpriced", s.loot.hide_unpriced);
        ReadColor(o, "color", s.loot.color);
        ReadColor(o, "fence_cash_color", s.loot.fence_cash_color);
    }

    if (const JsonValue* v = root.Find("cam"); v && v->IsObject()) {
        const JsonObject& co = v->Obj();
        if (const JsonValue* fv = co.Find("freecam"); fv && fv->IsObject()) {
            const JsonObject& o = fv->Obj();
            s.camera.freecam.enabled = ReadBool(o, "enabled", s.camera.freecam.enabled);
            s.camera.freecam.key = ReadInt(o, "key", s.camera.freecam.key);
            s.camera.freecam.speed = ReadFloat(o, "speed", s.camera.freecam.speed);
            s.camera.freecam.boost_multiplier = ReadFloat(o, "boost_multiplier", s.camera.freecam.boost_multiplier);
        }
        if (const JsonValue* sv = co.Find("sky"); sv && sv->IsObject()) {
            const JsonObject& o = sv->Obj();
            s.camera.sky.mode = ReadInt(o, "mode", s.camera.sky.mode);
            ReadColor(o, "color", s.camera.sky.color);
            ReadColor(o, "horizon", s.camera.sky.horizon);
            s.camera.sky.brightness = ReadFloat(o, "brightness", s.camera.sky.brightness);
            s.camera.sky.rotation = ReadFloat(o, "rotation", s.camera.sky.rotation);
            s.camera.sky.sun_enabled = ReadBool(o, "sun_enabled", s.camera.sky.sun_enabled);
        }
        if (const JsonValue* fgv = co.Find("fog"); fgv && fgv->IsObject()) {
            const JsonObject& o = fgv->Obj();
            s.camera.fog.mode = ReadInt(o, "mode", s.camera.fog.mode);
            s.camera.fog.density = ReadFloat(o, "density", s.camera.fog.density);
            s.camera.fog.start_distance = ReadFloat(o, "start_distance", s.camera.fog.start_distance);
            s.camera.fog.opacity = ReadFloat(o, "opacity", s.camera.fog.opacity);
            ReadColor(o, "color", s.camera.fog.color);
        }
    }

    if (const JsonValue* v = root.Find("misc"); v && v->IsObject()) {
        const JsonObject& o = v->Obj();
        s.misc.menu_key = ReadInt(o, "menu_key", s.misc.menu_key);
        s.misc.panic_key = ReadInt(o, "panic_key", s.misc.panic_key);
        s.misc.max_entities = ReadInt(o, "max_entities", s.misc.max_entities);
        s.misc.up_axis = ReadInt(o, "up_axis", s.misc.up_axis);
        s.misc.matrix_layout = ReadInt(o, "matrix_layout", s.misc.matrix_layout);
        s.misc.model_height = ReadFloat(o, "model_height", s.misc.model_height);
        s.misc.coord_limit = ReadFloat(o, "coord_limit", s.misc.coord_limit);
        s.misc.writable = ReadBool(o, "writable", s.misc.writable);
        s.misc.show_status = ReadBool(o, "show_status", s.misc.show_status);
        s.misc.draw_crosshair = ReadBool(o, "draw_crosshair", s.misc.draw_crosshair);
        s.misc.draw_watermark = ReadBool(o, "draw_watermark", s.misc.draw_watermark);
        s.misc.overlay_fps = ReadInt(o, "overlay_fps", s.misc.overlay_fps);
        s.misc.perf_hud = ReadBool(o, "perf_hud", s.misc.perf_hud);
        s.misc.radar_enabled = ReadBool(o, "radar_enabled", s.misc.radar_enabled);
        s.misc.radar_scale = ReadFloat(o, "radar_scale", s.misc.radar_scale);
        s.misc.mobile_enabled = ReadBool(o, "mobile_enabled", s.misc.mobile_enabled);
        s.misc.mobile_port = ReadInt(o, "mobile_port", s.misc.mobile_port);
        if (const JsonValue* pv = o.Find("process"); pv) {
            const std::string& ps = pv->Str();
            if (!ps.empty() && ps.size() < sizeof(s.misc.process)) {
                std::copy(ps.begin(), ps.end(), s.misc.process);
                s.misc.process[ps.size()] = '\0';
            }
        }
    }
}

// ---- public API ------------------------------------------------------------

bool LoadSettings(const std::string& path, std::string& error) {
    std::ifstream f(path);
    if (!f) { error = "cannot open " + path; return false; }
    std::string src((std::istreambuf_iterator<char>(f)), {});
    JsonObject root;
    if (!JsonParse(src, root, error)) return false;
    Deserialise(root, g_config);
    return true;
}

bool SaveSettings(const std::string& path, std::string& error) {
    std::ofstream f(path);
    if (!f) { error = "cannot write " + path; return false; }
    f << Serialise(g_config);
    if (!f) { error = "write failed for " + path; return false; }
    return true;
}

}  // namespace rr
