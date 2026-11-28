// robrun_cheat.exe — Unity IL2CPP cheat for ROB RUN.
// Reads/writes via the NaCoreFilter shared-memory driver (sc_client).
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
// Config / state
// ============================================================
struct Cfg {
  bool  esp_enabled  = true;
  bool  esp_box      = true;
  bool  esp_name     = true;
  bool  esp_hp       = true;
  bool  esp_snaplines= false;
  bool  team_check   = true;
  float esp_range    = 500.f;      // meters

  bool  aim_enabled  = true;
  int   aim_key      = VK_RBUTTON; // 0x02
  float aim_fov      = 6.f;
  float aim_smooth   = 4.f;

  bool  trigger_enabled = false;
  int   trigger_key  = VK_MENU;    // ALT
  float trigger_fov  = 1.0f;

  bool  radar_enabled= true;
  float radar_range  = 200.f;

  bool  cheatmodel_flip   = false;  // write-stub mode
  bool  autoaim_native    = false;  // native auto-aim flip
  bool  cheatspeed        = false;  // CheatSprintModifier override

  bool  perf_hud     = true;
  int   overlay_fps  = 125;
  int   key_menu     = VK_F1;
  int   key_exit     = VK_END;
} cfg;

static std::atomic<bool> g_run{true};
static std::atomic<bool> g_menu_open{true};
static std::atomic<bool> g_attached{false};
static std::atomic<float> g_fps{0}, g_snap_ms{0};
static DWORD   g_pid    = 0;
static UINT64  g_base   = 0;
static UINT64  g_battle_model = 0;    // resolved at attach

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
// Pattern scanner (operates on a buffer we read via the driver)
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

