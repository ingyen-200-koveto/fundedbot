#include "ui/menu.hpp"

#include <cstdio>
#include <vector>

#include "imgui.h"

namespace rr {
namespace {

const char* kFovModes[] = {"screen pixels", "angular degrees"};
const char* kNoclipModes[] = {"move-mode write", "position fly"};
const char* kUpAxes[] = {"Z up", "Y up"};
const char* kLayouts[] = {"row major", "column major"};
const char* kSkyModes[] = {"Original", "No sky", "Custom"};
const char* kFogModes[] = {"Original", "No fog", "Custom"};

void KeyPicker(const char* label, int* vk) {
    ImGui::PushID(label);
    char preview[32];
    std::snprintf(preview, sizeof(preview), "0x%02X", *vk & 0xFF);
    ImGui::SetNextItemWidth(70.0f);
    ImGui::InputText(label, preview, sizeof(preview), ImGuiInputTextFlags_ReadOnly);
    ImGui::SameLine();
    if (ImGui::SmallButton("bind")) {
        ImGui::OpenPopup("bind_key");
    }
    if (ImGui::BeginPopup("bind_key")) {
        ImGui::TextUnformatted("press any key or mouse button");
        for (int key = 1; key < 256; ++key) {
            if ((GetAsyncKeyState(key) & 0x8000) != 0) {
                *vk = key;
                ImGui::CloseCurrentPopup();
                break;
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

void CapabilityLine(const char* label, bool ok) {
    ImGui::TextUnformatted(label);
    ImGui::SameLine(200.0f);
    if (ok) {
        ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.45f, 1.0f), "available");
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.35f, 1.0f), "gated off");
    }
}

void DrawEspTab(Settings& s) {
    ImGui::Checkbox("enable ESP", &s.esp.enabled);
    ImGui::Separator();
    ImGui::Checkbox("box", &s.esp.box);
    ImGui::SameLine();
    ImGui::Checkbox("snapline", &s.esp.snapline);
    ImGui::Checkbox("health bar", &s.esp.health_bar);
    ImGui::SameLine();
    ImGui::Checkbox("name", &s.esp.name);
    ImGui::Checkbox("distance", &s.esp.distance);
    ImGui::SameLine();
    ImGui::Checkbox("team check", &s.esp.team_check);
    ImGui::Checkbox("draw dead", &s.esp.dead_players);
    ImGui::SliderFloat("max distance", &s.esp.max_distance, 0.0f, 5000.0f, "%.0f");
    ImGui::SliderFloat("box ratio", &s.esp.box_ratio, 0.05f, 2.0f, "%.2f");
    ImGui::SliderFloat("thickness", &s.esp.line_thickness, 0.5f, 4.0f, "%.1f");
    ImGui::ColorEdit4("enemy", s.esp.enemy_color, ImGuiColorEditFlags_NoInputs);
    ImGui::ColorEdit4("team", s.esp.team_color, ImGuiColorEditFlags_NoInputs);
    ImGui::ColorEdit4("text", s.esp.text_color, ImGuiColorEditFlags_NoInputs);
}

void DrawAimTab(Settings& s, const MenuContext& ctx) {
    ImGui::Checkbox("enable aimbot", &s.aim.enabled);
    KeyPicker("aim key", &s.aim.key);
    ImGui::Separator();
    ImGui::Combo("FOV mode", &s.aim.fov_mode, kFovModes, 2);
    if (static_cast<FovMode>(s.aim.fov_mode) == FovMode::ScreenPixels) {
        ImGui::SliderFloat("FOV (px)", &s.aim.fov_pixels, 5.0f, 800.0f, "%.0f");
        ImGui::SliderFloat("pixels per count", &s.aim.pixels_per_count, 0.01f, 10.0f, "%.3f");
        ImGui::TextDisabled("pixels_per_count is uncalibrated");
    } else {
        ImGui::SliderFloat("FOV (deg)", &s.aim.fov_degrees, 0.5f, 90.0f, "%.1f");
        ImGui::SliderFloat("counts per degree", &s.aim.counts_per_degree, 0.01f, 50.0f, "%.3f");
        ImGui::Checkbox("invert pitch", &s.aim.invert_pitch);
        ImGui::TextDisabled("counts_per_degree is uncalibrated");
    }
    ImGui::SliderFloat("smoothing", &s.aim.smoothing, 1.0f, 60.0f, "%.1f");
    ImGui::SliderInt("counts per frame cap", &s.aim.max_counts_per_frame, 1, 1000);
    ImGui::SliderFloat("max distance", &s.aim.max_distance, 0.0f, 5000.0f, "%.0f");
    ImGui::Checkbox("target head", &s.aim.target_head);
    ImGui::SameLine();
    ImGui::Checkbox("sticky", &s.aim.sticky_target);
    ImGui::Checkbox("team check", &s.aim.team_check);
    ImGui::SameLine();
    ImGui::Checkbox("skip dead", &s.aim.dead_check);
    ImGui::Checkbox("draw FOV", &s.aim.draw_fov);
    ImGui::TextDisabled("target interpolation and latency are not modelled");
    if (ctx.aim != nullptr && !ctx.aim->last_reason.empty()) {
        ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.35f, 1.0f), "%s", ctx.aim->last_reason.c_str());
    }
}

