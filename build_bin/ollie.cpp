// UpdateAgent.exe — robrun external, single-file win32 build.
// Built by Olivia — https://discord.gg/ojailbreaks
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <dwmapi.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <math.h>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>
#include <algorithm>
#include <cstdint>

// ----------------------------- OFFSETS (FILL per build) -----------------------------
namespace off {
  static const wchar_t* kProcess = L"RobRun-Win64-Shipping.exe";
  static const wchar_t* kModule  = L"RobRun-Win64-Shipping.exe";
  constexpr uintptr_t UWorld           = 0x0A1B2C30;
  constexpr uintptr_t OwningGameInst   = 0x1C0;
  constexpr uintptr_t LocalPlayers     = 0x38;
  constexpr uintptr_t PlayerController = 0x30;
  constexpr uintptr_t AckPawn          = 0x340;
  constexpr uintptr_t PlayerState      = 0x2A8;
  constexpr uintptr_t PersistentLevel  = 0x30;
  constexpr uintptr_t AActors          = 0xA0;
  constexpr uintptr_t AActorsCount     = 0xA8;
  constexpr uintptr_t RootComponent    = 0x1A0;
  constexpr uintptr_t ActorLocation    = 0x11C;
  constexpr uintptr_t Mesh             = 0x328;
  constexpr uintptr_t BoneArray        = 0x5A0;
  constexpr uintptr_t CompToWorld      = 0x1F0;
  constexpr uintptr_t Health           = 0x4E0;
  constexpr uintptr_t Team             = 0x88;
  constexpr uintptr_t IsDead           = 0x6A8;
  constexpr uintptr_t IsKnocked        = 0x6A9;
  constexpr uintptr_t PlayerName       = 0x3E8;
  constexpr uintptr_t PlayerRole       = 0x3F0;
  constexpr uintptr_t PlayerCamMgr     = 0x348;
  constexpr uintptr_t CameraCache      = 0x1210;
  constexpr uintptr_t CamLoc           = 0x10;
  constexpr uintptr_t CamRot           = 0x1C;
  constexpr uintptr_t CamFov           = 0x28;
  constexpr uintptr_t MovementComp     = 0x2E0;
  constexpr uintptr_t MovementMode     = 0x205;
  enum Bone { Head = 110, Pelvis = 1, Spine2 = 4 };
}

// ----------------------------- math / vec -----------------------------
struct Vec3 { float x{}, y{}, z{};
  Vec3 operator-(const Vec3& o) const { return {x-o.x, y-o.y, z-o.z}; }
  Vec3 operator+(const Vec3& o) const { return {x+o.x, y+o.y, z+o.z}; }
  float len() const { return sqrtf(x*x+y*y+z*z); } };
struct Vec2 { float x{}, y{}; };
struct Rot  { float pitch{}, yaw{}, roll{}; };

// ----------------------------- memory -----------------------------
struct Mem {
  HANDLE h{}; DWORD pid{}; uintptr_t base{}; size_t msize{};
  bool attach(const wchar_t* proc, const wchar_t* mod) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{ sizeof pe }; pid = 0;
    if (Process32FirstW(snap, &pe))
      do { if (_wcsicmp(pe.szExeFile, proc) == 0) { pid = pe.th32ProcessID; break; } }
      while (Process32NextW(snap, &pe));
    CloseHandle(snap);
    if (!pid) return false;
    h = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!h) return false;
    HANDLE ms = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (ms == INVALID_HANDLE_VALUE) { detach(); return false; }
    MODULEENTRY32W me{ sizeof me }; bool ok = false;
    if (Module32FirstW(ms, &me))
      do { if (_wcsicmp(me.szModule, mod) == 0) { base = (uintptr_t)me.modBaseAddr; msize = me.modBaseSize; ok = true; break; } }
      while (Module32NextW(ms, &me));
    CloseHandle(ms);
    if (!ok) { detach(); return false; }
    return true;
  }
  void detach() { if (h) CloseHandle(h); h=nullptr; pid=0; base=0; msize=0; }
  bool ok() const { return h && base; }
  bool read_raw(uintptr_t a, void* b, size_t n) const {
    if (!h || !a) return false; SIZE_T g=0;
    return ReadProcessMemory(h,(LPCVOID)a,b,n,&g) && g==n;
  }
  bool write_raw(uintptr_t a, const void* b, size_t n) const {
    if (!h || !a) return false; SIZE_T g=0;
    return WriteProcessMemory(h,(LPVOID)a,b,n,&g) && g==n;
  }
  template<class T> T read(uintptr_t a) const { T v{}; read_raw(a,&v,sizeof v); return v; }
  template<class T> bool write(uintptr_t a, const T& v) const { return write_raw(a,&v,sizeof v); }
  std::string read_fstring(uintptr_t fs) const {
    uintptr_t d = read<uintptr_t>(fs); int32_t n = read<int32_t>(fs+8);
    if (!d || n <= 0 || n > 256) return {};
    std::vector<wchar_t> w(n);
    if (!read_raw(d, w.data(), n*sizeof(wchar_t))) return {};
    std::string s; s.reserve(n);
    for (auto c : w) if (c) s.push_back((char)c);
    return s;
  }
} g_mem;

