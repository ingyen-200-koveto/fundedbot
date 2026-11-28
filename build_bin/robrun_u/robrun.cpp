// TripleSW — Rob Run External (Unity IL2CPP) over NaCoreFilter driver.
// Built by Olivia — https://discord.gg/ojailbreaks
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <sstream>

#include "sc_client.h"
#include "offsets.h"
#include "sigs.h"

// ============================================================
// Config
// ============================================================
enum AimPriority { AP_CLOSEST_CROSS=0, AP_LOWEST_HP, AP_CLOSEST_DIST };
enum BoxStyle    { BS_FULL=0, BS_CORNER };
enum HpPlace     { HP_LEFT=0, HP_RIGHT, HP_TOP, HP_BOTTOM };
enum SkyMode     { SKY_ORIG=0, SKY_NONE, SKY_CUSTOM };
enum FogMode     { FOG_ORIG=0, FOG_NONE, FOG_CUSTOM };

struct Cfg {
  // ---- Weaponry / Aimbot ----
  bool  aim_enabled        = true;
  bool  aim_key_enabled    = true;
  int   aim_key            = VK_RBUTTON;   // Right Mouse
  int   aim_key_delay      = 1;            // ticks
  int   aim_priority       = AP_CLOSEST_CROSS;
  int   aim_max_dist       = 184;          // meters
  bool  aim_stick_target   = true;
  bool  aim_target_nonvis  = false;
  bool  aim_skip_knocked   = true;
  bool  aim_skip_civilians = true;
  bool  aim_target_cops    = true;
  bool  aim_target_clan    = true;
  bool  aim_teammate_auto  = true;
  bool  aim_glass_vis_fix  = true;
  bool  aim_camera_only    = true;
  bool  aim_silent         = false;
  int   aim_speed          = 60;
  int   aim_assist         = 55;
  bool  aim_no_spread      = false;
  bool  aim_no_recoil      = false;
  bool  aim_fov_circle     = true;
  bool  aim_fov_dynamic    = false;
  bool  aim_target_line    = false;
  int   aim_radius         = 46;
  int   aim_smoothing      = 4;           // 1 = lock, 2-20 softens

  // ---- Visuals / Players ----
  bool  esp_enabled   = true;
  bool  esp_box       = true;
  int   esp_box_style = BS_FULL;
  bool  esp_skeleton  = false;
  bool  esp_joint_dots= true;
  bool  esp_name      = true;
  bool  esp_hp        = true;
  int   esp_hp_place  = HP_LEFT;
  bool  esp_distance  = true;
  bool  esp_weapon    = true;
  bool  esp_armor     = true;
  bool  esp_snaplines = false;
  bool  esp_hide_dead = true;
  bool  esp_knocked_lbl = true;
  bool  esp_low_hp_warn = true;
  int   esp_low_hp_th  = 30;
  bool  role_show_police   = true;
  bool  role_show_criminal = true;
  bool  role_show_civilian = true;
  bool  role_show_other    = true;
  int   esp_range_player = 1000;
  int   esp_range_name   = 300;
  int   esp_range_weapon = 150;

  // ---- Visuals / Screen ----
  int   esp_text_size    = 13;
  bool  esp_text_outline = true;
  int   overlay_fps      = 125;
  bool  perf_hud         = true;
  bool  second_screen    = false;
  int   second_screen_idx= 1;

  // ---- Visuals / Items (loot) ----
  bool  loot_enabled      = true;
  bool  loot_fast_reveal  = false;
  int   loot_reveal_speed = 1;
  bool  fence_cash_esp    = true;
  int   loot_min_value    = 0;
  bool  loot_hide_unpriced= false;
  int   esp_range_loot    = 250;
  int   esp_range_vehicle = 400;
  char  loot_search[64]   = {};
  bool  loot_search_active= false;
  bool  world_vehicles    = false;
  bool  world_containers  = false;

  // ---- Visuals / Widgets ----
  bool  radar_enabled = true;
  int   radar_scale   = 100;        // 50..150 %
  int   radar_range   = 200;
  bool  player_list   = true;
  bool  player_list_clan = true;
  bool  mannequin_preview = true;

  // ---- Visuals / Crosshair ----
  bool  cross_enabled = false;
  int   cross_size    = 10;

  // ---- Visuals / Homesteads ----
  bool  home_doors        = false;
  bool  home_safes        = false;
  bool  home_alarms       = false;

  // ---- Miscellaneous ----
  bool  noclip        = false;
  int   noclip_speed  = 600;
  bool  freecam       = false;
  int   freecam_speed = 1200;
  bool  bhop          = false;
  bool  cheatmodel_flip = false;
  bool  autoaim_native  = false;
  // sky
  int   sky_mode      = SKY_ORIG;
  float sky_color[3]  = { 0.40f, 0.65f, 0.95f };
  int   sky_bright_p  = 100;
  int   sky_horiz_p   = 50;
  int   sky_rot       = 0;
  int   sun_pitch     = 45;
  int   sun_yaw       = 90;
  // fog
  int   fog_mode      = FOG_ORIG;
  int   fog_density_p = 30;
  int   fog_start     = 500;
  int   fog_opacity_p = 70;
  float fog_color[3]  = { 0.55f, 0.60f, 0.70f };

  // ---- Mobile ----
  bool  mobile_enabled = false;
  int   mobile_port    = 8787;

  // ---- Keys ----
  int   key_menu     = VK_F1;
  int   key_exit     = VK_END;
  int   key_freecam  = VK_F9;
  int   key_search_mod = VK_CONTROL;
  int   key_search     = 'K';
} cfg;

static std::atomic<bool> g_run{true};
static std::atomic<bool> g_menu_open{true};
static std::atomic<bool> g_attached{false};
static std::atomic<float> g_fps{0}, g_snap_ms{0};
static DWORD   g_pid = 0;
static UINT64  g_base = 0;
static UINT64  g_battle_model = 0;

// ============================================================
// Math
// ============================================================
struct V3 { float x,y,z;
  V3 operator-(const V3&o)const{return{x-o.x,y-o.y,z-o.z};}
  V3 operator+(const V3&o)const{return{x+o.x,y+o.y,z+o.z};}
  float len()const{return sqrtf(x*x+y*y+z*z);}
};
struct V2 { float x,y; };

// ============================================================
// Scanner
// ============================================================
static std::vector<int> parse_pattern(const char* s) {
  std::vector<int> out; std::istringstream is(s); std::string t;
  while (is >> t) {
    if (t == "?" || t == "??") out.push_back(-1);
    else out.push_back((int)std::stoul(t, nullptr, 16));
  }
  return out;
}
static size_t find_pattern(const uint8_t* buf, size_t len, const std::vector<int>& p) {
  if (p.empty() || p.size() > len) return SIZE_MAX;
  for (size_t i = 0; i + p.size() <= len; ++i) {
    bool ok = true;
    for (size_t j = 0; j < p.size(); ++j) {
      if (p[j] == -1) continue;
      if (buf[i+j] != (uint8_t)p[j]) { ok = false; break; }
    }
    if (ok) return i;
  }
  return SIZE_MAX;
}
static DWORD find_pid_by_name(const wchar_t* name) {
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  PROCESSENTRY32W pe{ sizeof pe }; DWORD pid = 0;
  if (snap != INVALID_HANDLE_VALUE) {
    if (Process32FirstW(snap, &pe))
      do { if (_wcsicmp(pe.szExeFile, name) == 0) { pid = pe.th32ProcessID; break; } }
      while (Process32NextW(snap, &pe));
    CloseHandle(snap);
  }
  if (pid) return pid;
  DWORD pids[4096], cb = 0;
  if (!EnumProcesses(pids, sizeof pids, &cb)) return 0;
  DWORD n = cb / sizeof(DWORD);
  for (DWORD i = 0; i < n; ++i) {
    if (!pids[i]) continue;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[i]);
    if (!p) continue;
    wchar_t path[MAX_PATH] = {}; DWORD sz = MAX_PATH;
    if (QueryFullProcessImageNameW(p, 0, path, &sz)) {
      wchar_t* nm = wcsrchr(path, L'\\'); nm = nm ? nm+1 : path;
      if (_wcsicmp(nm, name) == 0) { CloseHandle(p); return pids[i]; }
    }
    CloseHandle(p);
  }
  return 0;
}
static bool resolve_battle_model() {
  if (!g_pid) return false;
  g_base = NaGetBase(g_pid);
  if (!g_base) return false;
  uint8_t dos[64]; if (!NaRead(g_pid, g_base, sizeof dos, dos)) return false;
  if (dos[0] != 'M' || dos[1] != 'Z') return false;
  uint32_t e_lfanew = *(uint32_t*)(dos + 0x3C);
  uint8_t nt[0x108]; if (!NaRead(g_pid, g_base + e_lfanew, sizeof nt, nt)) return false;
  uint32_t SizeOfImage = *(uint32_t*)(nt + 4 + 20 + 56);
  if (SizeOfImage < 0x1000 || SizeOfImage > 0x40000000) return false;
  constexpr size_t CHUNK = 16 * 1024 * 1024;
  std::vector<uint8_t> buf(CHUNK);
  for (auto& pat : sig::Game_TypeInfo) {
    auto needle = parse_pattern(pat.pattern);
    for (uint64_t off = 0; off < SizeOfImage; off += CHUNK - 32) {
      size_t n = (SizeOfImage - off < CHUNK) ? (size_t)(SizeOfImage - off) : CHUNK;
      if (!NaRead(g_pid, g_base + off, (UINT32)n, buf.data())) continue;
      size_t hit = find_pattern(buf.data(), n, needle);
      if (hit == SIZE_MAX) continue;
      uint64_t sig_addr = g_base + off + hit;
      int32_t rel = *(int32_t*)(buf.data() + hit + pat.disp_off);
      uint64_t abs = sig_addr + pat.inst_len + (int64_t)rel;
      uint64_t gameptr = NaRead<uint64_t>(g_pid, abs);
      if (!gameptr) continue;
      uint8_t probe[0x200];
      if (!NaRead(g_pid, gameptr, sizeof probe, probe)) continue;
      for (size_t i = 0x10; i < sizeof probe; i += 8) {
        uint64_t cand = *(uint64_t*)(probe + i);
        if (cand < 0x10000 || cand > 0x7FFFFFFFFFFF) continue;
        uint64_t be = NaRead<uint64_t>(g_pid, cand + off::BattleModel::BattleEntitiesModel);
        if (be < 0x10000 || be > 0x7FFFFFFFFFFF) continue;
        uint64_t pl = NaRead<uint64_t>(g_pid, be + off::BattleEntitiesModel::Player);
        if (pl < 0x10000 || pl > 0x7FFFFFFFFFFF) continue;
        g_battle_model = cand;
        return true;
      }
    }
  }
  return false;
}

