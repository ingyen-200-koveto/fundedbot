// TripleSW — Rob Run External (Unity IL2CPP) over the NaCoreFilter driver.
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
#include <functional>

#include "sc_client.h"
#include "offsets.h"
#include "sigs.h"

// ============================================================
// Config
// ============================================================
struct Cfg {
  // Aimbot
  bool  aim_enabled     = true;
  int   aim_mode        = 0;        // 0 Smooth, 1 Silent (Risky), 2 Snap
  int   aim_targets     = 0b11111;  // bitmask: Settler, Citizen, Robber, Cop, Clan
  int   aim_points      = 0b11111;  // Head, Chest, Neck, Stomach, Pelvis
  int   aim_radius      = 46;       // px
  bool  aim_prediction  = true;
  bool  aim_skip_knocked= true;
  bool  aim_visible_only= true;
  bool  aim_auto_shoot  = false;
  int   aim_hitchance   = 100;
  bool  aim_max_dist_on = true;
  int   aim_max_dist    = 151;      // meters
  int   aim_key         = VK_XBUTTON2; // Mouse 5
  bool  aim_fov_circle  = true;
  bool  aim_fov_dynamic = false;
  bool  aim_target_line = false;

  // Visuals / ESP
  bool  esp_enabled   = true;
  bool  esp_box       = true;
  bool  esp_skeleton  = false;
  bool  esp_name      = true;
  bool  esp_hp        = true;
  bool  esp_distance  = true;
  bool  esp_snaplines = false;
  int   esp_range     = 500;        // meters
  int   esp_box_style = 0;          // 0 full, 1 corner

  // World
  bool  world_loot        = true;
  bool  world_vehicles    = false;
  bool  world_fence_cash  = true;
  bool  world_containers  = false;

  // Misc
  bool  cheatmodel_flip   = false;
  bool  autoaim_native    = false;
  bool  bhop              = false;
  bool  no_recoil         = false;

  // Lobby
  bool  show_player_list  = true;
  bool  show_clan_tags    = true;