// ----------------------------- config -----------------------------
struct Config {
  bool aim_enabled = true;
  bool silent_aim = false;
  int  aim_key = 0x02;
  float aim_fov = 6.f;
  float aim_smooth = 4.f;
  int  aim_bone = 0;
  bool trigger_enabled = false;
  int  trigger_key = 0x12;
  float trigger_fov = 0.8f;
  bool norecoil = false;
  float norecoil_strength = 0.9f;
  bool bhop = false;
  bool esp_enabled = true;
  bool esp_box = true;
  bool esp_skel = true;
  bool esp_name = true;
  bool esp_hp = true;
  bool esp_snap = false;
  float esp_range = 1000.f;
  bool team_check = true;
  bool hide_dead = true;
  bool show_knocked = true;
  int low_hp = 30;
  bool low_hp_warn = true;
  bool radar = true;
  float radar_range = 150.f;
  bool noclip = false;
  bool freecam = false;
  bool perf_hud = true;
  int overlay_fps = 125;
  int key_menu = VK_F1;
  int key_exit = VK_END;
  int key_freec = VK_F9;
} cfg;

// ----------------------------- snapshot -----------------------------
struct Entity {
  uintptr_t actor{}, mesh{}, state{};
  Vec3 origin{}, head{};
  int team=-1, health=0;
  bool dead=true, knocked=false, valid=false;
  std::string name;
  std::vector<Vec3> bones;
};
struct View { Vec3 pos; Rot rot; float fov{90}; int w=1920, h=1080; };
struct Snapshot { View view; uintptr_t local_actor{}; int local_team=-1; std::vector<Entity> ents; };
static Snapshot g_snap;
static std::atomic<bool> g_run{true};
static std::atomic<bool> g_menu_open{true};
static std::atomic<float> g_fps{0};
static std::atomic<float> g_snap_ms{0};

// ----------------------------- sdk / wts -----------------------------
static Vec3 bone_world(uintptr_t mesh, int idx) {
  if (!mesh) return {};
  uintptr_t arr = g_mem.read<uintptr_t>(mesh + off::BoneArray);
  if (!arr) return {};
  constexpr size_t kSz = 48;
  uintptr_t b = arr + idx * kSz;
  Vec3 t = g_mem.read<Vec3>(b + 16);
  struct Q { float x,y,z,w; };
  Q q = g_mem.read<Q>(mesh + off::CompToWorld);
  Vec3 ct = g_mem.read<Vec3>(mesh + off::CompToWorld + 16);
  float xx=q.x*q.x, yy=q.y*q.y, zz=q.z*q.z;
  float xy=q.x*q.y, xz=q.x*q.z, yz=q.y*q.z;
  float wx=q.w*q.x, wy=q.w*q.y, wz=q.w*q.z;
  Vec3 r = {
    (1-2*(yy+zz))*t.x + 2*(xy-wz)*t.y + 2*(xz+wy)*t.z,
    2*(xy+wz)*t.x + (1-2*(xx+zz))*t.y + 2*(yz-wx)*t.z,
    2*(xz-wy)*t.x + 2*(yz+wx)*t.y + (1-2*(xx+yy))*t.z };
  return { r.x+ct.x, r.y+ct.y, r.z+ct.z };
}