// ============================================================
// Snapshot
// ============================================================
enum RoleKind { RK_OTHER=0, RK_POLICE, RK_CRIMINAL, RK_CIVILIAN };
struct Entity { uint64_t actor{}; V3 pos{}, head{}; int hp=100; int role=RK_OTHER; std::string name; bool knocked=false; bool valid=false; };
struct View   { V3 pos; float yaw, pitch, fov; int w=1920, h=1080; };
static std::vector<Entity> g_ents;
static View g_view;

static bool read_world_entities(uint64_t bm, std::vector<Entity>& out) {
  uint64_t be = NaRead<uint64_t>(g_pid, bm + off::BattleModel::BattleEntitiesModel);
  if (!be) return false;
  uint64_t we = NaRead<uint64_t>(g_pid, be + off::BattleEntitiesModel::worldEntitiesModel);
  if (!we) return false;
  uint64_t list = NaRead<uint64_t>(g_pid, we + off::WorldEntitiesModel::BattleCharacters);
  if (!list) return false;
  uint64_t arr = NaRead<uint64_t>(g_pid, list + 0x10);
  int32_t  cnt = NaRead<int32_t >(g_pid, list + 0x18);
  if (cnt <= 0 || cnt > 256) return false;
  out.clear(); out.reserve((size_t)cnt);
  for (int i = 0; i < cnt; ++i) {
    uint64_t ch = NaRead<uint64_t>(g_pid, arr + 0x20 + i*8);
    if (!ch) continue;
    Entity e{}; e.actor = ch;
    uint64_t tr = NaRead<uint64_t>(g_pid, ch + off::BattleCharacterModel::Transform);
    if (tr) {
      e.pos.x = NaRead<float>(g_pid, tr + off::CharacterTransformModel::X);
      e.pos.y = NaRead<float>(g_pid, tr + off::CharacterTransformModel::Y);
      e.pos.z = NaRead<float>(g_pid, tr + off::CharacterTransformModel::Z);
    }
    uint64_t pm = NaRead<uint64_t>(g_pid, ch + off::BattleCharacterModel::PrivateModel);
    if (pm) {
      uint64_t hm = NaRead<uint64_t>(g_pid, pm + 0x1A8);
      if (hm) e.hp = NaRead<int32_t>(g_pid, hm + off::HealthModel::health);
    }
    uint64_t dd = NaRead<uint64_t>(g_pid, ch + off::BattleCharacterModel::IsDead);
    if (dd && NaRead<uint8_t>(g_pid, dd + 0x10) != 0) continue;
    uint64_t kd = NaRead<uint64_t>(g_pid, ch + off::BattleCharacterModel::KnockoutModel);
    if (kd) e.knocked = NaRead<uint8_t>(g_pid, kd + 0x10) != 0;
    uint64_t rm = NaRead<uint64_t>(g_pid, ch + off::BattleCharacterModel::Role);
    if (rm) {
      uint8_t r = NaRead<uint8_t>(g_pid, rm + 0x10);
      e.role = (r == 0) ? RK_CIVILIAN : (r == 1) ? RK_POLICE : (r == 2) ? RK_CRIMINAL : RK_OTHER;
    }
    e.head = { e.pos.x, e.pos.y + 1.7f, e.pos.z };
    e.valid = true;
    out.push_back(std::move(e));
  }
  return true;
}
static bool read_view(uint64_t bm, View& v) {
  uint64_t cam = NaRead<uint64_t>(g_pid, bm + off::BattleModel::BattleCameraModel);
  if (!cam) return false;
  v.pos.x = NaRead<float>(g_pid, cam + off::BattleCameraModel::Position + 0);
  v.pos.y = NaRead<float>(g_pid, cam + off::BattleCameraModel::Position + 4);
  v.pos.z = NaRead<float>(g_pid, cam + off::BattleCameraModel::Position + 8);
  float ox = NaRead<float>(g_pid, cam + off::BattleCameraModel::Orientation + 0);
  float oy = NaRead<float>(g_pid, cam + off::BattleCameraModel::Orientation + 4);
  v.yaw = oy; v.pitch = ox; v.fov = 75.f;
  return true;
}
static bool wts(const View& v, const V3& w, V2& out) {
  float sy=sinf(v.yaw*0.0174533f), cy=cosf(v.yaw*0.0174533f);
  float sp=sinf(v.pitch*0.0174533f), cp=cosf(v.pitch*0.0174533f);
  V3 fwd{cp*sy, sp, cp*cy};
  V3 right{cy, 0, -sy};
  V3 up{-sp*sy, cp, -sp*cy};
  V3 d = w - v.pos;
  float xf = d.x*fwd.x + d.y*fwd.y + d.z*fwd.z;
  if (xf < 0.5f) return false;
  float xr = d.x*right.x + d.y*right.y + d.z*right.z;
  float xu = d.x*up.x    + d.y*up.y    + d.z*up.z;
  float sw = v.w*0.5f, sh = v.h*0.5f;
  float sfov = sw / tanf(v.fov*0.5f*0.0174533f);
  out.x = sw + xr*sfov/xf;
  out.y = sh - xu*sfov/xf;
  return out.x>=0 && out.y>=0 && out.x<=v.w && out.y<=v.h;
}
static void flip_native_cheats() {
  if (!g_battle_model) return;
  if (cfg.cheatmodel_flip) {
    uint64_t cm = NaRead<uint64_t>(g_pid, g_battle_model + off::BattleModel::CheatModel);
    if (cm) { uint8_t one = 1; NaWrite(g_pid, cm + 0x10, (UINT32)1, &one); }
  }
  if (cfg.autoaim_native) {
    uint64_t am = NaRead<uint64_t>(g_pid, g_battle_model + off::BattleModel::AutoAimIntentionModel);
    if (am) { uint8_t one = 1; NaWrite(g_pid, am + 0x10, (UINT32)1, &one); }
  }
}

// ============================================================
// Input
// ============================================================
static bool khold(int v){ return (GetAsyncKeyState(v) & 0x8000) != 0; }
static void mmove(int dx, int dy) { INPUT i{}; i.type=INPUT_MOUSE; i.mi.dx=dx; i.mi.dy=dy; i.mi.dwFlags=MOUSEEVENTF_MOVE; SendInput(1,&i,sizeof i); }

