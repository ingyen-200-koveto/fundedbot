#include "ui/menu.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/offsets.hpp"
#include "imgui.h"
#include "ui/style.hpp"

namespace rr {
namespace {

static bool MenuOpen_s = true;

static bool MatchSearch(const char* haystack, const char* needle) {
    if (needle[0] == '\0') return true;
    const char* h = haystack;
    while (*h) {
        const char* p = needle; const char* q = h;
        while (*p && *q && ((*p | 32) == (*q | 32))) { ++p; ++q; }
        if (*p == '\0') return true;
        ++h;
    }
    return false;
}

static void SectionHeader(const char* label) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.68f, 0.40f, 1.00f, 1.0f));
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();
}

static void HelpTooltip(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
}

struct Cat { const char* icon; const char* name; };
static constexpr Cat kCats[] = {
    {"[E]","ESP"}, {"[A]","AIMBOT"}, {"[M]","MOVEMENT"},
    {"[L]","LOOT"}, {"[C]","CAMERA"}, {"[X]","MISC"}, {"[G]","CONFIG"},
};
static constexpr int kCatCount = static_cast<int>(sizeof(kCats)/sizeof(kCats[0]));

// ---- category pages --------------------------------------------------------

static void DrawEspContent(MenuContext& ctx) {
    Settings& s = *ctx.settings;
    EspSettings& esp = s.esp;
    const char* srch = ctx.search_buf;

    SectionHeader("Visibility");
    if (MatchSearch("Enable ESP",srch)) ImGui::Checkbox("Enable ESP",&esp.enabled);
    if (MatchSearch("Show Dead Players",srch)) ImGui::Checkbox("Show Dead Players",&esp.dead_players);
    if (MatchSearch("Team Check",srch)) ImGui::Checkbox("Team Check",&esp.team_check);

    SectionHeader("Box Style");
    if (MatchSearch("Bounding Box",srch)) ImGui::Checkbox("Bounding Box",&esp.box);
    if (MatchSearch("Corner Boxes",srch)) {
        ImGui::Checkbox("Corner Boxes",&esp.corner_boxes);
        HelpTooltip("Draw only the four corners instead of a full rectangle.");
    }
    if (MatchSearch("Box Ratio",srch)) ImGui::SliderFloat("Box Ratio",&esp.box_ratio,0.2f,1.0f);
    if (MatchSearch("Line Thickness",srch)) ImGui::SliderFloat("Line Thickness",&esp.line_thickness,0.5f,4.0f);

    SectionHeader("Health Bar");
    if (MatchSearch("Health Bar",srch)) ImGui::Checkbox("Health Bar",&esp.health_bar);
    if (esp.health_bar) {
        if (MatchSearch("Health Bar Side",srch)) {
            static const char* sides[]={"Right","Left","Top","Bottom"};
            ImGui::Combo("Side##hb",&esp.health_bar_side,sides,4);
        }
        if (MatchSearch("Low-Health Warning",srch)) {
            ImGui::Checkbox("Low-Health Warning",&esp.low_health_warning);
            if (esp.low_health_warning)
                ImGui::SliderFloat("Threshold %%",&esp.low_health_threshold,5.0f,80.0f);
        }
    }

    SectionHeader("Labels");
    if (MatchSearch("Show Names",srch)) ImGui::Checkbox("Show Names",&esp.name);
    if (MatchSearch("Name Distance",srch)) ImGui::SliderFloat("Name Distance",&esp.name_distance,50.0f,1000.0f,"%.0fm");
    if (MatchSearch("Weapon Armor labels",srch)) ImGui::SliderFloat("Weapon/Armor Dist",&esp.weapon_distance,10.0f,500.0f,"%.0fm");
    if (MatchSearch("Show Distance",srch)) ImGui::Checkbox("Show Distance",&esp.distance);
    if (MatchSearch("Knocked Label",srch)) ImGui::Checkbox("Knocked Label",&esp.knocked_label);
    if (MatchSearch("Text Size",srch)) ImGui::SliderFloat("Text Size",&esp.text_size,9.0f,18.0f,"%.0fpx");
    if (MatchSearch("Text Outline",srch)) ImGui::Checkbox("Text Outline",&esp.text_outline);

    SectionHeader("Skeleton & Snapline");
    if (MatchSearch("Skeleton",srch)) {
        ImGui::Checkbox("Skeleton",&esp.skeleton);
        HelpTooltip("Stick-figure overlay. Works without bone offsets.");
    }
    if (MatchSearch("Snapline",srch)) ImGui::Checkbox("Snapline",&esp.snapline);

    SectionHeader("Distance Limits");
    if (MatchSearch("Max Distance",srch)) ImGui::SliderFloat("Max Distance",&esp.max_distance,50.0f,2000.0f,"%.0fm");
    if (MatchSearch("Vehicle Range",srch)) ImGui::SliderFloat("Vehicle Range",&esp.vehicle_range,50.0f,1000.0f,"%.0fm");

    SectionHeader("Role Filter");
    if (MatchSearch("Role Filter police criminal civilian other",srch)) {
        int rf = esp.role_filter;
        bool p=(rf&1)!=0,cr=(rf&2)!=0,ci=(rf&4)!=0,ot=(rf&8)!=0;
        ImGui::Checkbox("Police",&p); ImGui::SameLine();
        ImGui::Checkbox("Criminal",&cr); ImGui::SameLine();
        ImGui::Checkbox("Civilian",&ci); ImGui::SameLine();
        ImGui::Checkbox("Other",&ot);
        esp.role_filter=(p?1:0)|(cr?2:0)|(ci?4:0)|(ot?8:0);
        HelpTooltip("Requires ent_role offset.");
    }

    SectionHeader("Colors");
    if (MatchSearch("Enemy Color",srch)) ImGui::ColorEdit4("Enemy##c",esp.enemy_color);
    if (MatchSearch("Team Color",srch)) ImGui::ColorEdit4("Team##c",esp.team_color);
    if (MatchSearch("Knocked Color",srch)) ImGui::ColorEdit4("Knocked##c",esp.knocked_color);
    if (MatchSearch("Text Color",srch)) ImGui::ColorEdit4("Text##c",esp.text_color);
    if (MatchSearch("Vehicle Color",srch)) ImGui::ColorEdit4("Vehicle##c",esp.vehicle_color);

    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    if (ImGui::CollapsingHeader("ESP Preview")) {
        const ImVec2 csz(160.0f,200.0f);
        ImVec2 p=ImGui::GetCursorScreenPos();
        ImDrawList* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(p,{p.x+csz.x,p.y+csz.y},IM_COL32(10,8,20,180),6.0f);
        DrawMannequin(dl,esp,p.x+csz.x*0.5f,p.y+csz.y*0.5f,csz.y*0.7f);
        ImGui::Dummy(csz);
    }
}