static bool world_to_screen(const View& v, const Vec3& w, Vec2& out) {
  float sp=sinf(v.rot.yaw*0.0174533f), cp=cosf(v.rot.yaw*0.0174533f);
  float sr=sinf(v.rot.pitch*0.0174533f), cr=cosf(v.rot.pitch*0.0174533f);
  Vec3 fwd{cp*cr,sp*cr,-sr}, right{-sp,cp,0}, up{cp*sr,sp*sr,cr};
  Vec3 d = w - v.pos;
  float xf = d.x*fwd.x + d.y*fwd.y + d.z*fwd.z;
  if (xf < 1.f) return false;
  float xr = d.x*right.x + d.y*right.y + d.z*right.z;
  float xu = d.x*up.x + d.y*up.y + d.z*up.z;
  float sw = v.w*0.5f, sh = v.h*0.5f;
  float sfov = sw / tanf(v.fov*0.5f*0.0174533f);
  out.x = sw + xr*sfov/xf;
  out.y = sh - xu*sfov/xf;
  return out.x>=0 && out.y>=0 && out.x<=v.w && out.y<=v.h;
}

static void refresh(Snapshot& s) {
  if (!g_mem.ok()) return;
  uintptr_t uw = g_mem.read<uintptr_t>(g_mem.base + off::UWorld);
  if (!uw) return;
  uintptr_t gi = g_mem.read<uintptr_t>(uw + off::OwningGameInst);
  uintptr_t lpa = g_mem.read<uintptr_t>(gi + off::LocalPlayers);
  uintptr_t lp = g_mem.read<uintptr_t>(lpa);
  uintptr_t pc = g_mem.read<uintptr_t>(lp + off::PlayerController);
  if (!pc) return;
  uintptr_t pawn = g_mem.read<uintptr_t>(pc + off::AckPawn);
  uintptr_t pmgr = g_mem.read<uintptr_t>(pc + off::PlayerCamMgr);
  s.view.pos = g_mem.read<Vec3>(pmgr + off::CameraCache + off::CamLoc);
  Vec3 rr = g_mem.read<Vec3>(pmgr + off::CameraCache + off::CamRot);
  s.view.rot = { rr.x, rr.y, rr.z };
  s.view.fov = g_mem.read<float>(pmgr + off::CameraCache + off::CamFov);
  if (s.view.fov < 1.f) s.view.fov = 90.f;
  s.local_actor = pawn;
  uintptr_t lps = pawn ? g_mem.read<uintptr_t>(pawn + off::PlayerState) : 0;
  s.local_team = lps ? g_mem.read<int>(lps + off::Team) : -1;
  uintptr_t lvl = g_mem.read<uintptr_t>(uw + off::PersistentLevel);
  uintptr_t arr = g_mem.read<uintptr_t>(lvl + off::AActors);
  int cnt = g_mem.read<int>(lvl + off::AActorsCount);
  if (cnt <= 0 || cnt > 8192) return;
  s.ents.clear(); s.ents.reserve((size_t)cnt);
  static const int wantBones[] = { off::Head, off::Spine2, off::Pelvis };
  for (int i = 0; i < cnt; ++i) {
    uintptr_t a = g_mem.read<uintptr_t>(arr + i*8);
    if (!a || a == pawn) continue;
    Entity e{}; e.actor = a;
    e.mesh = g_mem.read<uintptr_t>(a + off::Mesh);
    if (!e.mesh) continue;
    e.state = g_mem.read<uintptr_t>(a + off::PlayerState);
    if (!e.state) continue;
    uintptr_t rc = g_mem.read<uintptr_t>(a + off::RootComponent);
    if (rc) e.origin = g_mem.read<Vec3>(rc + off::ActorLocation);
    e.team = g_mem.read<int>(e.state + off::Team);
    e.health = g_mem.read<int>(a + off::Health);
    e.dead = g_mem.read<uint8_t>(a + off::IsDead) != 0 || e.health <= 0;
    e.knocked = g_mem.read<uint8_t>(a + off::IsKnocked) != 0;
    if (e.dead) continue;
    e.name = g_mem.read_fstring(e.state + off::PlayerName);
    for (int b : wantBones) e.bones.push_back(bone_world(e.mesh, b));
    if (!e.bones.empty()) e.head = e.bones[0];
    e.valid = true;
    s.ents.push_back(std::move(e));
  }
}