static bool role_visible_cfg(int r) {
  switch (r) { case RK_POLICE: return cfg.role_show_police;
               case RK_CRIMINAL: return cfg.role_show_criminal;
               case RK_CIVILIAN: return cfg.role_show_civilian;
               default: return cfg.role_show_other; }
}

static void do_aim() {
  if (!cfg.aim_enabled) return;
  if (cfg.aim_key_enabled && !khold(cfg.aim_key)) return;
  const Entity* best = nullptr;
  float bf = (float)cfg.aim_radius / (float)(g_view.h*0.5f) * (g_view.fov*0.5f);
  float cx = g_view.w*0.5f, cyn = g_view.h*0.5f;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    if (cfg.aim_skip_knocked && e.knocked) continue;
    if (cfg.aim_skip_civilians && e.role == RK_CIVILIAN) continue;
    if (!role_visible_cfg(e.role)) continue;
    V2 s; if (!wts(g_view, e.head, s)) continue;
    float dx = s.x-cx, dy = s.y-cyn;
    float ang = sqrtf(dx*dx+dy*dy)/(g_view.h*0.5f)*(g_view.fov*0.5f);
    if (ang < bf) { bf = ang; best = &e; }
  }
  if (!best) return;
  V2 s; if (!wts(g_view, best->head, s)) return;
  int mx, my;
  if (cfg.aim_silent) { mx = (int)(s.x - cx); my = (int)(s.y - cyn); }
  else {
    float sm = cfg.aim_smoothing <= 1 ? 1.f : (float)cfg.aim_smoothing;
    mx = (int)((s.x-cx)/sm); my = (int)((s.y-cyn)/sm);
  }
  if (mx || my) mmove(mx, my);
}

static void worker() {
  using namespace std::chrono_literals;
  while (g_run.load()) {
    if (!g_attached) { std::this_thread::sleep_for(500ms); continue; }
    auto t0 = std::chrono::steady_clock::now();
    read_view(g_battle_model, g_view);
    std::vector<Entity> ents;
    if (read_world_entities(g_battle_model, ents)) g_ents = std::move(ents);
    do_aim();
    flip_native_cheats();
    auto t1 = std::chrono::steady_clock::now();
    float ms = std::chrono::duration<float, std::milli>(t1 - t0).count();
    g_snap_ms = ms; g_fps = 1000.f / (ms < 1.f ? 1.f : ms);
    std::this_thread::sleep_for(5ms);
  }
}

// ============================================================
// GDI base
// ============================================================
static HWND g_hwnd; static HDC g_memDC; static HBITMAP g_memBmp;
static int g_w, g_h;
static HFONT g_f_title, g_f_tab, g_f_body, g_f_sm;
static POINT g_mouse{};
static bool  g_mdown=false, g_mprev=false, g_mclick=false;
static bool  g_last_menu_state = false;

// ---- Palette: Fekete + Neon Kék ----
static const COLORREF C_BG         = RGB(6,8,14);
static const COLORREF C_PANEL      = RGB(14,18,26);
static const COLORREF C_PANEL2     = RGB(18,22,32);
static const COLORREF C_SIDEBAR    = RGB(10,14,22);
static const COLORREF C_SIDE_ACT   = RGB(14,36,80);
static const COLORREF C_BORDER     = RGB(30,40,56);
static const COLORREF C_DIV        = RGB(24,30,44);
static const COLORREF C_TEXT       = RGB(232,238,248);
static const COLORREF C_TEXT_DIM   = RGB(120,134,160);
static const COLORREF C_NEON       = RGB(50,160,255);
static const COLORREF C_NEON_DARK  = RGB(20,90,200);
static const COLORREF C_POLICE     = RGB(80,160,255);
static const COLORREF C_CRIM       = RGB(255,80,80);
static const COLORREF C_CIVIL      = RGB(180,240,180);
static const COLORREF C_OTHER      = RGB(190,190,190);
static const COLORREF C_WARN       = RGB(255,170,60);

// drawing primitives
static void fill_rect(HDC dc, int x, int y, int w, int h, COLORREF c) { RECT r{x,y,x+w,y+h}; HBRUSH b=CreateSolidBrush(c); FillRect(dc,&r,b); DeleteObject(b); }
static void stroke_rect(HDC dc, int x, int y, int w, int h, COLORREF c, int t=1) {
  HPEN p=CreatePen(PS_SOLID,t,c); HGDIOBJ op=SelectObject(dc,p); HGDIOBJ ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
  Rectangle(dc,x,y,x+w,y+h); SelectObject(dc,op); SelectObject(dc,ob); DeleteObject(p);
}
static void draw_line(HDC dc, int x1,int y1,int x2,int y2,COLORREF c,int t=1) {
  HPEN p=CreatePen(PS_SOLID,t,c); HGDIOBJ op=SelectObject(dc,p);
  MoveToEx(dc,x1,y1,nullptr); LineTo(dc,x2,y2); SelectObject(dc,op); DeleteObject(p);
}
static void draw_text(HDC dc, int x, int y, COLORREF c, const char* s, HFONT f) {
  HGDIOBJ of = SelectObject(dc,f); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,c);
  TextOutA(dc,x,y,s,(int)strlen(s)); SelectObject(dc,of);
}
static int text_w(HDC dc, const char* s, HFONT f) {
  HGDIOBJ of = SelectObject(dc,f);
  SIZE sz{}; GetTextExtentPoint32A(dc, s, (int)strlen(s), &sz);
  SelectObject(dc,of); return sz.cx;
}
static void draw_circle(HDC dc, int cx, int cy, int r, COLORREF c) {
  HPEN p=CreatePen(PS_SOLID,1,c); HGDIOBJ op=SelectObject(dc,p); HGDIOBJ ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
  Ellipse(dc,cx-r,cy-r,cx+r,cy+r); SelectObject(dc,op); SelectObject(dc,ob); DeleteObject(p);
}
static void fill_circle(HDC dc, int cx, int cy, int r, COLORREF c) {
  HBRUSH b = CreateSolidBrush(c); HGDIOBJ ob = SelectObject(dc, b);
  HPEN p = CreatePen(PS_SOLID, 1, c); HGDIOBJ op = SelectObject(dc, p);
  Ellipse(dc, cx-r, cy-r, cx+r, cy+r);
  SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(p); DeleteObject(b);
}
static bool point_in(POINT p, int x, int y, int w, int h) { return p.x >= x && p.x < x+w && p.y >= y && p.y < y+h; }
static bool click_in(int x, int y, int w, int h) { return g_mclick && point_in(g_mouse, x, y, w, h); }