// ============================================================
// Target discovery (toolhelp first; EAC may hide so psapi fallback)
// ============================================================
static DWORD find_pid_by_name(const wchar_t* name) {
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  PROCESSENTRY32W pe{ sizeof pe };
  DWORD pid = 0;
  if (snap != INVALID_HANDLE_VALUE) {
    if (Process32FirstW(snap, &pe))
      do { if (_wcsicmp(pe.szExeFile, name) == 0) { pid = pe.th32ProcessID; break; } }
      while (Process32NextW(snap, &pe));
    CloseHandle(snap);
  }
  if (pid) return pid;
  // psapi fallback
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

// ============================================================
// Resolve BattleModel through the sig chain
// ============================================================
static bool resolve_battle_model() {
  if (!g_pid) return false;
  // 1. get image base via the driver (uses KeStackAttachProcess)
  g_base = NaGetBase(g_pid);
  if (!g_base) return false;

  // 2. read PE header to compute SizeOfImage
  uint8_t dos[64]; if (!NaRead(g_pid, g_base, sizeof dos, dos)) return false;
  if (dos[0] != 'M' || dos[1] != 'Z') return false;
  uint32_t e_lfanew = *(uint32_t*)(dos + 0x3C);
  uint8_t nt[0x108]; if (!NaRead(g_pid, g_base + e_lfanew, sizeof nt, nt)) return false;
  // IMAGE_NT_HEADERS64: Signature(4) + FileHeader(20) + OptionalHeader
  uint32_t SizeOfImage = *(uint32_t*)(nt + 4 + 20 + 56);
  if (SizeOfImage < 0x1000 || SizeOfImage > 0x40000000) return false;

  // 3. Read the game text into a local buffer. Typical UE/Unity exe
  // SizeOfImage is 100-800MB. We pull in 16MB chunks and scan each.
  constexpr size_t CHUNK = 16 * 1024 * 1024;
  std::vector<uint8_t> buf(CHUNK);

  // 4. Try each Game::TypeInfo pattern
  uint64_t game_ptr = 0;
  for (auto& pat : sig::Game_TypeInfo) {
    auto needle = parse_pattern(pat.pattern);
    for (uint64_t off = 0; off < SizeOfImage; off += CHUNK - 32) {
      size_t n = (SizeOfImage - off < CHUNK) ? (size_t)(SizeOfImage - off) : CHUNK;
      if (!NaRead(g_pid, g_base + off, (UINT32)n, buf.data())) continue;
      size_t hit = find_pattern(buf.data(), n, needle);
      if (hit == SIZE_MAX) continue;
      // RIP-relative resolve
      uint64_t sig_addr = g_base + off + hit;
      int32_t rel = *(int32_t*)(buf.data() + hit + pat.disp_off);
      uint64_t abs = sig_addr + pat.inst_len + (int64_t)rel;
      // Deref chain: [abs] → Game singleton
      uint64_t gameptr = NaRead<uint64_t>(g_pid, abs);
      if (!gameptr) continue;
      // Game has BattleModel somewhere in its vtable/fields. We navigate via
      // the known offset chain; however the exact "Game -> BattleModel" step
      // isn't in the public offsets dump, so we scan around.
      // Heuristic: BattleModel is a direct child pointer within the first
      // 0x200 bytes of the Game singleton.
      uint8_t probe[0x200];
      if (!NaRead(g_pid, gameptr, sizeof probe, probe)) continue;
      // Try each pointer-aligned slot and verify by reading a known field
      // (BattleModel::BattleEntitiesModel at +0x90 should be another ptr).
      for (size_t i = 0x10; i < sizeof probe; i += 8) {
        uint64_t candidate = *(uint64_t*)(probe + i);
        if (candidate < 0x10000 || candidate > 0x7FFFFFFFFFFF) continue;
        uint64_t be_ptr = NaRead<uint64_t>(g_pid, candidate + off::BattleModel::BattleEntitiesModel);
        if (be_ptr < 0x10000 || be_ptr > 0x7FFFFFFFFFFF) continue;
        uint64_t player_ptr = NaRead<uint64_t>(g_pid, be_ptr + off::BattleEntitiesModel::Player);
        if (player_ptr < 0x10000 || player_ptr > 0x7FFFFFFFFFFF) continue;
        // Looks valid.
        g_battle_model = candidate;
        return true;
      }
      game_ptr = gameptr;
    }
    if (game_ptr) break;
  }
  return false;
}

// ============================================================
// Entity snapshot (per-frame read)
// ============================================================
struct Entity { uint64_t actor{}; V3 pos{}, head{}; int hp=100; bool valid=false; std::string name; };
struct View   { V3 pos; float yaw, pitch, fov; int w=1920, h=1080; };
static std::vector<Entity> g_ents;
static View g_view;

static bool read_world_entities(uint64_t battle_model, std::vector<Entity>& out) {
  uint64_t be = NaRead<uint64_t>(g_pid, battle_model + off::BattleModel::BattleEntitiesModel);
  if (!be) return false;
  uint64_t we = NaRead<uint64_t>(g_pid, be + off::BattleEntitiesModel::worldEntitiesModel);
  if (!we) return false;
  // BattleCharacters is a Dictionary/Enum — we treat as a pointer-array wrapper.
  // offsets.hpp WorldEntitiesModel::battleCharacters at 0x18, uppercase BattleCharacters at 0x488 (preferred public API).
  uint64_t list = NaRead<uint64_t>(g_pid, we + off::WorldEntitiesModel::BattleCharacters);
  if (!list) return false;
  // Unity Il2Cpp Dictionary/List layout varies; typical List<T> has:
  //   [0x10] items_array (T[])
  //   [0x18] size (int32)
  uint64_t arr = NaRead<uint64_t>(g_pid, list + 0x10);
  int32_t  cnt = NaRead<int32_t >(g_pid, list + 0x18);
  if (cnt <= 0 || cnt > 256) return false;
  // Array header: [0x20] first element (Il2Cpp Array layout)
  out.clear(); out.reserve((size_t)cnt);
  for (int i = 0; i < cnt; ++i) {
    uint64_t ch = NaRead<uint64_t>(g_pid, arr + 0x20 + i*8);
    if (!ch) continue;
    Entity e{}; e.actor = ch;
    // Transform: BattleCharacterModel::Transform at 0x58 → CharacterTransformModel
    uint64_t tr = NaRead<uint64_t>(g_pid, ch + off::BattleCharacterModel::Transform);
    if (tr) {
      e.pos.x = NaRead<float>(g_pid, tr + off::CharacterTransformModel::X);
      e.pos.y = NaRead<float>(g_pid, tr + off::CharacterTransformModel::Y);
      e.pos.z = NaRead<float>(g_pid, tr + off::CharacterTransformModel::Z);
    }
    // HP: BattleCharacterModel::PrivateModel at 0x10 → + 0x1A8 (Health)
    uint64_t pm = NaRead<uint64_t>(g_pid, ch + off::BattleCharacterModel::PrivateModel);
    if (pm) {
      uint64_t hm = NaRead<uint64_t>(g_pid, pm + 0x1A8);  // BattleCharacterPrivateModel::Health
      if (hm) e.hp = NaRead<int32_t>(g_pid, hm + off::HealthModel::health);
    }
    // IsDead: BattleCharacterModel::IsDead at 0xF0 (holder → bool inside)
    uint64_t dd = NaRead<uint64_t>(g_pid, ch + off::BattleCharacterModel::IsDead);
    if (dd) {
      bool is_dead = NaRead<uint8_t>(g_pid, dd + 0x10) != 0;
      if (is_dead) continue;
    }
    e.head = { e.pos.x, e.pos.y + 1.7f, e.pos.z };
    e.valid = true;
    out.push_back(std::move(e));
  }
  return true;
}

static bool read_view(uint64_t battle_model, View& v) {
  uint64_t cam = NaRead<uint64_t>(g_pid, battle_model + off::BattleModel::BattleCameraModel);
  if (!cam) return false;
  v.pos.x = NaRead<float>(g_pid, cam + off::BattleCameraModel::Position + 0);
  v.pos.y = NaRead<float>(g_pid, cam + off::BattleCameraModel::Position + 4);
  v.pos.z = NaRead<float>(g_pid, cam + off::BattleCameraModel::Position + 8);
  float ox = NaRead<float>(g_pid, cam + off::BattleCameraModel::Orientation + 0);
  float oy = NaRead<float>(g_pid, cam + off::BattleCameraModel::Orientation + 4);
  v.yaw   = oy;
  v.pitch = ox;
  v.fov   = 75.f;  // Unity default; pull from SensorCamera if exposed
  return true;
}

// Camera-matrix WTS (matches Unity perspective camera)
static bool wts(const View& v, const V3& w, V2& out) {
  float sy = sinf(v.yaw*0.0174533f), cy = cosf(v.yaw*0.0174533f);
  float sp = sinf(v.pitch*0.0174533f), cp = cosf(v.pitch*0.0174533f);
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
// Write-stub mode: flip native cheat flags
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

// Aim target picker + mouse mover
static void do_aim() {
  if (!cfg.aim_enabled || !khold(cfg.aim_key)) return;
  const Entity* best = nullptr; float bf = cfg.aim_fov;
  float cx = g_view.w*0.5f, cyn = g_view.h*0.5f;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    V2 s; if (!wts(g_view, e.head, s)) continue;
    float dx = s.x-cx, dy = s.y-cyn;
    float ang = sqrtf(dx*dx+dy*dy)/(g_view.h*0.5f)*(g_view.fov*0.5f);
    if (ang < bf) { bf = ang; best = &e; }
  }
  if (!best) return;
  V2 s; if (!wts(g_view, best->head, s)) return;
  float sm = cfg.aim_smooth <= 1.f ? 1.f : cfg.aim_smooth;
  int mx = (int)((s.x-cx)/sm), my = (int)((s.y-cyn)/sm);
  if (mx || my) mmove(mx, my);
}

static void do_trigger() {
  using clk = std::chrono::steady_clock;
  static auto fire_until = clk::now(), ready = clk::now();
  auto now = clk::now();
  if (now >= fire_until && fire_until > ready) { mup(); ready = now + std::chrono::milliseconds(25); }
  if (!cfg.trigger_enabled || !khold(cfg.trigger_key) || now < ready) return;
  const Entity* best = nullptr; float bf = cfg.trigger_fov;
  float cx = g_view.w*0.5f, cyn = g_view.h*0.5f;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    V2 s; if (!wts(g_view, e.head, s)) continue;
    float dx = s.x-cx, dy = s.y-cyn;
    float ang = sqrtf(dx*dx+dy*dy)/(g_view.h*0.5f)*(g_view.fov*0.5f);
    if (ang < bf) { bf = ang; best = &e; }
  }
  if (best) { mdown(); fire_until = now + std::chrono::milliseconds(35); }
}