// ----------------------------- input -----------------------------
static void mmove(int dx, int dy) { INPUT i{}; i.type=INPUT_MOUSE; i.mi.dx=dx; i.mi.dy=dy; i.mi.dwFlags=MOUSEEVENTF_MOVE; SendInput(1,&i,sizeof i); }
static void mdown() { INPUT i{}; i.type=INPUT_MOUSE; i.mi.dwFlags=MOUSEEVENTF_LEFTDOWN; SendInput(1,&i,sizeof i); }
static void mup()   { INPUT i{}; i.type=INPUT_MOUSE; i.mi.dwFlags=MOUSEEVENTF_LEFTUP;   SendInput(1,&i,sizeof i); }
static void ktap(WORD v){ INPUT d{},u{}; d.type=INPUT_KEYBOARD; d.ki.wVk=v; u=d; u.ki.dwFlags=KEYEVENTF_KEYUP; SendInput(1,&d,sizeof d); SendInput(1,&u,sizeof u); }
static bool khold(int v){ return (GetAsyncKeyState(v) & 0x8000) != 0; }

// ----------------------------- features -----------------------------
static Vec3 tgt_bone(const Entity& e) {
  int i = cfg.aim_bone == 0 ? 0 : (cfg.aim_bone == 1 ? 1 : 2);
  return i < (int)e.bones.size() ? e.bones[i] : e.head;
}
static bool is_enemy(const Entity& e) { return !cfg.team_check || e.team != g_snap.local_team; }
static const Entity* pick_target() {
  const Entity* best = nullptr; float bf = cfg.aim_fov;
  float cx = g_snap.view.w*0.5f, cy = g_snap.view.h*0.5f;
  for (auto& e : g_snap.ents) {
    if (!e.valid || e.dead || !is_enemy(e)) continue;
    if (cfg.show_knocked && e.knocked) {}
    Vec2 s; if (!world_to_screen(g_snap.view, tgt_bone(e), s)) continue;
    float dx=s.x-cx, dy=s.y-cy;
    float ang = sqrtf(dx*dx+dy*dy)/(g_snap.view.h*0.5f)*(g_snap.view.fov*0.5f);
    if (ang < bf) { bf = ang; best = &e; }
  }
  return best;
}
static void do_aim(const Entity* t) {
  if (!t || !cfg.aim_enabled || !khold(cfg.aim_key)) return;
  Vec3 b = tgt_bone(*t); Vec2 s;
  if (!world_to_screen(g_snap.view, b, s)) return;
  float cx = g_snap.view.w*0.5f, cy = g_snap.view.h*0.5f;
  float sm = cfg.aim_smooth <= 1.f ? 1.f : cfg.aim_smooth;
  int mx = (int)((s.x-cx)/sm), my = (int)((s.y-cy)/sm);
  if (mx || my) mmove(mx, my);
}
static void do_trigger(const Entity* t) {
  using clk = std::chrono::steady_clock;
  static auto fire_until = clk::now(), next_ready = clk::now();
  auto now = clk::now();
  if (now >= fire_until && fire_until > next_ready) { mup(); next_ready = now + std::chrono::milliseconds(25); }
  if (!cfg.trigger_enabled || !khold(cfg.trigger_key) || !t || now < next_ready) return;
  Vec2 s; if (!world_to_screen(g_snap.view, tgt_bone(*t), s)) return;
  float cx = g_snap.view.w*0.5f, cy = g_snap.view.h*0.5f;
  float ang = sqrtf((s.x-cx)*(s.x-cx)+(s.y-cy)*(s.y-cy))/(g_snap.view.h*0.5f)*(g_snap.view.fov*0.5f);
  if (ang <= cfg.trigger_fov) { mdown(); fire_until = now + std::chrono::milliseconds(35); }
}
static void do_norecoil() { if (!cfg.norecoil || !khold(VK_LBUTTON)) return; mmove(0, -(int)(2.f*cfg.norecoil_strength)); }
static void do_bhop() {
  if (!cfg.bhop || !khold(VK_SPACE) || !g_snap.local_actor) return;
  uintptr_t mv = g_mem.read<uintptr_t>(g_snap.local_actor + off::MovementComp);
  if (!mv) return;
  if (g_mem.read<uint8_t>(mv + off::MovementMode) == 1) ktap(VK_SPACE);
}
static void do_noclip() {
  if (!cfg.noclip || !g_snap.local_actor) return;
  uintptr_t rc = g_mem.read<uintptr_t>(g_snap.local_actor + off::RootComponent);
  if (!rc) return;
  Vec3 p = g_mem.read<Vec3>(rc + off::ActorLocation);
  float y = g_snap.view.rot.yaw * 0.0174533f;
  Vec3 fwd{cosf(y), sinf(y), 0}; float sp = 9.6f;
  if (khold('W')) { p.x += fwd.x*sp; p.y += fwd.y*sp; }
  if (khold('S')) { p.x -= fwd.x*sp; p.y -= fwd.y*sp; }
  if (khold('A')) { p.x += fwd.y*sp; p.y -= fwd.x*sp; }
  if (khold('D')) { p.x -= fwd.y*sp; p.y += fwd.x*sp; }
  if (khold(VK_SPACE))   p.z += sp;
  if (khold(VK_CONTROL)) p.z -= sp;
  g_mem.write<Vec3>(rc + off::ActorLocation, p);
}