  // Settings
  bool  radar_enabled = true;
  int   radar_range   = 200;
  bool  perf_hud      = true;
  int   overlay_fps   = 125;
  int   key_menu      = VK_INSERT;
  int   key_exit      = VK_END;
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
struct Entity { uint64_t actor{}; V3 pos{}, head{}; int hp=100; int role=0; std::string name; bool knocked=false; bool valid=false; };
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

// ============================================================
// Native cheat writes
// ============================================================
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
static void mdown() { INPUT i{}; i.type=INPUT_MOUSE; i.mi.dwFlags=MOUSEEVENTF_LEFTDOWN; SendInput(1,&i,sizeof i); }
static void mup()   { INPUT i{}; i.type=INPUT_MOUSE; i.mi.dwFlags=MOUSEEVENTF_LEFTUP;   SendInput(1,&i,sizeof i); }

static void do_aim() {
  if (!cfg.aim_enabled || !khold(cfg.aim_key)) return;
  const Entity* best = nullptr; float bf = (float)cfg.aim_radius / (float)(g_view.h*0.5f) * (g_view.fov*0.5f);
  float cx = g_view.w*0.5f, cyn = g_view.h*0.5f;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    if (cfg.aim_skip_knocked && e.knocked) continue;
    V2 s; if (!wts(g_view, e.head, s)) continue;
    float dx = s.x-cx, dy = s.y-cyn;
    float ang = sqrtf(dx*dx+dy*dy)/(g_view.h*0.5f)*(g_view.fov*0.5f);
    if (ang < bf) { bf = ang; best = &e; }
  }
  if (!best) return;
  V2 s; if (!wts(g_view, best->head, s)) return;
  int mx, my;
  if (cfg.aim_mode == 1 || cfg.aim_mode == 2) { // Silent / Snap — instant
    mx = (int)(s.x - cx); my = (int)(s.y - cyn);
  } else { // Smooth
    float sm = 4.f;
    mx = (int)((s.x-cx)/sm); my = (int)((s.y-cyn)/sm);
  }
  if (mx || my) mmove(mx, my);
  if (cfg.aim_auto_shoot) { mdown(); mup(); }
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
// GDI overlay
// ============================================================
static HWND g_hwnd; static HDC g_memDC; static HBITMAP g_memBmp;
static int g_w, g_h;
static HFONT g_font_title, g_font_tab, g_font_body, g_font_sm;
static POINT g_mouse{};
static bool g_mouse_down = false, g_mouse_prev = false, g_mouse_click_fired = false;

// Palette (matches the screenshot)
static const COLORREF C_BG       = RGB(16,18,22);
static const COLORREF C_PANEL    = RGB(22,25,30);
static const COLORREF C_BORDER   = RGB(50,56,66);
static const COLORREF C_DIVIDER  = RGB(35,40,48);
static const COLORREF C_TEXT     = RGB(232,235,240);
static const COLORREF C_TEXT_DIM = RGB(140,148,160);
static const COLORREF C_TEXT_HDR = RGB(70,195,230);     // cyan
static const COLORREF C_ACCENT   = RGB(70,195,230);     // cyan
static const COLORREF C_RISKY    = RGB(230,70,70);
static const COLORREF C_WARN     = RGB(230,180,70);

static void fill_rect(HDC dc, int x, int y, int w, int h, COLORREF c) {
  RECT r{x,y,x+w,y+h}; HBRUSH b=CreateSolidBrush(c); FillRect(dc,&r,b); DeleteObject(b);
}
static void stroke_rect(HDC dc, int x, int y, int w, int h, COLORREF c, int t=1) {
  HPEN p=CreatePen(PS_SOLID,t,c); HGDIOBJ op=SelectObject(dc,p); HGDIOBJ ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
  Rectangle(dc,x,y,x+w,y+h); SelectObject(dc,op); SelectObject(dc,ob); DeleteObject(p);
}
static void draw_line(HDC dc, int x1,int y1,int x2,int y2,COLORREF c,int t=1) {
  HPEN p=CreatePen(PS_SOLID,t,c); HGDIOBJ op=SelectObject(dc,p);
  MoveToEx(dc,x1,y1,nullptr); LineTo(dc,x2,y2); SelectObject(dc,op); DeleteObject(p);
}
static void draw_text(HDC dc, int x, int y, COLORREF c, const char* s, HFONT f) {
  HGDIOBJ of = SelectObject(dc,f);
  SetBkMode(dc,TRANSPARENT); SetTextColor(dc,c);
  TextOutA(dc,x,y,s,(int)strlen(s));
  SelectObject(dc,of);
}
static int text_w(HDC dc, const char* s, HFONT f) {
  HGDIOBJ of = SelectObject(dc,f);
  SIZE sz{}; GetTextExtentPoint32A(dc, s, (int)strlen(s), &sz);
  SelectObject(dc,of);
  return sz.cx;
}
static void draw_circle(HDC dc, int cx, int cy, int r, COLORREF c) {
  HPEN p=CreatePen(PS_SOLID,1,c); HGDIOBJ op=SelectObject(dc,p); HGDIOBJ ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
  Ellipse(dc,cx-r,cy-r,cx+r,cy+r); SelectObject(dc,op); SelectObject(dc,ob); DeleteObject(p);
}
static bool point_in(POINT p, int x, int y, int w, int h) {
  return p.x >= x && p.x < x+w && p.y >= y && p.y < y+h;
}
static bool click_in(int x, int y, int w, int h) {
  return g_mouse_click_fired && point_in(g_mouse, x, y, w, h);
}

// ---- controls ----
static int widget_checkbox(HDC dc, int x, int y, const char* label, bool* v, COLORREF labelcol=C_TEXT) {
  int box = 16;
  if (click_in(x, y, 220, box+6)) *v = !*v;
  stroke_rect(dc, x, y, box, box, C_BORDER, 1);
  if (*v) {
    fill_rect(dc, x+2, y+2, box-4, box-4, C_ACCENT);
    draw_line(dc, x+4, y+8, x+7, y+11, RGB(10,14,18), 2);
    draw_line(dc, x+7, y+11, x+12, y+5, RGB(10,14,18), 2);
  }
  draw_text(dc, x + box + 8, y - 1, labelcol, label, g_font_body);
  return y + 24;
}

static int widget_section_title(HDC dc, int x, int y, const char* label) {
  draw_text(dc, x, y, C_TEXT_HDR, label, g_font_tab);
  draw_line(dc, x, y + 22, x + 280, y + 22, C_DIVIDER, 1);
  return y + 30;
}

static int widget_slider(HDC dc, int x, int y, const char* label, int* val, int mn, int mx, const char* unit="") {
  int w = 280, h = 6;
  char rbuf[48]; snprintf(rbuf, sizeof rbuf, "%d%s", *val, unit);
  draw_text(dc, x, y, C_TEXT_DIM, label, g_font_sm);
  int rw = text_w(dc, rbuf, g_font_sm);
  draw_text(dc, x + w - rw, y, C_TEXT, rbuf, g_font_sm);
  int by = y + 16;
  // drag/click to set
  if (g_mouse_down && point_in(g_mouse, x, by-4, w, h+10)) {
    int rel = g_mouse.x - x;
    if (rel < 0) rel = 0; if (rel > w) rel = w;
    *val = mn + (mx - mn) * rel / w;
  }
  fill_rect(dc, x, by, w, h, RGB(35,40,48));
  int fw = w * (*val - mn) / (mx > mn ? (mx - mn) : 1);
  if (fw < 0) fw = 0; if (fw > w) fw = w;
  fill_rect(dc, x, by, fw, h, C_ACCENT);
  // knob
  fill_rect(dc, x + fw - 3, by - 3, 6, h + 6, C_TEXT);
  return y + 32;
}

static int widget_dropdown(HDC dc, int x, int y, const char* label, const char* valuetext) {
  int w = 280, h = 26;
  draw_text(dc, x, y, C_TEXT_DIM, label, g_font_sm);
  int by = y + 16;
  stroke_rect(dc, x, by, w, h, C_BORDER, 1);
  fill_rect(dc, x+1, by+1, w-2, h-2, RGB(26,30,36));
  draw_text(dc, x + 8, by + 5, C_TEXT, valuetext, g_font_body);
  // arrow
  draw_line(dc, x + w - 16, by + 10, x + w - 12, by + 15, C_TEXT_DIM, 2);
  draw_line(dc, x + w - 12, by + 15, x + w - 8,  by + 10, C_TEXT_DIM, 2);
  return y + h + 10;
}

static int widget_keybind(HDC dc, int x, int y, const char* label, const char* keyname) {
  draw_text(dc, x, y, C_TEXT, label, g_font_body);
  int kw = text_w(dc, keyname, g_font_body);
  // right-aligned key label
  draw_text(dc, x + 280 - kw, y, C_ACCENT, keyname, g_font_body);
  return y + 22;
}

// ============================================================
// Tabs
// ============================================================
enum Tab { T_AIM=0, T_VISUAL, T_WORLD, T_MISC, T_LOBBY, T_SKINS, T_SETTINGS, T_COUNT };
static const char* kTabs[T_COUNT] = { "Aimbot", "Visuals", "World", "Misc", "Lobby & Friends", "Skin Changer", "Settings" };
static int g_tab = T_AIM;

static const char* aim_mode_text() { const char* m[] = { "Smooth", "Silent Aim (Risky)", "Snap" }; return m[cfg.aim_mode % 3]; }
static const char* targets_text()  { static char b[80]; snprintf(b,sizeof b,"Settler, Citizen, Robber, Cop, Clan Battle Me"); return b; }
static const char* points_text()   { static char b[80]; snprintf(b,sizeof b,"Head, Chest, Neck, Stomach, Pelvis"); return b; }
static const char* key_name(int vk) {
  switch (vk) {
    case 0x01: return "Mouse 1";  case 0x02: return "Mouse 2";
    case 0x04: return "Mouse 3";  case 0x05: return "Mouse 4";
    case 0x06: return "Mouse 5";
    case VK_SHIFT: return "Shift"; case VK_CONTROL: return "Ctrl";
    case VK_MENU: return "Alt";    case VK_INSERT: return "Insert";
    case VK_END: return "End";
    case 'C': return "C"; case 'V': return "V";
  }
  static char b[8]; snprintf(b,sizeof b, "0x%02X", vk); return b;
}

// ============================================================
// Menu toggle gadget (small button always on screen)
// ============================================================
static int   g_gadget_x = 20, g_gadget_y = 20;
static bool  g_drag_gadget = false;
static POINT g_drag_off{};

static void draw_gadget(HDC dc) {
  int sz = 36;
  int x = g_gadget_x, y = g_gadget_y;
  fill_rect(dc, x, y, sz, sz, C_PANEL);
  stroke_rect(dc, x, y, sz, sz, C_ACCENT, 2);
  // icon: triple SW initials
  draw_text(dc, x + 6, y + 8, C_ACCENT, "SW", g_font_tab);
  // drag
  if (g_mouse_down && !g_drag_gadget && point_in(g_mouse, x, y, sz, sz)) {
    g_drag_gadget = true;
    g_drag_off.x = g_mouse.x - x;
    g_drag_off.y = g_mouse.y - y;
  }
  if (!g_mouse_down && g_drag_gadget) {
    g_drag_gadget = false;
    // treat as a click (no movement) to toggle menu
    int dx = g_mouse.x - (x + g_drag_off.x);
    int dy = g_mouse.y - (y + g_drag_off.y);
    if (abs(dx) + abs(dy) < 4) g_menu_open = !g_menu_open.load();
  }
  if (g_drag_gadget) {
    g_gadget_x = g_mouse.x - g_drag_off.x;
    g_gadget_y = g_mouse.y - g_drag_off.y;
    if (g_gadget_x < 0) g_gadget_x = 0;
    if (g_gadget_y < 0) g_gadget_y = 0;
    if (g_gadget_x > g_w - sz) g_gadget_x = g_w - sz;
    if (g_gadget_y > g_h - sz) g_gadget_y = g_h - sz;
  }
}

// ============================================================
// Overlay drawing — non-menu game stuff
// ============================================================
static void draw_esp(HDC dc) {
  if (!cfg.esp_enabled || !g_battle_model) return;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    float dm = (e.pos - g_view.pos).len();
    if (dm > cfg.esp_range) continue;
    V2 top, bot;
    if (!wts(g_view, e.head + V3{0,0.3f,0}, top)) continue;
    if (!wts(g_view, e.pos, bot)) continue;
    int h = (int)fabsf(bot.y - top.y);
    int w = (int)(h * 0.45f);
    int x = (int)top.x - w/2;
    int y = (int)top.y;
    COLORREF c = e.knocked ? C_WARN : C_RISKY;
    if (cfg.esp_box) {
      if (cfg.esp_box_style == 0) stroke_rect(dc, x, y, w, h, c, 1);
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
      fill_rect(dc, x-6, y, 4, h, RGB(30,30,30));
      fill_rect(dc, x-6, y+(h-bh), 4, bh, RGB(255-hp*2, hp*2, 0));
    }
    if (cfg.esp_snaplines) draw_line(dc, g_w/2, g_h, (int)top.x, (int)top.y, C_ACCENT);
    if (cfg.esp_name || cfg.esp_distance) {
      char buf[48];
      if (cfg.esp_name && cfg.esp_distance) snprintf(buf,sizeof buf,"[%.0fm] %dhp", dm, e.hp);
      else if (cfg.esp_distance) snprintf(buf,sizeof buf,"%.0fm", dm);
      else snprintf(buf,sizeof buf,"%dhp", e.hp);
      draw_text(dc, x + w/2 - text_w(dc,buf,g_font_sm)/2, y - 16, C_TEXT, buf, g_font_sm);
    }
  }
}
static void draw_radar(HDC dc) {
  if (!cfg.radar_enabled) return;
  int sz = 220, ox = g_w - sz - 30, oy = 30;
  fill_rect(dc, ox, oy, sz, sz, RGB(16,20,26));
  stroke_rect(dc, ox, oy, sz, sz, C_BORDER, 1);
  float y = g_view.yaw * 0.0174533f;
  float cosy = cosf(-y), siny = sinf(-y);
  float scale = sz * 0.5f / (float)cfg.radar_range;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    V3 d = e.pos - g_view.pos;
    float rx = d.x*cosy - d.z*siny;
    float rz = d.x*siny + d.z*cosy;
    int px = ox + sz/2 + (int)(rx*scale);
    int py = oy + sz/2 - (int)(rz*scale);
    if (px<ox||px>ox+sz||py<oy||py>oy+sz) continue;
    fill_rect(dc, px-2, py-2, 4, 4, C_RISKY);
  }
  fill_rect(dc, ox+sz/2-2, oy+sz/2-2, 4, 4, C_TEXT);
}
static void draw_aim_fov(HDC dc) {
  if (!cfg.aim_enabled || !cfg.aim_fov_circle) return;
  draw_circle(dc, g_w/2, g_h/2, cfg.aim_radius, C_TEXT);
}