// ---------- widgets ----------
static int W_toggle(HDC dc, int x, int y, int w, const char* label, bool* v) {
  int kh = 22;
  if (click_in(x, y-2, w, kh+6)) *v = !*v;
  draw_text(dc, x, y, C_TEXT, label, g_f_body);
  int bx = x + w - 34, by = y + 2;
  fill_rect(dc, bx, by, 34, 18, *v ? C_NEON_DARK : RGB(45,50,62));
  stroke_rect(dc, bx, by, 34, 18, *v ? C_NEON : RGB(70,80,96), 1);
  int kx = *v ? bx + 18 : bx + 2;
  fill_circle(dc, kx + 7, by + 9, 7, C_TEXT);
  return y + 26;
}
static int W_checkbox(HDC dc, int x, int y, const char* label, bool* v, int w = 260) {
  int box = 16;
  if (click_in(x, y-2, w, box+6)) *v = !*v;
  draw_text(dc, x, y, C_TEXT, label, g_f_body);
  int bx = x + w - box;
  stroke_rect(dc, bx, y+1, box, box, *v ? C_NEON : C_BORDER, 1);
  if (*v) {
    fill_rect(dc, bx+2, y+3, box-4, box-4, C_NEON);
    draw_line(dc, bx+4, y+9,  bx+7,  y+12, RGB(10,14,18), 2);
    draw_line(dc, bx+7, y+12, bx+13, y+5,  RGB(10,14,18), 2);
  }
  return y + 24;
}
static int W_slider(HDC dc, int x, int y, int w, const char* label, int* val, int mn, int mx, const char* unit="") {
  char rbuf[48]; snprintf(rbuf, sizeof rbuf, "%d%s", *val, unit);
  draw_text(dc, x, y, C_TEXT, label, g_f_body);
  int rw = text_w(dc, rbuf, g_f_sm);
  draw_text(dc, x + w - rw, y, C_NEON, rbuf, g_f_sm);
  int by = y + 20, h = 6;
  if (g_mdown && point_in(g_mouse, x, by-6, w, h+12)) {
    int rel = g_mouse.x - x; if (rel < 0) rel = 0; if (rel > w) rel = w;
    *val = mn + (mx - mn) * rel / w;
  }
  fill_rect(dc, x, by, w, h, RGB(30,36,48));
  int fw = w * (*val - mn) / (mx > mn ? (mx - mn) : 1);
  if (fw < 0) fw = 0; if (fw > w) fw = w;
  fill_rect(dc, x, by, fw, h, C_NEON);
  fill_circle(dc, x + fw, by + h/2, 5, C_TEXT);
  return y + 32;
}
static int W_dropdown(HDC dc, int x, int y, int w, const char* label, const char* value) {
  draw_text(dc, x, y, C_TEXT, label, g_f_body);
  int bw = 170, by = y + 2, bh = 22;
  int bx = x + w - bw;
  stroke_rect(dc, bx, by, bw, bh, C_BORDER, 1);
  fill_rect(dc, bx+1, by+1, bw-2, bh-2, C_PANEL2);
  draw_text(dc, bx + 8, by + 3, C_TEXT, value, g_f_sm);
  draw_line(dc, bx + bw - 14, by + 9,  bx + bw - 10, by + 13, C_NEON, 2);
  draw_line(dc, bx + bw - 10, by + 13, bx + bw - 6,  by + 9,  C_NEON, 2);
  return y + bh + 6;
}
static int W_keybind(HDC dc, int x, int y, int w, const char* label, int vk);
static const char* key_name(int vk) {
  switch (vk) {
    case 0x01: return "Left Mouse"; case 0x02: return "Right Mouse";
    case 0x04: return "Middle Mouse"; case 0x05: return "Mouse 4"; case 0x06: return "Mouse 5";
    case VK_SHIFT: return "Shift"; case VK_CONTROL: return "Ctrl"; case VK_MENU: return "Alt";
    case VK_INSERT: return "Insert"; case VK_END: return "End"; case VK_HOME: return "Home";
    case VK_F1: return "F1"; case VK_F2: return "F2"; case VK_F3: return "F3"; case VK_F4: return "F4";
    case VK_F5: return "F5"; case VK_F6: return "F6"; case VK_F7: return "F7"; case VK_F8: return "F8";
    case VK_F9: return "F9"; case VK_F10: return "F10"; case VK_F11: return "F11"; case VK_F12: return "F12";
  }
  static char b[8]; snprintf(b,sizeof b, "0x%02X", vk); return b;
}
static int W_keybind(HDC dc, int x, int y, int w, const char* label, int vk) {
  draw_text(dc, x, y, C_TEXT, label, g_f_body);
  const char* kn = key_name(vk);
  int kw = text_w(dc, kn, g_f_sm) + 16;
  int bx = x + w - kw, by = y - 1, bh = 20;
  fill_rect(dc, bx, by, kw, bh, C_SIDE_ACT);
  stroke_rect(dc, bx, by, kw, bh, C_NEON_DARK, 1);
  draw_text(dc, bx + 8, by + 2, C_NEON, kn, g_f_sm);
  return y + 24;
}
static int W_header(HDC dc, int x, int y, const char* label) {
  draw_text(dc, x, y, C_TEXT_DIM, label, g_f_tab);
  return y + 24;
}

// ============================================================
// Sidebar & tabs
// ============================================================
enum Page {
  PG_WEAPONRY = 0,
  PG_VIS_PLAYERS, PG_VIS_SCREEN, PG_VIS_ITEMS, PG_VIS_WIDGETS, PG_VIS_CROSSHAIR, PG_VIS_HOMESTEADS,
  PG_MISC, PG_CONFIG,
  PG_COUNT
};
static int g_page = PG_WEAPONRY;
static bool g_visuals_expanded = true;
static bool g_misc_expanded = false;

struct SidebarItem { const char* label; int page; int indent; bool* expand; const char* parent_group; };

static void draw_sidebar(HDC dc, int x, int y, int w, int h) {
  fill_rect(dc, x, y, w, h, C_SIDEBAR);
  draw_line(dc, x + w - 1, y, x + w - 1, y + h, C_DIV, 1);

  // Title
  draw_text(dc, x + 16, y + 18, C_NEON, "TripleSW", g_f_title);
  draw_text(dc, x + 16, y + 46, C_TEXT_DIM, "Rob Run External", g_f_sm);

  int iy = y + 90;
  auto draw_top = [&](const char* label, bool* expand, bool active, int& out_y, int page_if_no_sub) {
    int H = 36;
    bool over = point_in(g_mouse, x + 8, iy, w - 16, H);
    if (active) fill_rect(dc, x + 8, iy, w - 16, H, C_SIDE_ACT);
    // dot icon
    fill_circle(dc, x + 24, iy + H/2, 4, active ? C_NEON : C_TEXT_DIM);
    draw_text(dc, x + 40, iy + 10, active ? C_NEON : (over ? C_TEXT : C_TEXT_DIM), label, g_f_body);
    if (expand) {
      const char* ch = *expand ? "v" : ">";
      draw_text(dc, x + w - 24, iy + 10, over ? C_TEXT : C_TEXT_DIM, ch, g_f_sm);
      if (click_in(x + 8, iy, w - 16, H)) *expand = !*expand;
    } else if (click_in(x + 8, iy, w - 16, H)) {
      g_page = page_if_no_sub;
    }
    iy += H;
    out_y = iy;
  };
  int tmp;
  // Weaponry
  draw_top("Weaponry", nullptr, g_page == PG_WEAPONRY, tmp, PG_WEAPONRY);
  // Visuals (expandable)
  draw_top("Visuals", &g_visuals_expanded, (g_page >= PG_VIS_PLAYERS && g_page <= PG_VIS_HOMESTEADS), tmp, PG_VIS_PLAYERS);
  if (g_visuals_expanded) {
    const char* subs[] = { "Players", "Screen", "Items", "Widgets", "Crosshair", "Homesteads" };
    int pg_base = PG_VIS_PLAYERS;
    for (int i = 0; i < 6; ++i) {
      int H = 26;
      bool over = point_in(g_mouse, x + 8, iy, w - 16, H);
      bool active = g_page == pg_base + i;
      if (active) fill_rect(dc, x + 46, iy + 3, 2, H - 6, C_NEON);
      draw_text(dc, x + 56, iy + 5, active ? C_NEON : (over ? C_TEXT : C_TEXT_DIM), subs[i], g_f_body);
      if (click_in(x + 8, iy, w - 16, H)) g_page = pg_base + i;
      iy += H;
    }
  }
  // Miscellaneous
  draw_top("Miscellaneous", nullptr, g_page == PG_MISC, tmp, PG_MISC);
  // Configuration
  draw_top("Configuration", nullptr, g_page == PG_CONFIG, tmp, PG_CONFIG);

  // Attached status at bottom
  int sy = y + h - 70;
  draw_line(dc, x + 16, sy, x + w - 16, sy, C_DIV, 1);
  const char* st; COLORREF sc;
  if (!g_attached.load()) { st = "DRIVER NOT LOADED"; sc = C_CRIM; }
  else if (!g_battle_model) { st = "resolving ..."; sc = C_WARN; }
  else { st = "LIVE"; sc = C_CIVIL; }
  draw_text(dc, x + 16, sy + 10, C_TEXT_DIM, "status", g_f_sm);
  draw_text(dc, x + 16, sy + 28, sc, st, g_f_body);
}

// ============================================================
// Pages (right panel)
// ============================================================
static const char* aim_prio_text() {
  const char* a[] = { "Closest To Crosshair", "Lowest Health", "Closest Distance" };
  return a[cfg.aim_priority % 3];
}
static const char* sky_mode_text() { const char* a[] = {"Original","No sky","Custom"}; return a[cfg.sky_mode%3]; }
static const char* fog_mode_text() { const char* a[] = {"Original","No fog","Custom"}; return a[cfg.fog_mode%3]; }
static const char* box_style_text(){ const char* a[] = {"Full rectangles","Corner boxes"}; return a[cfg.esp_box_style%2]; }
static const char* hp_place_text() { const char* a[] = {"Left","Right","Top","Bottom"}; return a[cfg.esp_hp_place%4]; }