static void tick_thread() {
  using namespace std::chrono_literals;
  while (g_run.load()) {
    if (!g_mem.ok()) { g_mem.attach(off::kProcess, off::kModule); std::this_thread::sleep_for(200ms); continue; }
    auto t0 = std::chrono::steady_clock::now();
    refresh(g_snap);
    const Entity* t = pick_target();
    do_aim(t); do_trigger(t); do_norecoil(); do_bhop(); do_noclip();
    auto t1 = std::chrono::steady_clock::now();
    float ms = std::chrono::duration<float, std::milli>(t1 - t0).count();
    g_snap_ms = ms; g_fps = 1000.f / (ms < 1.f ? 1.f : ms);
    std::this_thread::sleep_for(2ms);
  }
}

// ----------------------------- GDI overlay -----------------------------
static HWND g_hwnd; static HDC g_memDC; static HBITMAP g_memBmp;
static int g_w, g_h;
static HFONT g_font, g_fontSm;

static void draw_line(HDC dc, int x1, int y1, int x2, int y2, COLORREF c) {
  HPEN p = CreatePen(PS_SOLID, 1, c); HGDIOBJ old = SelectObject(dc, p);
  MoveToEx(dc, x1, y1, nullptr); LineTo(dc, x2, y2);
  SelectObject(dc, old); DeleteObject(p);
}
static void draw_rect(HDC dc, int x, int y, int w, int h, COLORREF c, int thick=1) {
  HPEN p = CreatePen(PS_SOLID, thick, c);
  HGDIOBJ old = SelectObject(dc, p);
  HGDIOBJ oldb = SelectObject(dc, GetStockObject(NULL_BRUSH));
  Rectangle(dc, x, y, x+w, y+h);
  SelectObject(dc, old); SelectObject(dc, oldb); DeleteObject(p);
}
static void fill_rect(HDC dc, int x, int y, int w, int h, COLORREF c) {
  RECT r{x,y,x+w,y+h}; HBRUSH b = CreateSolidBrush(c);
  FillRect(dc, &r, b); DeleteObject(b);
}
static void draw_text(HDC dc, int x, int y, COLORREF c, const char* s, HFONT f = nullptr) {
  HGDIOBJ oldf = f ? SelectObject(dc, f) : SelectObject(dc, g_font);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(0,0,0)); TextOutA(dc, x+1, y+1, s, (int)strlen(s));
  SetTextColor(dc, c);           TextOutA(dc, x, y, s, (int)strlen(s));
  SelectObject(dc, oldf);
}
static void draw_circle(HDC dc, int cx, int cy, int r, COLORREF c) {
  HPEN p = CreatePen(PS_SOLID, 1, c); HGDIOBJ old = SelectObject(dc, p);
  HGDIOBJ oldb = SelectObject(dc, GetStockObject(NULL_BRUSH));
  Ellipse(dc, cx-r, cy-r, cx+r, cy+r);
  SelectObject(dc, old); SelectObject(dc, oldb); DeleteObject(p);
}