// ============================================================
// Worker — per-frame snapshot
// ============================================================
static void worker() {
  using namespace std::chrono_literals;
  while (g_run.load()) {
    if (!g_attached) { std::this_thread::sleep_for(500ms); continue; }
    auto t0 = std::chrono::steady_clock::now();
    read_view(g_battle_model, g_view);
    std::vector<Entity> ents;
    if (read_world_entities(g_battle_model, ents)) g_ents = std::move(ents);
    do_aim();
    do_trigger();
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
static int g_w, g_h; static HFONT g_font, g_fontSm;

static void fill_rect(HDC dc, int x, int y, int w, int h, COLORREF c) { RECT r{x,y,x+w,y+h}; HBRUSH b=CreateSolidBrush(c); FillRect(dc,&r,b); DeleteObject(b); }
static void draw_rect(HDC dc, int x, int y, int w, int h, COLORREF c, int t=1) {
  HPEN p=CreatePen(PS_SOLID,t,c); HGDIOBJ op=SelectObject(dc,p); HGDIOBJ ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
  Rectangle(dc,x,y,x+w,y+h); SelectObject(dc,op); SelectObject(dc,ob); DeleteObject(p);
}
static void draw_line(HDC dc, int x1, int y1, int x2, int y2, COLORREF c) {
  HPEN p=CreatePen(PS_SOLID,1,c); HGDIOBJ op=SelectObject(dc,p);
  MoveToEx(dc,x1,y1,nullptr); LineTo(dc,x2,y2); SelectObject(dc,op); DeleteObject(p);
}
static void draw_text(HDC dc, int x, int y, COLORREF c, const char* s, HFONT f=nullptr) {
  HGDIOBJ of = f ? SelectObject(dc,f) : SelectObject(dc,g_font);
  SetBkMode(dc,TRANSPARENT);
  SetTextColor(dc,RGB(0,0,0)); TextOutA(dc,x+1,y+1,s,(int)strlen(s));
  SetTextColor(dc,c);           TextOutA(dc,x,y,s,(int)strlen(s));
  SelectObject(dc,of);
}
static void draw_circle(HDC dc, int cx, int cy, int r, COLORREF c) {
  HPEN p=CreatePen(PS_SOLID,1,c); HGDIOBJ op=SelectObject(dc,p); HGDIOBJ ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
  Ellipse(dc,cx-r,cy-r,cx+r,cy+r); SelectObject(dc,op); SelectObject(dc,ob); DeleteObject(p);
}

static void render_scene(HDC dc) {
  fill_rect(dc, 0, 0, g_w, g_h, RGB(0,0,0));
  if (!g_attached.load()) {
    draw_text(dc, g_w/2-200, g_h/2, RGB(255,100,100),
              "robrun_cheat: driver NOT loaded (HKLM\\SYSTEM\\NaCoreFilter missing)");
    draw_text(dc, g_w/2-200, g_h/2+20, RGB(255,200,100),
              "Load the kernel driver first, then relaunch this exe.");
    return;
  }
  if (!g_battle_model) {
    draw_text(dc, g_w/2-200, g_h/2, RGB(255,200,0),
              "attached to game — resolving BattleModel ...");
    return;
  }
  if (cfg.aim_enabled) {
    int r = (int)((cfg.aim_fov / (g_view.fov*0.5f)) * (g_view.h*0.5f));
    draw_circle(dc, g_w/2, g_h/2, r, RGB(200,200,200));
  }
  if (cfg.esp_enabled) {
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
      COLORREF c = RGB(255,80,80);
      if (cfg.esp_box) draw_rect(dc, x, y, w, h, c, 1);
      if (cfg.esp_hp) {
        int hp = e.hp < 0 ? 0 : (e.hp > 100 ? 100 : e.hp);
        int bh = h * hp / 100;
        fill_rect(dc, x-6, y, 4, h, RGB(30,30,30));
        fill_rect(dc, x-6, y+(h-bh), 4, bh, RGB(255-hp*2, hp*2, 0));
      }
      if (cfg.esp_snaplines) draw_line(dc, g_w/2, g_h, (int)top.x, (int)top.y, RGB(80,255,120));
      if (cfg.esp_name) {
        char buf[64]; snprintf(buf,sizeof buf,"[%.0fm] %dhp", dm, e.hp);
        draw_text(dc, x + w/2 - 30, y - 16, RGB(255,255,255), buf);
      }
    }
  }
  if (cfg.radar_enabled) {
    int sz = 220, ox = 30, oy = 30;
    fill_rect(dc, ox, oy, sz, sz, RGB(20,20,20));
    draw_rect(dc, ox, oy, sz, sz, RGB(180,180,180), 1);
    float y = g_view.yaw * 0.0174533f;
    float cosy = cosf(-y), siny = sinf(-y);
    float scale = sz * 0.5f / cfg.radar_range;
    for (auto& e : g_ents) {
      if (!e.valid) continue;
      V3 d = e.pos - g_view.pos;
      float rx = d.x*cosy - d.z*siny;
      float rz = d.x*siny + d.z*cosy;
      int px = ox + sz/2 + (int)(rx*scale);
      int py = oy + sz/2 - (int)(rz*scale);
      if (px<ox||px>ox+sz||py<oy||py>oy+sz) continue;
      fill_rect(dc, px-2, py-2, 4, 4, RGB(255,80,80));
    }
    fill_rect(dc, ox+sz/2-2, oy+sz/2-2, 4, 4, RGB(255,255,255));
  }
  if (cfg.perf_hud) {
    char buf[160];
    snprintf(buf, sizeof buf, "pid %lu  base 0x%llX  battlemodel 0x%llX  fps %.0f  ents %zu",
             g_pid, (unsigned long long)g_base, (unsigned long long)g_battle_model,
             g_fps.load(), g_ents.size());
    draw_text(dc, 20, g_h - 26, RGB(180,255,180), buf);
  }
  if (g_menu_open.load()) {
    int mx = 40, my = 260, mw = 360, mh = 440;
    fill_rect(dc, mx, my, mw, mh, RGB(22,14,40));
    draw_rect(dc, mx, my, mw, mh, RGB(180,120,255), 2);
    draw_text(dc, mx + 14, my + 10, RGB(220,180,255), "robrun_cheat -- ollie bench");
    draw_text(dc, mx + 14, my + 32, RGB(200,200,200), "F1 toggle | END exit", g_fontSm);
    auto row = [&](int i, const char* label, bool on, const char* key) {
      int ry = my + 60 + i * 24;
      COLORREF c = on ? RGB(120,255,160) : RGB(180,180,180);
      char buf[96]; snprintf(buf,sizeof buf,"[%s]  %-26s  %s", on?"x":" ", label, key);
      draw_text(dc, mx + 14, ry, c, buf);
    };
    row(0,  "ESP",                cfg.esp_enabled,     "F2");
    row(1,  "ESP box",            cfg.esp_box,         "F3");
    row(2,  "ESP name/HP",        cfg.esp_name,        "F4");
    row(3,  "Snaplines",          cfg.esp_snaplines,   "F5");
    row(4,  "Aimbot",             cfg.aim_enabled,     "F6");
    row(5,  "Trigger",            cfg.trigger_enabled, "F7");
    row(6,  "Radar",              cfg.radar_enabled,   "F8");
    row(7,  "Flip CheatModel",    cfg.cheatmodel_flip, "F9");
    row(8,  "Flip AutoAim native",cfg.autoaim_native,  "F10");
    row(9,  "Perf HUD",           cfg.perf_hud,        "F11");
    char buf[80];
    snprintf(buf, sizeof buf, "aim fov %.1f  smooth %.1f  range %.0fm",
             cfg.aim_fov, cfg.aim_smooth, cfg.esp_range);
    draw_text(dc, mx + 14, my + 60 + 10*24 + 10, RGB(220,220,220), buf, g_fontSm);
  }
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
  return DefWindowProcW(h,m,w,l);
}

static bool overlay_init() {
  g_w = GetSystemMetrics(SM_CXSCREEN);
  g_h = GetSystemMetrics(SM_CYSCREEN);
  WNDCLASSEXW wc{ sizeof wc, CS_HREDRAW|CS_VREDRAW, WndProc, 0, 0,
    GetModuleHandleW(nullptr), nullptr, LoadCursor(nullptr, IDC_ARROW),
    nullptr, nullptr, L"ollie_rb_ov", nullptr };
  RegisterClassExW(&wc);
  g_hwnd = CreateWindowExW(
    WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
    wc.lpszClassName, L"NaClient", WS_POPUP,
    0, 0, g_w, g_h, nullptr, nullptr, wc.hInstance, nullptr);
  if (!g_hwnd) return false;
  SetLayeredWindowAttributes(g_hwnd, RGB(0,0,0), 0, LWA_COLORKEY);
  ShowWindow(g_hwnd, SW_SHOW); UpdateWindow(g_hwnd);
  HDC dc = GetDC(g_hwnd);
  g_memDC = CreateCompatibleDC(dc);
  g_memBmp = CreateCompatibleBitmap(dc, g_w, g_h);
  SelectObject(g_memDC, g_memBmp);
  ReleaseDC(g_hwnd, dc);
  g_font   = CreateFontA(16,0,0,0,FW_BOLD,  0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Consolas");
  g_fontSm = CreateFontA(13,0,0,0,FW_NORMAL,0,0,0,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Consolas");
  g_view.w = g_w; g_view.h = g_h;
  return true;
}

static void overlay_present() {
  HDC dc = GetDC(g_hwnd);
  render_scene(g_memDC);
  BitBlt(dc, 0, 0, g_w, g_h, g_memDC, 0, 0, SRCCOPY);
  ReleaseDC(g_hwnd, dc);
}

static void poll_hotkeys() {
  static bool prev[13] = {};
  struct K { int vk; bool* flag; };
  K keys[] = {
    { VK_F1,  nullptr },
    { VK_F2,  &cfg.esp_enabled },
    { VK_F3,  &cfg.esp_box },
    { VK_F4,  &cfg.esp_name },
    { VK_F5,  &cfg.esp_snaplines },
    { VK_F6,  &cfg.aim_enabled },
    { VK_F7,  &cfg.trigger_enabled },
    { VK_F8,  &cfg.radar_enabled },
    { VK_F9,  &cfg.cheatmodel_flip },
    { VK_F10, &cfg.autoaim_native },
    { VK_F11, &cfg.perf_hud },
    { VK_END, nullptr },
  };
  for (int i = 0; i < (int)(sizeof keys/sizeof keys[0]); ++i) {
    bool cur = khold(keys[i].vk);
    if (cur && !prev[i]) {
      if (keys[i].vk == VK_F1)  g_menu_open = !g_menu_open.load();
      else if (keys[i].vk == VK_END) g_run = false;
      else if (keys[i].flag) *keys[i].flag = !*keys[i].flag;
    }
    prev[i] = cur;
  }
}

// ============================================================
// Attach loop: find pid → NaInit → resolve BattleModel
// ============================================================
static void attach_loop() {
  while (g_run.load()) {
    if (g_attached.load()) { std::this_thread::sleep_for(std::chrono::seconds(5)); continue; }
    if (!NaInit()) {
      // driver not loaded yet
      std::this_thread::sleep_for(std::chrono::seconds(2));
      continue;
    }
    g_pid = find_pid_by_name(L"ROB RUN.exe");
    if (!g_pid) { NaClose(); std::this_thread::sleep_for(std::chrono::seconds(2)); continue; }
    if (!resolve_battle_model()) { NaClose(); std::this_thread::sleep_for(std::chrono::seconds(2)); continue; }
    g_attached = true;
  }
}

// ============================================================
// Main
// ============================================================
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
  DeleteObject(g_font); DeleteObject(g_fontSm);
  DestroyWindow(g_hwnd);
  return 0;
}