static void DrawAimbotContent(MenuContext& ctx) {
    Settings& s = *ctx.settings;
    AimSettings& aim = s.aim;
    const char* srch = ctx.search_buf;

    SectionHeader("Targeting");
    if (MatchSearch("Enable Aimbot",srch)) ImGui::Checkbox("Enable Aimbot",&aim.enabled);
    if (MatchSearch("Target Head",srch)) ImGui::Checkbox("Target Head",&aim.target_head);
    if (MatchSearch("Team Check",srch)) ImGui::Checkbox("Team Check##aim",&aim.team_check);
    if (MatchSearch("Skip Dead",srch)) ImGui::Checkbox("Skip Dead",&aim.dead_check);
    if (MatchSearch("Skip Knocked",srch)) {
        ImGui::Checkbox("Skip Knocked",&aim.skip_knocked);
        HelpTooltip("Skip downed players. Requires ent_is_knocked offset.");
    }
    if (MatchSearch("Sticky Target",srch)) ImGui::Checkbox("Sticky Target",&aim.sticky_target);
    if (MatchSearch("Max Distance",srch)) ImGui::SliderFloat("Max Distance##aim",&aim.max_distance,10.0f,1000.0f,"%.0fm");

    SectionHeader("FOV");
    if (MatchSearch("Draw FOV Circle",srch)) ImGui::Checkbox("Draw FOV Circle",&aim.draw_fov);
    if (MatchSearch("FOV Mode",srch)) {
        static const char* modes[]={"Screen Pixels","Angular Degrees"};
        ImGui::Combo("FOV Mode",&aim.fov_mode,modes,2);
    }
    if (aim.fov_mode==0) {
        if (MatchSearch("FOV Pixels",srch)) ImGui::SliderFloat("FOV (px)",&aim.fov_pixels,20.0f,800.0f,"%.0f");
    } else {
        if (MatchSearch("FOV Degrees",srch)) ImGui::SliderFloat("FOV (deg)",&aim.fov_degrees,1.0f,90.0f,"%.1f");
    }

    SectionHeader("Smoothing");
    if (MatchSearch("Smoothing",srch)) {
        ImGui::SliderFloat("Smoothing",&aim.smoothing,1.0f,20.0f,"%.1f");
        HelpTooltip("1 = instant camera lock. 2-20 = progressively softer.");
        char buf[48];
        if (aim.smoothing<=1.01f) std::snprintf(buf,sizeof(buf),"Mode: Direct Lock");
        else std::snprintf(buf,sizeof(buf),"Mode: Soft (%.1f%%/frame)",100.0f/aim.smoothing);
        ImGui::TextDisabled("%s",buf);
    }

    SectionHeader("Mouse Sensitivity");
    if (MatchSearch("Pixels per Count",srch)) ImGui::InputFloat("Pixels/Count",&aim.pixels_per_count,0.01f,0.1f,"%.3f");
    if (MatchSearch("Counts per Degree",srch)) ImGui::InputFloat("Counts/Degree",&aim.counts_per_degree,0.1f,1.0f,"%.2f");
    if (MatchSearch("Invert Pitch",srch)) ImGui::Checkbox("Invert Pitch",&aim.invert_pitch);
    if (MatchSearch("Max Counts Per Frame",srch)) ImGui::SliderInt("Max Counts/Frame",&aim.max_counts_per_frame,10,500);

    if (ctx.aim && ctx.aim->skip_knocked_last_frame) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0.95f,0.70f,0.20f,1.0f));
        ImGui::Text("Diag: %s",ctx.aim->diag_skip_reason.c_str());
        ImGui::PopStyleColor();
    }
}