// ============================================================
// Menu window
// ============================================================
static void draw_menu(HDC dc) {
  if (!g_menu_open.load()) return;
  int W = 640, H = 500;
  int X = (g_w - W) / 2;
  int Y = (g_h - H) / 2;
  int TAB_H = 46;
  int FOOT_H = 28;

  // chrome
  fill_rect(dc, X, Y, W, H, C_BG);
  stroke_rect(dc, X, Y, W, H, C_BORDER, 1);

  // header row: title left + tabs
  draw_text(dc, X + 16, Y + 12, C_TEXT_HDR, "TripleSW", g_font_title);
  // tabs right of title
  int tx = X + 160;
  int ty = Y + 14;
  int th = TAB_H - 14;
  for (int i = 0; i < T_COUNT; ++i) {
    const char* t = kTabs[i];
    int tw = text_w(dc, t, g_font_tab) + 20;
    bool hot = point_in(g_mouse, tx, ty, tw, th);
    if (g_mouse_click_fired && hot) g_tab = i;
    if (g_tab == i) {
      draw_text(dc, tx + 10, ty + 2, C_ACCENT, t, g_font_tab);
      fill_rect(dc, tx + 6, ty + th + 6, tw - 12, 2, C_ACCENT);
    } else {
      draw_text(dc, tx + 10, ty + 2, hot ? C_TEXT : C_TEXT_DIM, t, g_font_tab);
    }
    tx += tw;
  }
  draw_line(dc, X, Y + TAB_H, X + W, Y + TAB_H, C_DIVIDER, 1);

  // Two panels: left (Main) + right (sub)
  int body_y = Y + TAB_H + 10;
  int body_h = H - TAB_H - FOOT_H - 10;
  int left_x = X + 16;
  int left_w = (W - 32) / 2 - 8;
  int right_x = X + 16 + left_w + 16;
  int right_w = W - 16 - right_x + X;

  // -- LEFT PANEL ("Main") --
  int ly = widget_section_title(dc, left_x, body_y, "Main");

  // -- RIGHT PANEL header name depends on tab --
  const char* right_title = "";
  switch (g_tab) {
    case T_AIM:      right_title = "Aimbot Visuals"; break;
    case T_VISUAL:   right_title = "World Visuals"; break;
    case T_WORLD:    right_title = "Object Filters"; break;
    case T_MISC:     right_title = "Native Flags"; break;
    case T_LOBBY:    right_title = "Party"; break;
    case T_SKINS:    right_title = "Loadout"; break;
    case T_SETTINGS: right_title = "Overlay"; break;
  }
  int ry = widget_section_title(dc, right_x, body_y, right_title);

  // fill based on tab
  switch (g_tab) {
    case T_AIM: {
      ly = widget_checkbox(dc, left_x, ly, "Aimbot", &cfg.aim_enabled);
      int kw = text_w(dc, key_name(cfg.aim_key), g_font_body);
      draw_text(dc, left_x + left_w - kw - 10, ly - 28 + 1, C_ACCENT, key_name(cfg.aim_key), g_font_body);
      ly = widget_dropdown(dc, left_x, ly, "Type", aim_mode_text());
      ly = widget_dropdown(dc, left_x, ly, "Targets", targets_text());
      ly = widget_dropdown(dc, left_x, ly, "Aim Points", points_text());
      ly = widget_slider  (dc, left_x, ly, "Aim Radius", &cfg.aim_radius, 2, 300, "px");
      ly = widget_checkbox(dc, left_x, ly, "Prediction",     &cfg.aim_prediction);
      ly = widget_checkbox(dc, left_x, ly, "Ignore Knocked", &cfg.aim_skip_knocked);
      ly = widget_checkbox(dc, left_x, ly, "Visible Check",  &cfg.aim_visible_only);
      ly = widget_checkbox(dc, left_x, ly, "Auto Shoot (Risky)", &cfg.aim_auto_shoot, C_RISKY);
      ly = widget_slider  (dc, left_x, ly, "Aimbot Hitchance", &cfg.aim_hitchance, 1, 100, "%");
      ly = widget_checkbox(dc, left_x, ly, "Aimbot Max Distance", &cfg.aim_max_dist_on);
      ly = widget_slider  (dc, left_x, ly, "Max Distance", &cfg.aim_max_dist, 10, 1000, "m");

      ry = widget_checkbox(dc, right_x, ry, "FOV Circle",         &cfg.aim_fov_circle);
      ry = widget_checkbox(dc, right_x, ry, "Dynamic FOV Circle", &cfg.aim_fov_dynamic);
      ry = widget_checkbox(dc, right_x, ry, "Target Line",        &cfg.aim_target_line);
      break;
    }
    case T_VISUAL: {
      ly = widget_checkbox(dc, left_x, ly, "ESP",         &cfg.esp_enabled);
      ly = widget_checkbox(dc, left_x, ly, "Box",         &cfg.esp_box);
      ly = widget_checkbox(dc, left_x, ly, "Skeleton",    &cfg.esp_skeleton);
      ly = widget_checkbox(dc, left_x, ly, "Name",        &cfg.esp_name);
      ly = widget_checkbox(dc, left_x, ly, "Health bar",  &cfg.esp_hp);
      ly = widget_checkbox(dc, left_x, ly, "Distance",    &cfg.esp_distance);
      ly = widget_checkbox(dc, left_x, ly, "Snaplines",   &cfg.esp_snaplines);
      ly = widget_slider  (dc, left_x, ly, "Range",       &cfg.esp_range, 10, 2000, "m");

      ry = widget_dropdown(dc, right_x, ry, "Box Style",
                           cfg.esp_box_style == 0 ? "Full" : "Corner");
      if (click_in(right_x, ry - 42, 280, 30)) cfg.esp_box_style = 1 - cfg.esp_box_style;
      break;
    }
    case T_WORLD: {
      ly = widget_checkbox(dc, left_x, ly, "Loot ESP",       &cfg.world_loot);
      ly = widget_checkbox(dc, left_x, ly, "Vehicle ESP",    &cfg.world_vehicles);
      ly = widget_checkbox(dc, left_x, ly, "Fence Cash ESP", &cfg.world_fence_cash);
      ly = widget_checkbox(dc, left_x, ly, "Container ESP",  &cfg.world_containers);
      break;
    }
    case T_MISC: {
      ly = widget_checkbox(dc, left_x, ly, "Bhop",      &cfg.bhop);
      ly = widget_checkbox(dc, left_x, ly, "No Recoil", &cfg.no_recoil);

      ry = widget_checkbox(dc, right_x, ry, "Flip CheatModel (Risky)",       &cfg.cheatmodel_flip, C_RISKY);
      ry = widget_checkbox(dc, right_x, ry, "Flip AutoAimIntention (Risky)", &cfg.autoaim_native, C_RISKY);
      break;
    }
    case T_LOBBY: {
      ly = widget_checkbox(dc, left_x, ly, "Show Player List", &cfg.show_player_list);
      ly = widget_checkbox(dc, left_x, ly, "Show Clan Tags",   &cfg.show_clan_tags);
      break;
    }
    case T_SKINS: {
      draw_text(dc, left_x, ly + 4, C_TEXT_DIM, "(requires PlayerBattleModel writes)", g_font_sm);
      break;
    }
    case T_SETTINGS: {
      ly = widget_checkbox(dc, left_x, ly, "Radar",    &cfg.radar_enabled);
      ly = widget_slider  (dc, left_x, ly, "Radar Range", &cfg.radar_range, 20, 500, "m");
      ly = widget_checkbox(dc, left_x, ly, "Perf HUD", &cfg.perf_hud);
      ly = widget_slider  (dc, left_x, ly, "Overlay FPS", &cfg.overlay_fps, 30, 240, "");
      ly = widget_keybind (dc, left_x, ly, "Menu Key",   key_name(cfg.key_menu));
      ly = widget_keybind (dc, left_x, ly, "Exit Key",   key_name(cfg.key_exit));
      break;
    }
  }

  // footer
  draw_line(dc, X, Y + H - FOOT_H, X + W, Y + H - FOOT_H, C_DIVIDER, 1);
  draw_text(dc, X + 16, Y + H - FOOT_H + 6, C_TEXT_HDR, "Rob Run", g_font_body);
  char rr[48]; snprintf(rr, sizeof rr, "Menu: %s", key_name(cfg.key_menu));
  int rrw = text_w(dc, rr, g_font_body);
  draw_text(dc, X + W - rrw - 16, Y + H - FOOT_H + 6, C_TEXT_DIM, rr, g_font_body);

  // status strip under the menu (game attach info)
  char st[160];
  if (!g_attached.load()) snprintf(st, sizeof st, "status: driver not loaded (HKLM\\SYSTEM\\NaCoreFilter)");
  else if (!g_battle_model) snprintf(st, sizeof st, "status: attached pid=%lu — resolving BattleModel ...", g_pid);
  else snprintf(st, sizeof st, "status: live  pid=%lu  base=0x%llX  BattleModel=0x%llX  ents=%zu  fps=%.0f",
                g_pid, (unsigned long long)g_base, (unsigned long long)g_battle_model,
                g_ents.size(), g_fps.load());
  draw_text(dc, X + 16, Y + H + 10, C_TEXT_DIM, st, g_font_sm);
}