// draw a simple mannequin preview (right side, floating)
static void draw_mannequin_preview(HDC dc, int px, int py) {
  int pw = 200, ph = 270;
  fill_rect(dc, px, py, pw, ph, C_PANEL);
  stroke_rect(dc, px, py, pw, ph, C_BORDER, 1);
  draw_text(dc, px + 14, py + 10, C_TEXT, "ESP Preview", g_f_body);
  draw_text(dc, px + pw - 36, py + 10, C_NEON, "Cop", g_f_sm);
  // mannequin
  int cx = px + pw/2, cy = py + 40;
  // head
  draw_circle(dc, cx, cy + 20, 14, C_NEON);
  // body
  draw_line(dc, cx, cy + 34, cx, cy + 110, C_NEON, 2);
  // arms
  draw_line(dc, cx, cy + 50, cx - 24, cy + 90, C_NEON, 2);
  draw_line(dc, cx, cy + 50, cx + 24, cy + 90, C_NEON, 2);
  // legs
  draw_line(dc, cx, cy + 110, cx - 18, cy + 170, C_NEON, 2);
  draw_line(dc, cx, cy + 110, cx + 18, cy + 170, C_NEON, 2);
  // bounding box
  stroke_rect(dc, cx - 40, cy + 6, 80, 170, C_NEON_DARK, 1);
  // health bar
  fill_rect(dc, cx + 50, cy + 6, 4, 170, RGB(30,36,48));
  fill_rect(dc, cx + 50, cy + 48, 4, 128, RGB(90,220,110));
  // stats
  draw_text(dc, px + 14, py + 180, C_TEXT_DIM, "100m   75%", g_f_sm);
  draw_text(dc, px + 14, py + 220, C_TEXT_DIM, "Held Item / Gear", g_f_sm);
  draw_text(dc, px + 14, py + 240, C_NEON,     "Username", g_f_sm);
}

static void page_weaponry(HDC dc, int x, int y, int w) {
  int col = w / 2 - 10;
  int ly = y;
  int rx = x + col + 20;
  int ry = y;
  // Left column: Main
  ly = W_header(dc, x, ly, "Main");
  ly = W_checkbox(dc, x, ly, "Enable Aimbot",    &cfg.aim_enabled, col);
  ly = W_checkbox(dc, x, ly, "Enable Aim Key",   &cfg.aim_key_enabled, col);
  ly = W_keybind (dc, x, ly, col, "Aim Key", cfg.aim_key);
  ly = W_slider  (dc, x, ly, col, "Aim Key Delay", &cfg.aim_key_delay, 0, 30, " Ticks");
  ly = W_slider  (dc, x, ly, col, "Aim Radius",    &cfg.aim_radius,    2, 300, "px");
  ly = W_slider  (dc, x, ly, col, "Smoothing",     &cfg.aim_smoothing, 1, 20, "");
  ly += 6;
  ly = W_header(dc, x, ly, "Targeting");
  ly = W_dropdown(dc, x, ly, col, "Priority", aim_prio_text());
  if (click_in(x + col - 170, ly - 28, 170, 22)) cfg.aim_priority = (cfg.aim_priority + 1) % 3;
  ly = W_slider  (dc, x, ly, col, "Maximum Distance", &cfg.aim_max_dist, 1, 2000, " Meters");
  ly = W_toggle  (dc, x, ly, col, "Stick To Target",        &cfg.aim_stick_target);
  ly = W_toggle  (dc, x, ly, col, "Target Non-Visible",     &cfg.aim_target_nonvis);
  ly = W_toggle  (dc, x, ly, col, "Skip Knocked",           &cfg.aim_skip_knocked);
  ly = W_toggle  (dc, x, ly, col, "Skip Civilians",         &cfg.aim_skip_civilians);
  ly = W_toggle  (dc, x, ly, col, "Target Police",          &cfg.aim_target_cops);
  ly = W_toggle  (dc, x, ly, col, "Target Clan Members",    &cfg.aim_target_clan);
  ly = W_toggle  (dc, x, ly, col, "Teammate Auto-Detect",   &cfg.aim_teammate_auto);
  ly = W_toggle  (dc, x, ly, col, "Glass Visibility Fix",   &cfg.aim_glass_vis_fix);

  // Right column: Advanced + Weapon Control + Visuals + Preview
  ry = W_header(dc, rx, ry, "Advanced");
  ry = W_toggle  (dc, rx, ry, col, "Camera-Only Aimbot",  &cfg.aim_camera_only);
  ry = W_toggle  (dc, rx, ry, col, "Silent Aim (Risky)",  &cfg.aim_silent);
  ry = W_slider  (dc, rx, ry, col, "Aim Speed",           &cfg.aim_speed,  1, 100, "%");
  ry = W_slider  (dc, rx, ry, col, "Assist Strength",     &cfg.aim_assist, 1, 100, "%");
  ry += 6;
  ry = W_header(dc, rx, ry, "Weapon Control");
  ry = W_toggle(dc, rx, ry, col, "No Spread", &cfg.aim_no_spread);
  ry = W_toggle(dc, rx, ry, col, "No Recoil", &cfg.aim_no_recoil);
  ry += 6;
  ry = W_header(dc, rx, ry, "Aimbot Visuals");
  ry = W_checkbox(dc, rx, ry, "FOV Circle",         &cfg.aim_fov_circle, col);
  ry = W_checkbox(dc, rx, ry, "Dynamic FOV Circle", &cfg.aim_fov_dynamic, col);
  ry = W_checkbox(dc, rx, ry, "Target Line",        &cfg.aim_target_line, col);
}

static void page_players(HDC dc, int x, int y, int w) {
  int col = w / 2 - 10;
  int ly = y, ry = y;
  int rx = x + col + 20;
  ly = W_header(dc, x, ly, "Players");
  ly = W_toggle  (dc, x, ly, col, "ESP Enabled",   &cfg.esp_enabled);
  ly = W_checkbox(dc, x, ly, "Box",                &cfg.esp_box, col);
  ly = W_dropdown(dc, x, ly, col, "Box Style",     box_style_text());
  if (click_in(x + col - 170, ly - 28, 170, 22)) cfg.esp_box_style = 1 - cfg.esp_box_style;
  ly = W_checkbox(dc, x, ly, "Skeleton",           &cfg.esp_skeleton, col);
  ly = W_checkbox(dc, x, ly, "Skeleton Joint Dots",&cfg.esp_joint_dots, col);
  ly = W_checkbox(dc, x, ly, "Name",               &cfg.esp_name, col);
  ly = W_checkbox(dc, x, ly, "Health bar",         &cfg.esp_hp, col);
  ly = W_dropdown(dc, x, ly, col, "HP Placement",  hp_place_text());
  if (click_in(x + col - 170, ly - 28, 170, 22)) cfg.esp_hp_place = (cfg.esp_hp_place + 1) % 4;
  ly = W_checkbox(dc, x, ly, "Distance",           &cfg.esp_distance, col);
  ly = W_checkbox(dc, x, ly, "Weapon label",       &cfg.esp_weapon, col);
  ly = W_checkbox(dc, x, ly, "Armor label",        &cfg.esp_armor, col);
  ly = W_checkbox(dc, x, ly, "Snaplines",          &cfg.esp_snaplines, col);
  ly = W_checkbox(dc, x, ly, "Hide Dead",          &cfg.esp_hide_dead, col);
  ly = W_checkbox(dc, x, ly, "Knocked Label",      &cfg.esp_knocked_lbl, col);

  ry = W_header(dc, rx, ry, "Role Filters");
  ry = W_checkbox(dc, rx, ry, "Show Police",       &cfg.role_show_police, col);
  ry = W_checkbox(dc, rx, ry, "Show Criminals",    &cfg.role_show_criminal, col);
  ry = W_checkbox(dc, rx, ry, "Show Civilians",    &cfg.role_show_civilian, col);
  ry = W_checkbox(dc, rx, ry, "Show Other",        &cfg.role_show_other, col);
  ry += 6;
  ry = W_header(dc, rx, ry, "Distances (m)");
  ry = W_slider(dc, rx, ry, col, "Player Range",   &cfg.esp_range_player, 10, 2000, "");
  ry = W_slider(dc, rx, ry, col, "Name Range",     &cfg.esp_range_name,   10, 1000, "");
  ry = W_slider(dc, rx, ry, col, "Weapon/Armor Range", &cfg.esp_range_weapon, 10, 1000, "");
  ry += 6;
  ry = W_header(dc, rx, ry, "Health");
  ry = W_checkbox(dc, rx, ry, "Low-HP Warning",    &cfg.esp_low_hp_warn, col);
  ry = W_slider(dc, rx, ry, col, "Low-HP Threshold", &cfg.esp_low_hp_th, 1, 99, "%");
}