static void DrawMovementContent(MenuContext& ctx) {
    Settings& s = *ctx.settings;
    const char* srch = ctx.search_buf;

    SectionHeader("Noclip");
    ImGui::Checkbox("Noclip",&s.move.noclip);
    if (MatchSearch("Noclip Mode",srch)) {
        static const char* modes[]={"Move-Mode Write","Position Fly"};
        ImGui::Combo("Noclip Mode",&s.move.mode,modes,2);
    }
    if (MatchSearch("Zero Gravity",srch)) ImGui::Checkbox("Zero Gravity",&s.move.zero_gravity);
    if (MatchSearch("Fly Speed",srch)) ImGui::SliderFloat("Fly Speed",&s.move.speed,1.0f,50.0f,"%.1f");
}

static void DrawLootContent(MenuContext& ctx) {
    Settings& s = *ctx.settings;
    LootSettings& l = s.loot;
    const char* srch = ctx.search_buf;

    SectionHeader("Instant / Fast Reveal");
    if (MatchSearch("Instant Loot",srch)) ImGui::Checkbox("Instant Loot",&l.instant);
    if (MatchSearch("Fast Reveal",srch)) {
        ImGui::Checkbox("Fast Reveal",&l.fast_reveal);
        HelpTooltip("Multiply reveal speed. OFF by default. Requires ent_loot_timer.");
        if (l.fast_reveal) ImGui::SliderFloat("Reveal Speed",&l.reveal_speed,1.0f,20.0f,"%.0fx");
    }

    SectionHeader("Range");
    if (MatchSearch("Range Override",srch)) ImGui::Checkbox("Range Override",&l.range_override);
    if (l.range_override) ImGui::SliderFloat("Interact Range",&l.range,10.0f,2000.0f,"%.0fm");
    if (MatchSearch("ESP Range",srch)) ImGui::SliderFloat("ESP Range##loot",&l.max_distance,20.0f,1000.0f,"%.0fm");

    SectionHeader("Value Filter");
    if (MatchSearch("Min Loot Value",srch)) {
        ImGui::SliderFloat("Min Value",&l.min_loot_value,0.0f,50000.0f,"%.0f");
        HelpTooltip("Hide items below this value. 0 = show all. Requires ent_loot_value.");
    }
    if (MatchSearch("Hide Unpriced",srch)) {
        ImGui::Checkbox("Hide Unpriced Loot",&l.hide_unpriced);
        HelpTooltip("Hide items whose value is 0 or unknown.");
    }

    SectionHeader("ESP");
    if (MatchSearch("Loot ESP",srch)) ImGui::Checkbox("Loot ESP",&l.esp);
    if (MatchSearch("Show Names",srch)) ImGui::Checkbox("Show Names##loot",&l.names);
    if (MatchSearch("Fence Cash ESP",srch)) {
        ImGui::Checkbox("Fence Cash ESP",&l.fence_cash_esp);
        HelpTooltip("Show cash/fence pickups with amount. Requires fence_cash_class_id.");
    }
    if (MatchSearch("Loot Color",srch)) ImGui::ColorEdit4("Loot Color##c",l.color);
    if (MatchSearch("Cash Color",srch)) ImGui::ColorEdit4("Cash Color##c",l.fence_cash_color);

    if (ctx.loot) {
        ImGui::Spacing();
        ImGui::TextDisabled("Zeroed last frame: %d",ctx.loot->zeroed_last_frame);
        if (!ctx.loot->last_reason.empty())
            ImGui::TextDisabled("Status: %s",ctx.loot->last_reason.c_str());
    }
}