void DrawMovementTab(Settings& s, const MenuContext& ctx) {
    if (ImGui::CollapsingHeader("Player noclip", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("enable noclip", &s.move.noclip);
        ImGui::Combo("path", &s.move.mode, kNoclipModes, 2);
        ImGui::Checkbox("zero gravity", &s.move.zero_gravity);
        ImGui::SliderFloat("fly speed", &s.move.speed, 0.1f, 200.0f, "%.2f");
        KeyPicker("forward", &s.move.key_forward);
        KeyPicker("back", &s.move.key_back);
        KeyPicker("left", &s.move.key_left);
        KeyPicker("right", &s.move.key_right);
        KeyPicker("up", &s.move.key_up);
        KeyPicker("down", &s.move.key_down);
        if (ctx.movement != nullptr && !ctx.movement->last_reason.empty()) {
            ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.35f, 1.0f), "%s",
                               ctx.movement->last_reason.c_str());
        }
    }
}

void DrawCameraTab(Settings& s, const MenuContext& ctx) {
    if (ImGui::CollapsingHeader("F9 Freecam", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("enable freecam (toggle with key)", &s.camera.freecam.enabled);
        KeyPicker("toggle key (F9)", &s.camera.freecam.key);
        KeyPicker("boost key (Shift)", &s.camera.freecam.key_boost);
        ImGui::SliderFloat("speed", &s.camera.freecam.speed, 0.1f, 500.0f, "%.2f");
        ImGui::SliderFloat("boost multiplier", &s.camera.freecam.boost_multiplier,
                           1.0f, 20.0f, "%.1f");
        ImGui::TextDisabled("WASD + Space/Ctrl to fly; Shift for boost");
        KeyPicker("forward", &s.camera.freecam.key_forward);
        KeyPicker("back",    &s.camera.freecam.key_back);
        KeyPicker("left",    &s.camera.freecam.key_left);
        KeyPicker("right",   &s.camera.freecam.key_right);
        KeyPicker("up",      &s.camera.freecam.key_up);
        KeyPicker("down",    &s.camera.freecam.key_down);
        if (ctx.freecam != nullptr) {
            if (ctx.freecam->active) {
                ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.45f, 1.0f), "active");
            }
            if (!ctx.freecam->last_reason.empty()) {
                ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.35f, 1.0f), "%s",
                                   ctx.freecam->last_reason.c_str());
            }
        }
    }

    if (ImGui::CollapsingHeader("Local Sky", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Combo("sky mode", &s.camera.sky.mode, kSkyModes, 3);
        if (static_cast<SkyMode>(s.camera.sky.mode) == SkyMode::Custom) {
            ImGui::SliderFloat("brightness", &s.camera.sky.brightness, 0.0f, 10.0f, "%.3f");
            ImGui::SliderFloat("rotation", &s.camera.sky.rotation, -360.0f, 360.0f, "%.1f");
            ImGui::Checkbox("sun visible", &s.camera.sky.sun_enabled);
            ImGui::ColorEdit4("sky colour", s.camera.sky.color, ImGuiColorEditFlags_NoInputs);
            ImGui::ColorEdit4("horizon colour", s.camera.sky.horizon,
                              ImGuiColorEditFlags_NoInputs);
        }
        ImGui::TextDisabled("requires sky_* offsets in CONFIG");
        if (ctx.sky != nullptr && !ctx.sky->last_reason.empty() && ctx.sky->sky_modified) {
            ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.35f, 1.0f), "%s",
                               ctx.sky->last_reason.c_str());
        }
    }

    if (ImGui::CollapsingHeader("Local Fog", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Combo("fog mode", &s.camera.fog.mode, kFogModes, 3);
        if (static_cast<FogMode>(s.camera.fog.mode) == FogMode::Custom) {
            ImGui::SliderFloat("density", &s.camera.fog.density,
                               0.0f, 1.0f, "%.4f", ImGuiSliderFlags_Logarithmic);
            ImGui::SliderFloat("start distance", &s.camera.fog.start_distance,
                               0.0f, 100000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
            ImGui::SliderFloat("opacity", &s.camera.fog.opacity, 0.0f, 1.0f, "%.2f");
            ImGui::ColorEdit4("fog colour", s.camera.fog.color, ImGuiColorEditFlags_NoInputs);
        }
        ImGui::TextDisabled("requires fog_* offsets in CONFIG");
        if (ctx.sky != nullptr && !ctx.sky->last_reason.empty() && ctx.sky->fog_modified) {
            ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.35f, 1.0f), "%s",
                               ctx.sky->last_reason.c_str());
        }
    }
}