static void page_screen(HDC dc, int x, int y, int w) {
  int col = w - 20;
  int ly = y;
  ly = W_header(dc, x, ly, "Text & Overlay");
  ly = W_slider  (dc, x, ly, col, "Text Size",           &cfg.esp_text_size, 9, 18, "px");
  ly = W_checkbox(dc, x, ly, "Text Outline",             &cfg.esp_text_outline, col);
  ly = W_checkbox(dc, x, ly, "Performance HUD",          &cfg.perf_hud, col);
  ly = W_slider  (dc, x, ly, col, "Overlay FPS Limit",   &cfg.overlay_fps, 30, 240, "");
  ly += 6;
  ly = W_header(dc, x, ly, "Second Screen");
  ly = W_checkbox(dc, x, ly, "Route ESP to Second Monitor", &cfg.second_screen, col);
  ly = W_slider  (dc, x, ly, col, "Monitor Index", &cfg.second_screen_idx, 0, 4, "");
}

static void page_items(HDC dc, int x, int y, int w) {
  int col = w - 20;
  int ly = y;
  ly = W_header(dc, x, ly, "Loot");
  ly = W_toggle  (dc, x, ly, col, "Loot ESP",            &cfg.loot_enabled);
  ly = W_toggle  (dc, x, ly, col, "Fast Loot Reveal",    &cfg.loot_fast_reveal);
  ly = W_slider  (dc, x, ly, col, "Reveal Speed",        &cfg.loot_reveal_speed, 1, 20, "x");
  ly = W_toggle  (dc, x, ly, col, "Fence Cash ESP",      &cfg.fence_cash_esp);
  ly = W_slider  (dc, x, ly, col, "Minimum Value",       &cfg.loot_min_value, 0, 100000, "$");
  ly = W_toggle  (dc, x, ly, col, "Hide Unpriced",       &cfg.loot_hide_unpriced);
  ly = W_slider  (dc, x, ly, col, "Loot Range",          &cfg.esp_range_loot, 10, 1000, "m");
  ly = W_slider  (dc, x, ly, col, "Vehicle Range",       &cfg.esp_range_vehicle, 10, 2000, "m");
  ly += 6;
  ly = W_header(dc, x, ly, "Vehicles & Containers");
  ly = W_checkbox(dc, x, ly, "Vehicle ESP",              &cfg.world_vehicles, col);
  ly = W_checkbox(dc, x, ly, "Container ESP",            &cfg.world_containers, col);
  ly += 6;
  ly = W_header(dc, x, ly, "Loot Search");
  ly = W_checkbox(dc, x, ly, "Highlight Matches (gold)", &cfg.loot_search_active, col);
  draw_text(dc, x, ly, C_TEXT, "Item Name", g_f_body);
  // text box look
  int tw_ = col - 110;
  fill_rect(dc, x + 100, ly - 1, tw_, 22, C_PANEL2);
  stroke_rect(dc, x + 100, ly - 1, tw_, 22, C_BORDER, 1);
  draw_text(dc, x + 108, ly + 2, C_TEXT, cfg.loot_search[0] ? cfg.loot_search : "(type a keyword)", g_f_sm);
  ly += 28;
  draw_text(dc, x, ly, C_TEXT_DIM, "( keyboard input to the text box is captured when Ctrl+K search dialog is open )", g_f_sm);
}

static void page_widgets(HDC dc, int x, int y, int w) {
  int col = w - 20;
  int ly = y;
  ly = W_header(dc, x, ly, "Radar");
  ly = W_toggle(dc, x, ly, col, "Radar Enabled",  &cfg.radar_enabled);
  ly = W_slider(dc, x, ly, col, "Radar Size",     &cfg.radar_scale, 50, 150, "%");
  ly = W_slider(dc, x, ly, col, "Radar Range",    &cfg.radar_range, 20, 500, "m");
  ly += 6;
  ly = W_header(dc, x, ly, "Player List");
  ly = W_toggle(dc, x, ly, col, "Show Player List",&cfg.player_list);
  ly = W_toggle(dc, x, ly, col, "Show Clan Tags",  &cfg.player_list_clan);
  ly += 6;
  ly = W_header(dc, x, ly, "Preview");
  ly = W_toggle(dc, x, ly, col, "Mannequin ESP Preview", &cfg.mannequin_preview);
}

static void page_crosshair(HDC dc, int x, int y, int w) {
  int col = w - 20;
  int ly = y;
  ly = W_header(dc, x, ly, "Crosshair");
  ly = W_toggle(dc, x, ly, col, "Enable Crosshair", &cfg.cross_enabled);
  ly = W_slider(dc, x, ly, col, "Size", &cfg.cross_size, 2, 40, "px");
}

static void page_homesteads(HDC dc, int x, int y, int w) {
  int col = w - 20;
  int ly = y;
  ly = W_header(dc, x, ly, "Homesteads");
  ly = W_toggle(dc, x, ly, col, "Door ESP",     &cfg.home_doors);
  ly = W_toggle(dc, x, ly, col, "Safe ESP",     &cfg.home_safes);
  ly = W_toggle(dc, x, ly, col, "Alarm ESP",    &cfg.home_alarms);
}

static void page_misc(HDC dc, int x, int y, int w) {
  int col = w / 2 - 10;
  int ly = y, ry = y;
  int rx = x + col + 20;
  ly = W_header(dc, x, ly, "Movement");
  ly = W_toggle(dc, x, ly, col, "Player Noclip (exp)",  &cfg.noclip);
  ly = W_slider(dc, x, ly, col, "Noclip Speed",         &cfg.noclip_speed, 100, 3000, "");
  ly = W_toggle(dc, x, ly, col, "F9 Freecam",           &cfg.freecam);
  ly = W_slider(dc, x, ly, col, "Freecam Speed",        &cfg.freecam_speed, 100, 5000, "");
  ly = W_toggle(dc, x, ly, col, "Bhop",                 &cfg.bhop);
  ly += 6;
  ly = W_header(dc, x, ly, "Native Cheat Flags (Risky)");
  ly = W_toggle(dc, x, ly, col, "Flip CheatModel",         &cfg.cheatmodel_flip);
  ly = W_toggle(dc, x, ly, col, "Flip AutoAimIntention",   &cfg.autoaim_native);

  ry = W_header(dc, rx, ry, "Sky");
  ry = W_dropdown(dc, rx, ry, col, "Sky Mode", sky_mode_text());
  if (click_in(rx + col - 170, ry - 28, 170, 22)) cfg.sky_mode = (cfg.sky_mode + 1) % 3;
  if (cfg.sky_mode == SKY_CUSTOM) {
    ry = W_slider(dc, rx, ry, col, "Brightness",  &cfg.sky_bright_p, 0, 300, "%");
    ry = W_slider(dc, rx, ry, col, "Horizon",     &cfg.sky_horiz_p, 0, 100, "%");
    ry = W_slider(dc, rx, ry, col, "Rotation",    &cfg.sky_rot, 0, 360, "°");
    ry = W_slider(dc, rx, ry, col, "Sun Pitch",   &cfg.sun_pitch, -90, 90, "°");
    ry = W_slider(dc, rx, ry, col, "Sun Yaw",     &cfg.sun_yaw, 0, 360, "°");
  }
  ry += 6;
  ry = W_header(dc, rx, ry, "Fog");
  ry = W_dropdown(dc, rx, ry, col, "Fog Mode", fog_mode_text());
  if (click_in(rx + col - 170, ry - 28, 170, 22)) cfg.fog_mode = (cfg.fog_mode + 1) % 3;
  if (cfg.fog_mode == FOG_CUSTOM) {
    ry = W_slider(dc, rx, ry, col, "Density",     &cfg.fog_density_p, 0, 500, "%");
    ry = W_slider(dc, rx, ry, col, "Start Distance", &cfg.fog_start, 0, 5000, "m");
    ry = W_slider(dc, rx, ry, col, "Opacity",     &cfg.fog_opacity_p, 0, 100, "%");
  }
}