static COLORREF team_col(const Entity& e) {
  return is_enemy(e) ? RGB(255,80,80) : RGB(80,180,255);
}

static void render_scene(HDC dc) {
  // clear with pure black (color key)
  fill_rect(dc, 0, 0, g_w, g_h, RGB(0,0,0));

  const View& v = g_snap.view;

  // FOV circle
  if (cfg.aim_enabled) {
    int r = (int)((cfg.aim_fov / (v.fov * 0.5f)) * (v.h * 0.5f));
    draw_circle(dc, v.w/2, v.h/2, r, RGB(200,200,200));
  }

  // entities
  if (cfg.esp_enabled) for (auto& e : g_snap.ents) {
    if (!e.valid) continue;
    if (cfg.hide_dead && e.dead) continue;
    float dm = (e.origin - v.pos).len() / 100.f;
    if (dm > cfg.esp_range) continue;
    Vec2 top, bot;
    Vec3 topw = e.head + Vec3{0,0,25};
    if (!world_to_screen(v, topw, top)) continue;
    if (!world_to_screen(v, e.origin, bot)) continue;
    int h = (int)fabsf(bot.y - top.y);
    int w = (int)(h * 0.45f);
    int x = (int)top.x - w/2;
    int y = (int)top.y;
    COLORREF tc = team_col(e);
    if (cfg.esp_box) draw_rect(dc, x, y, w, h, tc, 1);
    if (cfg.esp_hp) {
      int hp = e.health < 0 ? 0 : (e.health > 100 ? 100 : e.health);
      int bh = h * hp / 100;
      fill_rect(dc, x - 6, y, 4, h, RGB(30,30,30));
      fill_rect(dc, x - 6, y + (h - bh), 4, bh, RGB(255-hp*2, hp*2, 0));
      if (cfg.low_hp_warn && hp <= cfg.low_hp)
        draw_rect(dc, x-8, y-2, w+10, h+4, RGB(255,40,40), 1);
    }
    if (cfg.esp_skel) {
      Vec2 a, b2;
      for (size_t i = 1; i < e.bones.size(); ++i) {
        if (!world_to_screen(v, e.bones[i-1], a)) continue;
        if (!world_to_screen(v, e.bones[i], b2)) continue;
        draw_line(dc, (int)a.x, (int)a.y, (int)b2.x, (int)b2.y, RGB(240,240,240));
      }
    }
    if (cfg.esp_snap) draw_line(dc, v.w/2, v.h, (int)top.x, (int)top.y, RGB(80,255,120));
    if (cfg.esp_name && !e.name.empty()) {
      char buf[80]; snprintf(buf,sizeof buf,"%s [%.0fm]", e.name.c_str(), dm);
      draw_text(dc, x + w/2 - (int)strlen(buf)*3, y - 16, RGB(255,255,255), buf);
    }
    if (cfg.show_knocked && e.knocked)
      draw_text(dc, x, y - 28, RGB(255,160,40), "[KNOCKED]");
  }

  // radar
  if (cfg.radar) {
    int sz = 220, ox = 30, oy = 30;
    fill_rect(dc, ox, oy, sz, sz, RGB(20,20,20));
    draw_rect(dc, ox, oy, sz, sz, RGB(180,180,180), 1);
    draw_line(dc, ox+sz/2, oy, ox+sz/2, oy+sz, RGB(70,70,70));
    draw_line(dc, ox, oy+sz/2, ox+sz, oy+sz/2, RGB(70,70,70));
    float y = v.rot.yaw * 0.0174533f;
    float cy_ = cosf(-y), sy_ = sinf(-y);
    float scale = sz * 0.5f / (cfg.radar_range * 100.f);
    for (auto& e : g_snap.ents) {
      if (!e.valid || e.dead) continue;
      Vec3 d = e.origin - v.pos;
      float rx = d.x*cy_ - d.y*sy_;
      float ry = d.x*sy_ + d.y*cy_;
      int px = ox + sz/2 + (int)(rx*scale);
      int py = oy + sz/2 - (int)(ry*scale);
      if (px<ox||px>ox+sz||py<oy||py>oy+sz) continue;
      fill_rect(dc, px-2, py-2, 4, 4, team_col(e));
    }
    fill_rect(dc, ox+sz/2-2, oy+sz/2-2, 4, 4, RGB(255,255,255));
  }

  // perf HUD
  if (cfg.perf_hud) {
    char buf[96];
    snprintf(buf, sizeof buf, "fps %.0f  snap %.1fms  %dx%d  ents %zu",
             g_fps.load(), g_snap_ms.load(), v.w, v.h, g_snap.ents.size());
    draw_text(dc, 20, g_h - 26, RGB(180,255,180), buf);
  }

  // menu
  if (g_menu_open.load()) {
    int mx = 40, my = 260, mw = 320, mh = 460;
    fill_rect(dc, mx, my, mw, mh, RGB(22, 14, 40));
    draw_rect(dc, mx, my, mw, mh, RGB(180, 120, 255), 2);
    draw_text(dc, mx + 14, my + 10, RGB(220, 180, 255), "RobRun -- ollie bench");
    draw_text(dc, mx + 14, my + 32, RGB(200, 200, 200), "F1 toggle | END exit", g_fontSm);
    auto row = [&](int i, const char* label, bool on, const char* key) {
      int ry = my + 60 + i * 24;
      COLORREF c = on ? RGB(120, 255, 160) : RGB(180, 180, 180);
      char buf[96]; snprintf(buf, sizeof buf, "[%s]  %-18s  %s", on?"x":" ", label, key);
      draw_text(dc, mx + 14, ry, c, buf);
    };
    row(0,  "Aimbot",       cfg.aim_enabled,     "F2");
    row(1,  "Silent Aim",   cfg.silent_aim,      "F3");
    row(2,  "ESP",          cfg.esp_enabled,     "F4");
    row(3,  "Trigger",      cfg.trigger_enabled, "F5");
    row(4,  "No Recoil",    cfg.norecoil,        "F6");
    row(5,  "Bhop",         cfg.bhop,            "F7");
    row(6,  "Radar",        cfg.radar,           "F8");
    row(7,  "Freecam",      cfg.freecam,         "F9");
    row(8,  "Noclip",       cfg.noclip,          "F10");
    row(9,  "Hide Dead",    cfg.hide_dead,       "F11");
    row(10, "Perf HUD",     cfg.perf_hud,        "F12");
    char buf[64];
    snprintf(buf, sizeof buf, "aim fov %.1f  smooth %.1f  range %.0fm",
             cfg.aim_fov, cfg.aim_smooth, cfg.esp_range);
    draw_text(dc, mx + 14, my + 60 + 11*24 + 10, RGB(220,220,220), buf, g_fontSm);
    snprintf(buf, sizeof buf, "proc: %s", g_mem.ok() ? "attached" : "waiting...");
    draw_text(dc, mx + 14, my + mh - 24, g_mem.ok() ? RGB(120,255,160) : RGB(255,180,80), buf, g_fontSm);
  }
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
  return DefWindowProcW(h, m, w, l);
}