static void DrawCameraContent(MenuContext& ctx) {
    Settings& s = *ctx.settings;
    const char* srch = ctx.search_buf;

    SectionHeader("Freecam");
    if (MatchSearch("Enable Freecam",srch)) ImGui::Checkbox("Enable Freecam",&s.camera.freecam.enabled);
    if (MatchSearch("Freecam Speed",srch)) ImGui::SliderFloat("Speed##fc",&s.camera.freecam.speed,1.0f,50.0f,"%.1f");
    if (MatchSearch("Boost Multiplier",srch)) ImGui::SliderFloat("Boost##fc",&s.camera.freecam.boost_multiplier,1.0f,20.0f,"%.1f");
    ImGui::TextDisabled("Toggle: F9  |  Hold Shift = boost");

    SectionHeader("Sky");
    static const char* sky_modes[]={"Original","No Sky","Custom"};
    if (MatchSearch("Sky Mode",srch)) ImGui::Combo("Sky Mode",&s.camera.sky.mode,sky_modes,3);
    if (s.camera.sky.mode==2) {
        if (MatchSearch("Sky Color",srch)) ImGui::ColorEdit4("Sky Color##sk",s.camera.sky.color);
        if (MatchSearch("Horizon Color",srch)) ImGui::ColorEdit4("Horizon Color##sk",s.camera.sky.horizon);
        if (MatchSearch("Brightness",srch)) ImGui::SliderFloat("Brightness##sk",&s.camera.sky.brightness,0.0f,4.0f,"%.2f");
        if (MatchSearch("Rotation",srch)) ImGui::SliderFloat("Rotation##sk",&s.camera.sky.rotation,-180.0f,180.0f,"%.1f");
        if (MatchSearch("Sun",srch)) ImGui::Checkbox("Sun Enabled",&s.camera.sky.sun_enabled);
    }

    SectionHeader("Fog");
    static const char* fog_modes[]={"Original","No Fog","Custom"};
    if (MatchSearch("Fog Mode",srch)) ImGui::Combo("Fog Mode",&s.camera.fog.mode,fog_modes,3);
    if (s.camera.fog.mode==2) {
        if (MatchSearch("Fog Density",srch)) ImGui::SliderFloat("Density##fg",&s.camera.fog.density,0.0001f,0.5f,"%.4f");
        if (MatchSearch("Fog Start",srch)) ImGui::SliderFloat("Start Dist##fg",&s.camera.fog.start_distance,0.0f,5000.0f,"%.0f");
        if (MatchSearch("Fog Opacity",srch)) ImGui::SliderFloat("Opacity##fg",&s.camera.fog.opacity,0.0f,1.0f,"%.2f");
        if (MatchSearch("Fog Color",srch)) ImGui::ColorEdit4("Fog Color##fg",s.camera.fog.color);
    }
}