static void page_config(HDC dc, int x, int y, int w) {
  int col = w / 2 - 10;
  int ly = y, ry = y;
  int rx = x + col + 20;
  ly = W_header(dc, x, ly, "Shortcuts");
  ly = W_keybind(dc, x, ly, col, "Menu Toggle",  cfg.key_menu);
  ly = W_keybind(dc, x, ly, col, "Freecam",      cfg.key_freecam);
  ly = W_keybind(dc, x, ly, col, "Exit",         cfg.key_exit);
  ly += 6;
  ly = W_header(dc, x, ly, "Mobile Control");
  ly = W_toggle(dc, x, ly, col, "Local Host",   &cfg.mobile_enabled);
  ly = W_slider(dc, x, ly, col, "Port",         &cfg.mobile_port, 1024, 65535, "");
  ly += 6;
  ly = W_header(dc, x, ly, "Loader");
  draw_text(dc, x, ly, C_TEXT_DIM, "Binary: UpdateAgent.exe (discreet name)", g_f_sm);
  draw_text(dc, x, ly + 18, C_TEXT_DIM, "Old loaders auto-rename on next launch", g_f_sm);

  ry = W_header(dc, rx, ry, "Status");
  char buf[128];
  snprintf(buf, sizeof buf, "driver: %s", g_attached.load() ? "attached" : "not loaded");
  draw_text(dc, rx, ry, g_attached.load() ? C_CIVIL : C_CRIM, buf, g_f_body);
  ry += 22;
  snprintf(buf, sizeof buf, "pid: %lu", g_pid);
  draw_text(dc, rx, ry, C_TEXT, buf, g_f_body); ry += 22;
  snprintf(buf, sizeof buf, "base: 0x%llX", (unsigned long long)g_base);
  draw_text(dc, rx, ry, C_TEXT, buf, g_f_body); ry += 22;
  snprintf(buf, sizeof buf, "BattleModel: 0x%llX", (unsigned long long)g_battle_model);
  draw_text(dc, rx, ry, C_TEXT, buf, g_f_body); ry += 22;
  snprintf(buf, sizeof buf, "entities: %zu", g_ents.size());
  draw_text(dc, rx, ry, C_TEXT, buf, g_f_body); ry += 22;
  snprintf(buf, sizeof buf, "fps: %.0f  snap: %.1fms", g_fps.load(), g_snap_ms.load());
  draw_text(dc, rx, ry, C_TEXT, buf, g_f_body); ry += 22;
}

// ============================================================
// Menu window
// ============================================================
static void draw_menu(HDC dc) {
  if (!g_menu_open.load()) return;
  int W = 920, H = 580;
  int X = (g_w - W) / 2, Y = (g_h - H) / 2;
  int SIDE_W = 220;

  fill_rect(dc, X, Y, W, H, C_BG);
  stroke_rect(dc, X, Y, W, H, C_BORDER, 1);

  // sidebar
  draw_sidebar(dc, X, Y, SIDE_W, H);

  // content
  int cx = X + SIDE_W + 24;
  int cy = Y + 24;
  int cw = W - SIDE_W - 48;
  // breadcrumb
  const char* crumbs[] = {
    "Weaponry",
    "Visuals / Players", "Visuals / Screen", "Visuals / Items",
    "Visuals / Widgets", "Visuals / Crosshair", "Visuals / Homesteads",
    "Miscellaneous", "Configuration"
  };
  draw_text(dc, cx, cy, C_NEON, crumbs[g_page], g_f_tab);
  draw_line(dc, cx, cy + 26, X + W - 24, cy + 26, C_DIV, 1);
  int by = cy + 42;

  switch (g_page) {
    case PG_WEAPONRY:        page_weaponry(dc, cx, by, cw); break;
    case PG_VIS_PLAYERS:     page_players(dc, cx, by, cw); break;
    case PG_VIS_SCREEN:      page_screen(dc, cx, by, cw); break;
    case PG_VIS_ITEMS:       page_items(dc, cx, by, cw); break;
    case PG_VIS_WIDGETS:     page_widgets(dc, cx, by, cw); break;
    case PG_VIS_CROSSHAIR:   page_crosshair(dc, cx, by, cw); break;
    case PG_VIS_HOMESTEADS:  page_homesteads(dc, cx, by, cw); break;
    case PG_MISC:            page_misc(dc, cx, by, cw); break;
    case PG_CONFIG:          page_config(dc, cx, by, cw); break;
  }

  // Preview mannequin floating outside right edge
  if (cfg.mannequin_preview && g_page == PG_WEAPONRY) {
    draw_mannequin_preview(dc, X + W + 20, Y + 40);
  }

  // Footer hint
  char hint[80]; snprintf(hint, sizeof hint, "Menu: %s   |   Exit: %s", key_name(cfg.key_menu), key_name(cfg.key_exit));
  int hw = text_w(dc, hint, g_f_sm);
  draw_text(dc, X + W - hw - 16, Y + H + 10, C_TEXT_DIM, hint, g_f_sm);
}

// ============================================================
// Overlay scene (non-menu)
// ============================================================
static COLORREF role_color(int r, bool knocked) {
  if (knocked) return C_WARN;
  switch (r) { case RK_POLICE: return C_POLICE;
               case RK_CRIMINAL: return C_CRIM;
               case RK_CIVILIAN: return C_CIVIL;
               default: return C_OTHER; }
}
static void draw_aim_fov(HDC dc) {
  if (!cfg.aim_enabled || !cfg.aim_fov_circle) return;
  draw_circle(dc, g_w/2, g_h/2, cfg.aim_radius, C_NEON);
}
static void draw_esp(HDC dc) {
  if (!cfg.esp_enabled || !g_battle_model) return;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    if (!role_visible_cfg(e.role)) continue;
    float dm = (e.pos - g_view.pos).len();
    if (dm > cfg.esp_range_player) continue;
    V2 top, bot;
    if (!wts(g_view, e.head + V3{0,0.3f,0}, top)) continue;
    if (!wts(g_view, e.pos, bot)) continue;
    int h = (int)fabsf(bot.y - top.y);
    int w = (int)(h * 0.45f);
    int x = (int)top.x - w/2;
    int y = (int)top.y;
    COLORREF c = role_color(e.role, e.knocked);
    if (cfg.esp_box) {
      if (cfg.esp_box_style == BS_FULL) stroke_rect(dc, x, y, w, h, c, 1);
      else {
        int L = h < 20 ? h/3 : 8;
        draw_line(dc, x, y, x+L, y, c);           draw_line(dc, x, y, x, y+L, c);
        draw_line(dc, x+w-L, y, x+w, y, c);       draw_line(dc, x+w, y, x+w, y+L, c);
        draw_line(dc, x, y+h-L, x, y+h, c);       draw_line(dc, x, y+h, x+L, y+h, c);
        draw_line(dc, x+w-L, y+h, x+w, y+h, c);   draw_line(dc, x+w, y+h-L, x+w, y+h, c);
      }
    }
    if (cfg.esp_hp) {
      int hp = e.hp < 0 ? 0 : (e.hp > 100 ? 100 : e.hp);
      int bh = h * hp / 100;
      int ax, ay, aw, ah;
      switch (cfg.esp_hp_place) {
        case HP_LEFT:   ax = x - 6; ay = y; aw = 4; ah = h; break;
        case HP_RIGHT:  ax = x + w + 2; ay = y; aw = 4; ah = h; break;
        case HP_TOP:    ax = x; ay = y - 6; aw = w; ah = 4; break;
        default:        ax = x; ay = y + h + 2; aw = w; ah = 4; break;
      }
      fill_rect(dc, ax, ay, aw, ah, RGB(30,36,48));
      if (cfg.esp_hp_place == HP_LEFT || cfg.esp_hp_place == HP_RIGHT)
        fill_rect(dc, ax, ay + (ah - bh), aw, bh, RGB(255-hp*2, hp*2, 0));
      else
        fill_rect(dc, ax, ay, aw * hp / 100, ah, RGB(255-hp*2, hp*2, 0));
      if (cfg.esp_low_hp_warn && hp <= cfg.esp_low_hp_th)
        stroke_rect(dc, ax-2, ay-2, aw+4, ah+4, C_CRIM, 1);
    }
    if (cfg.esp_snaplines) draw_line(dc, g_w/2, g_h, (int)top.x, (int)top.y, C_NEON);
    if (cfg.esp_knocked_lbl && e.knocked)
      draw_text(dc, x, y - 26, C_WARN, "[KNOCKED]", g_f_sm);
    if ((cfg.esp_name || cfg.esp_distance) && dm <= cfg.esp_range_name) {
      char buf[64];
      if (cfg.esp_name && cfg.esp_distance) snprintf(buf,sizeof buf,"[%.0fm] %dhp", dm, e.hp);
      else if (cfg.esp_distance) snprintf(buf,sizeof buf,"%.0fm", dm);
      else snprintf(buf,sizeof buf,"%dhp", e.hp);
      draw_text(dc, x + w/2 - text_w(dc,buf,g_f_sm)/2, y - 16, C_TEXT, buf, g_f_sm);
    }
  }
}
static void draw_radar(HDC dc) {
  if (!cfg.radar_enabled) return;
  int sz = (int)(220 * (float)cfg.radar_scale / 100.f);
  int ox = g_w - sz - 30, oy = 30;
  fill_rect(dc, ox, oy, sz, sz, RGB(10,14,22));
  stroke_rect(dc, ox, oy, sz, sz, C_NEON_DARK, 1);
  draw_line(dc, ox+sz/2, oy, ox+sz/2, oy+sz, C_DIV);
  draw_line(dc, ox, oy+sz/2, ox+sz, oy+sz/2, C_DIV);
  float y = g_view.yaw * 0.0174533f;
  float cosy = cosf(-y), siny = sinf(-y);
  float scale = sz * 0.5f / (float)cfg.radar_range;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    if (!role_visible_cfg(e.role)) continue;
    V3 d = e.pos - g_view.pos;
    float rx = d.x*cosy - d.z*siny;
    float rz = d.x*siny + d.z*cosy;
    int px = ox + sz/2 + (int)(rx*scale);
    int py = oy + sz/2 - (int)(rz*scale);
    if (px<ox||px>ox+sz||py<oy||py>oy+sz) continue;
    fill_rect(dc, px-2, py-2, 4, 4, role_color(e.role, e.knocked));
  }
  fill_rect(dc, ox+sz/2-2, oy+sz/2-2, 4, 4, C_TEXT);
}
static void draw_player_list(HDC dc) {
  if (!cfg.player_list) return;
  int px = g_w - 280, py = 280, pw = 250, ph = 400;
  fill_rect(dc, px, py, pw, ph, C_PANEL);
  stroke_rect(dc, px, py, pw, ph, C_BORDER, 1);
  draw_text(dc, px + 10, py + 8, C_NEON, "Players", g_f_body);
  int ly = py + 32;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    char buf[80]; snprintf(buf, sizeof buf, "%d hp  %s", e.hp,
                           e.role == RK_POLICE ? "COP" : e.role == RK_CRIMINAL ? "ROB" : e.role == RK_CIVILIAN ? "CIV" : "???");
    draw_text(dc, px + 10, ly, role_color(e.role, false), buf, g_f_sm);
    ly += 16;
    if (ly > py + ph - 12) break;
  }
}
static void draw_crosshair(HDC dc) {
  if (!cfg.cross_enabled) return;
  int s = cfg.cross_size;
  draw_line(dc, g_w/2 - s, g_h/2, g_w/2 + s, g_h/2, C_NEON, 2);
  draw_line(dc, g_w/2, g_h/2 - s, g_w/2, g_h/2 + s, C_NEON, 2);
}
static void draw_perf(HDC dc) {
  if (!cfg.perf_hud) return;
  char buf[128];
  snprintf(buf, sizeof buf, "fps %.0f | snap %.1fms | %dx%d | ents %zu",
           g_fps.load(), g_snap_ms.load(), g_w, g_h, g_ents.size());
  draw_text(dc, 20, g_h - 26, C_NEON, buf, g_f_sm);
}