static void render_scene(HDC dc) {
  fill_rect(dc, 0, 0, g_w, g_h, RGB(0,0,0));
  draw_aim_fov(dc);
  draw_esp(dc);
  draw_radar(dc);
  if (cfg.perf_hud) {
    char buf[128];
    snprintf(buf, sizeof buf, "fps %.0f  snap %.1fms  ents %zu  pid %lu",
             g_fps.load(), g_snap_ms.load(), g_ents.size(), g_pid);
    draw_text(dc, 20, g_h - 26, RGB(180,255,180), buf, g_font_sm);
  }
  draw_gadget(dc);
  draw_menu(dc);
}

// ============================================================
// Win32 wiring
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
  g_font_title = CreateFontA(22,0,0,0,FW_BOLD,  0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
  g_font_tab   = CreateFontA(16,0,0,0,FW_SEMIBOLD,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
  g_font_body  = CreateFontA(15,0,0,0,FW_NORMAL,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
  g_font_sm    = CreateFontA(13,0,0,0,FW_NORMAL,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
  g_view.w = g_w; g_view.h = g_h;
  return true;
}

static void overlay_present() {
  HDC dc = GetDC(g_hwnd);
  render_scene(g_memDC);
  BitBlt(dc, 0, 0, g_w, g_h, g_memDC, 0, 0, SRCCOPY);
  ReleaseDC(g_hwnd, dc);
}

static void update_click_through() {
  LONG ex = GetWindowLongW(g_hwnd, GWL_EXSTYLE);
  // When menu open OR gadget being interacted with, catch clicks
  bool needInput = g_menu_open.load() || g_drag_gadget || point_in(g_mouse, g_gadget_x, g_gadget_y, 36, 36);
  LONG want = needInput ? (ex & ~WS_EX_TRANSPARENT) : (ex | WS_EX_TRANSPARENT);
  if (want != ex) SetWindowLongW(g_hwnd, GWL_EXSTYLE, want);
}

static void poll_mouse_input() {
  GetCursorPos(&g_mouse);
  g_mouse_prev = g_mouse_down;
  g_mouse_down = khold(VK_LBUTTON);
  g_mouse_click_fired = (g_mouse_down && !g_mouse_prev);
  update_click_through();
}

static void poll_hotkeys() {
  static bool prev_menu = false, prev_exit = false;
  bool cur_menu = khold(cfg.key_menu);
  bool cur_exit = khold(cfg.key_exit);
  if (cur_menu && !prev_menu) g_menu_open = !g_menu_open.load();
  if (cur_exit && !prev_exit) g_run = false;
  prev_menu = cur_menu; prev_exit = cur_exit;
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
    poll_mouse_input();
    poll_hotkeys();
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
  DeleteObject(g_font_title); DeleteObject(g_font_tab);
  DeleteObject(g_font_body);  DeleteObject(g_font_sm);
  DestroyWindow(g_hwnd);
  return 0;
}