static void DrawMiscContent(MenuContext& ctx) {
    Settings& s = *ctx.settings;
    const char* srch = ctx.search_buf;

    SectionHeader("Overlay");
    if (MatchSearch("Overlay FPS Limit",srch)) {
        ImGui::SliderInt("Overlay FPS Limit",&s.misc.overlay_fps,30,240);
        HelpTooltip("Caps the overlay frame rate (30-240). Default 125.");
    }
    if (MatchSearch("Performance HUD",srch)) ImGui::Checkbox("Performance HUD",&s.misc.perf_hud);
    if (MatchSearch("Draw Crosshair",srch)) ImGui::Checkbox("Draw Crosshair",&s.misc.draw_crosshair);
    if (MatchSearch("Draw Watermark",srch)) ImGui::Checkbox("Draw Watermark",&s.misc.draw_watermark);
    if (MatchSearch("Show Status Panel",srch)) ImGui::Checkbox("Show Status Panel",&s.misc.show_status);

    SectionHeader("Radar");
    if (MatchSearch("Radar",srch)) ImGui::Checkbox("Radar",&s.misc.radar_enabled);
    if (s.misc.radar_enabled)
        ImGui::SliderFloat("Radar Scale",&s.misc.radar_scale,0.5f,1.5f,"%.0f%%");

    SectionHeader("Mobile Control");
    if (MatchSearch("Mobile Control",srch)) {
        ImGui::Checkbox("Enable Mobile Control",&s.misc.mobile_enabled);
        HelpTooltip("HTTP server on LAN for phone control.");
        if (s.misc.mobile_enabled) {
            ImGui::SliderInt("Port##mob",&s.misc.mobile_port,1024,65535);
            if (ctx.mobile_running) {
                ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0.4f,1.0f,0.4f,1.0f));
                ImGui::Text("Running: %s",ctx.mobile_url.empty()?"...":ctx.mobile_url.c_str());
                ImGui::PopStyleColor();
            } else {
                ImGui::TextDisabled("Server not running.");
            }
        }
    }

    SectionHeader("Target Process");
    if (MatchSearch("Process Name",srch)) ImGui::InputText("Process",s.misc.process,sizeof(s.misc.process));
    if (MatchSearch("Writable Handle",srch)) {
        ImGui::Checkbox("Writable Handle",&s.misc.writable);
        HelpTooltip("Required for noclip, loot, freecam, sky writes. Reattach after changing.");
    }

    SectionHeader("World");
    if (MatchSearch("Max Entities",srch)) ImGui::SliderInt("Max Entities",&s.misc.max_entities,32,4096);
    if (MatchSearch("Model Height",srch)) ImGui::SliderFloat("Model Height",&s.misc.model_height,0.5f,5.0f,"%.2f");

    ImGui::Spacing();
    if (ImGui::Button("Reattach")) ctx.reattach_requested=true;
    ImGui::SameLine();
    if (ImGui::Button("Quit")) ctx.quit_requested=true;
}

static void DrawConfigContent(MenuContext& ctx) {
    const char* srch = ctx.search_buf;

    SectionHeader("Settings File");
    ImGui::TextDisabled("%s",ctx.settings_path.c_str());

    if (MatchSearch("Save Settings",srch)) {
        if (ImGui::Button("Save Settings")) {
            std::string err;
            if (rr::SaveSettings(ctx.settings_path,err)) ctx.last_message="settings saved";
            else ctx.last_message=err;
        }
    }
    ImGui::SameLine();
    if (MatchSearch("Load Settings",srch)) {
        if (ImGui::Button("Load Settings")) {
            std::string err;
            if (rr::LoadSettings(ctx.settings_path,err)) ctx.last_message="settings loaded";
            else ctx.last_message=err;
        }
    }

    SectionHeader("Offsets File");
    ImGui::TextDisabled("%s",ctx.offsets_path.c_str());
    if (MatchSearch("Save Offsets Template",srch)) {
        if (ImGui::Button("Save Offsets Template")) {
            std::string err;
            if (rr::SaveOffsetTemplate(ctx.offsets_path,err)) ctx.last_message="offsets template written";
            else ctx.last_message=err;
        }
        HelpTooltip("Writes fillable offsets.json with all offset keys.");
    }

    SectionHeader("Offset Table");
    const std::vector<std::string> desc=rr::DescribeOffsets();
    for (const std::string& line : desc) {
        if (MatchSearch(line.c_str(),srch))
            ImGui::TextDisabled("%s",line.c_str());
    }
}

} // namespace