static void render_scene(HDC dc) {
  fill_rect(dc, 0, 0, g_w, g_h, RGB(0,0,0));
  draw_aim_fov(dc);
  draw_esp(dc);
  draw_radar(dc);
  draw_player_list(dc);
  draw_crosshair(dc);
  draw_perf(dc);
  draw_menu(dc);
}

// ============================================================
// Window / input
// ============================================================
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
  return DefWindowProcW(h,m,w,l);
}
static bool overlay_init() {
  g_w = GetSystemMetrics(SM_CXSCREEN);
  g_h = GetSystemMetrics(SM_CYSCREEN);
  WNDCLASSEXW wc{ sizeof wc, CS_HREDRAW|CS_VREDRAW, WndProc, 0, 0,
    GetModuleHandleW(nullptr), nullptr, LoadCursor(nullptr, IDC_ARROW),
    nullptr, nullptr, L"triplesw_ov", nullptr };
  RegisterClassExW(&wc);
  g_hwnd = CreateWindowExW(
    WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
    wc.lpszClassName, L"TripleSW", WS_POPUP,
    0, 0, g_w, g_h, nullptr, nullptr, wc.hInstance, nullptr);
  if (!g_hwnd) return false;
  SetLayeredWindowAttributes(g_hwnd, RGB(0,0,0), 0, LWA_COLORKEY);
  ShowWindow(g_hwnd, SW_SHOW); UpdateWindow(g_hwnd);
  HDC dc = GetDC(g_hwnd);
  g_memDC = CreateCompatibleDC(dc);
  g_memBmp = CreateCompatibleBitmap(dc, g_w, g_h);
  SelectObject(g_memDC, g_memBmp);
  ReleaseDC(g_hwnd, dc);
  g_f_title = CreateFontA(24,0,0,0,FW_BOLD,  0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
  g_f_tab   = CreateFontA(15,0,0,0,FW_SEMIBOLD,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
  g_f_body  = CreateFontA(14,0,0,0,FW_NORMAL,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
  g_f_sm    = CreateFontA(12,0,0,0,FW_NORMAL,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
  g_view.w = g_w; g_view.h = g_h;
  return true;
}
static void overlay_present() {
  HDC dc = GetDC(g_hwnd);
  render_scene(g_memDC);
  BitBlt(dc, 0, 0, g_w, g_h, g_memDC, 0, 0, SRCCOPY);
  ReleaseDC(g_hwnd, dc);
}
static void update_focus_and_clickthrough() {
  bool open = g_menu_open.load();
  if (open != g_last_menu_state) {
    LONG ex = GetWindowLongW(g_hwnd, GWL_EXSTYLE);
    if (open) {
      // grab focus so we get mouse immediately
      ex = (ex & ~WS_EX_TRANSPARENT) & ~WS_EX_NOACTIVATE;
      SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex);
      SetForegroundWindow(g_hwnd);
      SetFocus(g_hwnd);
      ShowCursor(TRUE);
    } else {
      ex = (ex | WS_EX_TRANSPARENT) | WS_EX_NOACTIVATE;
      SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex);
      ShowCursor(FALSE);
    }
    g_last_menu_state = open;
  }
}
static void poll_mouse() {
  GetCursorPos(&g_mouse);
  g_mprev = g_mdown;
  g_mdown = khold(VK_LBUTTON);
  g_mclick = (g_mdown && !g_mprev);
}
static void poll_hotkeys() {
  static bool prev_menu = false, prev_exit = false, prev_freec = false;
  bool cur_menu  = khold(cfg.key_menu);
  bool cur_exit  = khold(cfg.key_exit);
  bool cur_freec = khold(cfg.key_freecam);
  if (cur_menu  && !prev_menu)  g_menu_open = !g_menu_open.load();
  if (cur_exit  && !prev_exit)  g_run = false;
  if (cur_freec && !prev_freec) cfg.freecam = !cfg.freecam;
  prev_menu = cur_menu; prev_exit = cur_exit; prev_freec = cur_freec;
}
static void attach_loop() {
  while (g_run.load()) {
    if (g_attached.load()) { std::this_thread::sleep_for(std::chrono::seconds(5)); continue; }
    if (!NaInit()) { std::this_thread::sleep_for(std::chrono::seconds(2)); continue; }
    g_pid = find_pid_by_name(L"ROB RUN.exe");
    if (!g_pid) { NaClose(); std::this_thread::sleep_for(std::chrono::seconds(2)); continue; }
    if (!resolve_battle_model()) { NaClose(); std::this_thread::sleep_for(std::chrono::seconds(2)); continue; }
    g_attached = true;
  }
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
  if (!overlay_init()) return 1;
  std::thread att(attach_loop);
  std::thread wk(worker);
  auto next = std::chrono::steady_clock::now();
  MSG msg{};
  while (msg.message != WM_QUIT && g_run.load()) {
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg); DispatchMessageW(&msg);
      if (msg.message == WM_QUIT) g_run = false;
    }
    poll_mouse();
    poll_hotkeys();
    update_focus_and_clickthrough();
    overlay_present();
    int fps = cfg.overlay_fps < 30 ? 30 : (cfg.overlay_fps > 240 ? 240 : cfg.overlay_fps);
    next += std::chrono::microseconds(1000000 / fps);
    std::this_thread::sleep_until(next);
  }
  g_run = false;
  if (wk.joinable()) wk.join();
  if (att.joinable()) att.join();
  NaClose();
  DeleteObject(g_memBmp); DeleteDC(g_memDC);
  DeleteObject(g_f_title); DeleteObject(g_f_tab); DeleteObject(g_f_body); DeleteObject(g_f_sm);
  DestroyWindow(g_hwnd);
  return 0;
}