void DrawMiscTab(Settings& s, const MenuContext& ctx) {
    if (ImGui::CollapsingHeader("loot", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("loot ESP", &s.loot.esp);
        ImGui::SameLine();
        ImGui::Checkbox("labels", &s.loot.names);
        ImGui::Checkbox("instant loot", &s.loot.instant);
        ImGui::Checkbox("interact range override", &s.loot.range_override);
        ImGui::SliderFloat("range", &s.loot.range, 1.0f, 100000.0f, "%.0f",
                           ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("loot max distance", &s.loot.max_distance, 0.0f, 5000.0f, "%.0f");
        ImGui::ColorEdit4("loot colour", s.loot.color, ImGuiColorEditFlags_NoInputs);
        if (ctx.loot != nullptr) {
            ImGui::Text("timers zeroed last frame: %d", ctx.loot->zeroed_last_frame);
            if (!ctx.loot->last_reason.empty()) {
                ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.35f, 1.0f), "%s",
                                   ctx.loot->last_reason.c_str());
            }
        }
    }
    if (ImGui::CollapsingHeader("overlay")) {
        ImGui::Checkbox("status panel", &s.misc.show_status);
        ImGui::SameLine();
        ImGui::Checkbox("watermark", &s.misc.draw_watermark);
        ImGui::Checkbox("crosshair", &s.misc.draw_crosshair);
        KeyPicker("menu key", &s.misc.menu_key);
        KeyPicker("panic key", &s.misc.panic_key);
    }
}

void DrawConfigTab(MenuContext& ctx) {
    Settings& s = *ctx.settings;

    ImGui::TextUnformatted("target");
    ImGui::Separator();
    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputText("process", s.misc.process, sizeof(s.misc.process));
    ImGui::Checkbox("open handle writable", &s.misc.writable);
    ImGui::SameLine();
    if (ImGui::Button("re-attach")) {
        ctx.reattach_requested = true;
    }
    if (ctx.process != nullptr && ctx.process->Attached()) {
        ImGui::Text("pid %lu  base 0x%llX  size 0x%llX",
                    static_cast<unsigned long>(ctx.process->Pid()),
                    static_cast<unsigned long long>(ctx.process->Base()),
                    static_cast<unsigned long long>(ctx.process->ImageSize()));
    } else {
        ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.35f, 1.0f), "not attached");
    }

    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    ImGui::TextUnformatted("world conventions");
    ImGui::Separator();
    ImGui::Combo("up axis", &s.misc.up_axis, kUpAxes, 2);
    ImGui::Combo("matrix layout", &s.misc.matrix_layout, kLayouts, 2);
    ImGui::SliderFloat("model height", &s.misc.model_height, 0.1f, 500.0f, "%.2f");
    ImGui::TextDisabled("model_height feeds the derived head position; uncalibrated");
    ImGui::SliderInt("max entities", &s.misc.max_entities, 1, 8192);

    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    ImGui::TextUnformatted("files");
    ImGui::Separator();
    if (ImGui::Button("save settings")) {
        std::string error;
        ctx.last_message = SaveSettings(ctx.settings_path, error)
                               ? "settings written to " + ctx.settings_path
                               : error;
    }
    ImGui::SameLine();
    if (ImGui::Button("load settings")) {
        std::string error;
        ctx.last_message = LoadSettings(ctx.settings_path, error)
                               ? "settings loaded from " + ctx.settings_path
                               : error;
    }
    if (ImGui::Button("load offsets")) {
        std::string error;
        ctx.last_message =
            LoadOffsets(ctx.offsets_path, error) ? "offsets loaded from " + ctx.offsets_path : error;
    }
    ImGui::SameLine();
    if (ImGui::Button("save offsets template")) {
        std::string error;
        ctx.last_message = SaveOffsetTemplate(ctx.offsets_path, error)
                               ? "template written to " + ctx.offsets_path
                               : error;
    }
    if (!ctx.last_message.empty()) {
        ImGui::TextWrapped("%s", ctx.last_message.c_str());
    }

    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    ImGui::Text("offset table  (%zu still unknown)", UnknownOffsetCount());
    ImGui::Separator();
    if (ImGui::BeginChild("offset_table", ImVec2(0.0f, 190.0f), ImGuiChildFlags_Border,
                          ImGuiWindowFlags_HorizontalScrollbar)) {
        const std::vector<std::string> lines = DescribeOffsets();
        for (const std::string& line : lines) {
            ImGui::TextUnformatted(line.c_str());
        }
    }
    ImGui::EndChild();

    if (ctx.world != nullptr) {
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        ImGui::TextUnformatted("capabilities");
        ImGui::Separator();
        const Capability& c = ctx.world->Caps();
        CapabilityLine("entity list", c.entities);
        CapabilityLine("view matrix", c.view_matrix);
        CapabilityLine("local pawn", c.local);
        CapabilityLine("view angles", c.angles);
        CapabilityLine("loot identified", c.loot_flagged);
        CapabilityLine("loot timer write", c.loot_timer);
        CapabilityLine("interact range", c.interact_range);
        CapabilityLine("move-mode noclip", c.move_mode);
        CapabilityLine("position-fly noclip", c.local_position);
        CapabilityLine("gravity scale", c.gravity);
    }

    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    if (ImGui::Button("unload")) {
        ctx.quit_requested = true;
    }
}

}  // namespace