static bool overlay_init() {
  g_w = GetSystemMetrics(SM_CXSCREEN);
  g_h = GetSystemMetrics(SM_CYSCREEN);
  WNDCLASSEXW wc{ sizeof wc, CS_HREDRAW|CS_VREDRAW, WndProc, 0, 0,
    GetModuleHandleW(nullptr), nullptr, LoadCursor(nullptr, IDC_ARROW),
    nullptr, nullptr, L"ollie_ov", nullptr };
  RegisterClassExW(&wc);
  g_hwnd = CreateWindowExW(
    WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
    wc.lpszClassName, L"UpdateAgent", WS_POPUP,
    0, 0, g_w, g_h, nullptr, nullptr, wc.hInstance, nullptr);
  if (!g_hwnd) return false;
  SetLayeredWindowAttributes(g_hwnd, RGB(0,0,0), 0, LWA_COLORKEY);
  ShowWindow(g_hwnd, SW_SHOW); UpdateWindow(g_hwnd);

  HDC dc = GetDC(g_hwnd);
  g_memDC = CreateCompatibleDC(dc);
  g_memBmp = CreateCompatibleBitmap(dc, g_w, g_h);
  SelectObject(g_memDC, g_memBmp);
  ReleaseDC(g_hwnd, dc);

  g_font   = CreateFontA(16, 0, 0, 0, FW_BOLD, 0,0,0, ANSI_CHARSET,
             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
             DEFAULT_PITCH|FF_DONTCARE, "Consolas");
  g_fontSm = CreateFontA(13, 0, 0, 0, FW_NORMAL, 0,0,0, ANSI_CHARSET,
             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
             DEFAULT_PITCH|FF_DONTCARE, "Consolas");

  g_snap.view.w = g_w; g_snap.view.h = g_h;
  return true;
}