void DrawMenu(MenuContext& ctx) {
    if (!ctx.settings) return;

    ApplyPurpleStyle();

    ImGui::SetNextWindowSize({620.0f,420.0f},ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({80.0f,80.0f},ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("robrun##main",nullptr,ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    // Ctrl+K search toggle
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl|ImGuiKey_K)) {
        ctx.search_open=!ctx.search_open;
        if (ctx.search_open) ImGui::SetKeyboardFocusHere();
        else ctx.search_buf[0]='\0';
    }
    if (ctx.search_open) {
        ImGui::PushStyleColor(ImGuiCol_FrameBg,ImVec4(0.18f,0.12f,0.30f,1.0f));
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##search","Search settings... (Ctrl+K)",ctx.search_buf,sizeof(ctx.search_buf));
        ImGui::PopStyleColor();
    }

    const float sidebar_w=120.0f;
    const ImVec2 avail=ImGui::GetContentRegionAvail();

    // sidebar
    ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0.07f,0.05f,0.12f,1.0f));
    if (ImGui::BeginChild("##sidebar",{sidebar_w,avail.y},false,ImGuiWindowFlags_NoScrollbar)) {
        ImGui::Spacing();
        for (int i=0;i<kCatCount;++i) {
            const bool sel=ctx.active_category==i;
            if (sel) {
                ImGui::PushStyleColor(ImGuiCol_Header,ImVec4(0.38f,0.18f,0.70f,0.90f));
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered,ImVec4(0.48f,0.24f,0.84f,0.90f));
                ImGui::PushStyleColor(ImGuiCol_HeaderActive,ImVec4(0.55f,0.28f,0.92f,1.0f));
            }
            char lbl[32];
            std::snprintf(lbl,sizeof(lbl),"%s %s##cat%d",kCats[i].icon,kCats[i].name,i);
            if (ImGui::Selectable(lbl,sel,ImGuiSelectableFlags_None,{sidebar_w-8.0f,28.0f}))
                ctx.active_category=i;
            if (sel) ImGui::PopStyleColor(3);
            ImGui::Spacing();
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::SameLine();

    // content pane
    ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0.09f,0.07f,0.14f,0.0f));
    if (ImGui::BeginChild("##content",{0,avail.y},false)) {
        switch (ctx.active_category) {
            case 0: DrawEspContent(ctx); break;
            case 1: DrawAimbotContent(ctx); break;
            case 2: DrawMovementContent(ctx); break;
            case 3: DrawLootContent(ctx); break;
            case 4: DrawCameraContent(ctx); break;
            case 5: DrawMiscContent(ctx); break;
            case 6: DrawConfigContent(ctx); break;
            default: break;
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::End();
}

void DrawStatusPanel(const MenuContext& ctx) {
    if (!ctx.settings||!ctx.settings->misc.show_status||!ctx.world) return;
    const std::vector<std::string>& status=ctx.world->Status();
    if (status.empty()&&ctx.last_message.empty()) return;

    const float pad=8.0f;
    const ImGuiIO& io=ImGui::GetIO();
    ImGui::SetNextWindowPos({pad,io.DisplaySize.y-pad},ImGuiCond_Always,{0.0f,1.0f});
    ImGui::SetNextWindowBgAlpha(0.60f);
    ImGuiWindowFlags flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoInputs|
        ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoNav|
        ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##status",nullptr,flags)) {
        for (const std::string& line : status)
            ImGui::TextDisabled("%s",line.c_str());
        if (!ctx.last_message.empty())
            ImGui::TextColored({0.72f,0.46f,1.0f,1.0f},"%s",ctx.last_message.c_str());
    }
    ImGui::End();
}

void DrawWatermark(const MenuContext& ctx, float fps) {
    if (!ctx.settings||!ctx.settings->misc.draw_watermark) return;
    const ImGuiIO& io=ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x-10.0f,10.0f},ImGuiCond_Always,{1.0f,0.0f});
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGuiWindowFlags flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoInputs|
        ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoNav|
        ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##wm",nullptr,flags)) {
        ImGui::TextColored({0.68f,0.40f,1.00f,1.0f},"robrun");
        char buf[32];
        std::snprintf(buf,sizeof(buf),"%.0f fps",fps);
        ImGui::TextDisabled("%s",buf);
        if (ctx.settings->misc.perf_hud&&ctx.world) {
            char hud[80];
            std::snprintf(hud,sizeof(hud),"ents: %d  res: %.0fx%.0f",
                static_cast<int>(ctx.world->Entities().size()),
                io.DisplaySize.x,io.DisplaySize.y);
            ImGui::TextDisabled("%s",hud);
        }
    }
    ImGui::End();
}

void DrawCrosshair(int width, int height) {
    ImDrawList* fg=ImGui::GetForegroundDrawList();
    const float cx=static_cast<float>(width)*0.5f;
    const float cy=static_cast<float>(height)*0.5f;
    const ImU32 col=IM_COL32(255,255,255,220);
    fg->AddLine({cx-12,cy},{cx-4,cy},col,1.5f);
    fg->AddLine({cx+4,cy},{cx+12,cy},col,1.5f);
    fg->AddLine({cx,cy-12},{cx,cy-4},col,1.5f);
    fg->AddLine({cx,cy+4},{cx,cy+12},col,1.5f);
}

// Weak definitions: present_hook.cpp overrides these in the internal build.
__attribute__((weak)) bool MenuOpen() { return MenuOpen_s; }
__attribute__((weak)) void SetMenuOpen(bool v) { MenuOpen_s=v; }

} // namespace rr