void DrawMenu(MenuContext& ctx) {
    if (ctx.settings == nullptr) {
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(460.0f, 580.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(80.0f, 80.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("robrun external", nullptr, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    if (ImGui::BeginTabBar("tabs")) {
        if (ImGui::BeginTabItem("ESP")) {
            DrawEspTab(*ctx.settings);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("AIMBOT")) {
            DrawAimTab(*ctx.settings, ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("MOVEMENT")) {
            DrawMovementTab(*ctx.settings, ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("CAMERA")) {
            DrawCameraTab(*ctx.settings, ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("MISC")) {
            DrawMiscTab(*ctx.settings, ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("CONFIG")) {
            DrawConfigTab(ctx);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

void DrawStatusPanel(const MenuContext& ctx) {
    if (ctx.settings == nullptr || !ctx.settings->misc.show_status || ctx.world == nullptr) {
        return;
    }
    const std::vector<std::string>& lines = ctx.world->Status();
    if (lines.empty()) {
        return;
    }
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_Always);
    if (ImGui::Begin("status", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoInputs)) {
        for (const std::string& line : lines) {
            ImGui::TextUnformatted(line.c_str());
        }
    }
    ImGui::End();
}

void DrawWatermark(const MenuContext& ctx, float fps) {
    if (ctx.settings == nullptr || !ctx.settings->misc.draw_watermark) {
        return;
    }
    char buf[160];
    const std::size_t entities = ctx.world != nullptr ? ctx.world->Entities().size() : 0;
    std::snprintf(buf, sizeof(buf), "robrun ext | %.0f fps | %zu ents | %zu offsets unknown | INSERT",
                  fps, entities, UnknownOffsetCount());
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 size = ImGui::CalcTextSize(buf);
    const ImVec2 at(ImGui::GetIO().DisplaySize.x - size.x - 14.0f, 12.0f);
    draw->AddRectFilled(ImVec2(at.x - 6.0f, at.y - 3.0f),
                        ImVec2(at.x + size.x + 6.0f, at.y + size.y + 3.0f),
                        IM_COL32(0, 0, 0, 120), 3.0f);
    draw->AddText(at, IM_COL32(220, 220, 220, 230), buf);
}

void DrawCrosshair(int width, int height) {
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 centre(static_cast<float>(width) * 0.5f, static_cast<float>(height) * 0.5f);
    draw->AddLine(ImVec2(centre.x - 6.0f, centre.y), ImVec2(centre.x + 6.0f, centre.y),
                  IM_COL32(0, 255, 0, 200), 1.0f);
    draw->AddLine(ImVec2(centre.x, centre.y - 6.0f), ImVec2(centre.x, centre.y + 6.0f),
                  IM_COL32(0, 255, 0, 200), 1.0f);
}

}  // namespace rr