static void overlay_present() {
  HDC dc = GetDC(g_hwnd);
  render_scene(g_memDC);
  BitBlt(dc, 0, 0, g_w, g_h, g_memDC, 0, 0, SRCCOPY);
  ReleaseDC(g_hwnd, dc);
}

// ----------------------------- hotkey toggles -----------------------------
static void poll_hotkeys() {
  static bool prev[14] = {};
  struct K { int vk; bool* flag; };
  K keys[] = {
    { VK_F1,  nullptr },
    { VK_F2,  &cfg.aim_enabled },
    { VK_F3,  &cfg.silent_aim },
    { VK_F4,  &cfg.esp_enabled },
    { VK_F5,  &cfg.trigger_enabled },
    { VK_F6,  &cfg.norecoil },
    { VK_F7,  &cfg.bhop },
    { VK_F8,  &cfg.radar },
    { VK_F9,  &cfg.freecam },
    { VK_F10, &cfg.noclip },
    { VK_F11, &cfg.hide_dead },
    { VK_F12, &cfg.perf_hud },
    { VK_END, nullptr },
  };
  for (int i = 0; i < (int)(sizeof keys / sizeof keys[0]); ++i) {
    bool cur = khold(keys[i].vk);
    if (cur && !prev[i]) {
      if (keys[i].vk == VK_F1)  g_menu_open = !g_menu_open.load();
      else if (keys[i].vk == VK_END) g_run = false;
      else if (keys[i].flag) *keys[i].flag = !*keys[i].flag;
    }
    prev[i] = cur;
  }
}

// ----------------------------- rename to UpdateAgent -----------------------------
static void rename_self() {
  wchar_t path[MAX_PATH]; GetModuleFileNameW(nullptr, path, MAX_PATH);
  wchar_t *name = wcsrchr(path, L'\\'); if (!name) return; name++;
  if (_wcsicmp(name, L"UpdateAgent.exe") == 0) return;
  wchar_t newpath[MAX_PATH]; wcscpy(newpath, path);
  wchar_t *n = wcsrchr(newpath, L'\\'); if (!n) return; n++; wcscpy(n, L"UpdateAgent.exe");
  if (MoveFileExW(path, newpath, MOVEFILE_REPLACE_EXISTING)) {
    STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{};
    if (CreateProcessW(newpath, nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
      ExitProcess(0);
  }
}

// ----------------------------- main -----------------------------
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
  rename_self();
  g_mem.attach(off::kProcess, off::kModule);
  if (!overlay_init()) return 1;

  std::thread worker(tick_thread);

  auto next_frame = std::chrono::steady_clock::now();
  MSG msg{};
  while (msg.message != WM_QUIT && g_run.load()) {
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg); DispatchMessageW(&msg);
      if (msg.message == WM_QUIT) g_run = false;
    }
    poll_hotkeys();
    overlay_present();
    int fps = cfg.overlay_fps < 30 ? 30 : (cfg.overlay_fps > 240 ? 240 : cfg.overlay_fps);
    next_frame += std::chrono::microseconds(1000000 / fps);
    std::this_thread::sleep_until(next_frame);
  }

  g_run = false;
  if (worker.joinable()) worker.join();
  DeleteObject(g_memBmp); DeleteDC(g_memDC);
  DeleteObject(g_font); DeleteObject(g_fontSm);
  DestroyWindow(g_hwnd);
  g_mem.detach();
  return 0;
}
