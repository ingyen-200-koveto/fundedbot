// TripleSW — Rob Run External (Unity IL2CPP) over NaCoreFilter driver.
// Built by Olivia — https://discord.gg/ojailbreaks
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <winhttp.h>
#include <shlwapi.h>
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
#include <mutex>
#include <cstdarg>
#include <deque>
#include <algorithm>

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
  // ---- Weaponry ----
  bool  aim_enabled        = true;
  bool  aim_key_enabled    = true;
  int   aim_key            = VK_RBUTTON;
  int   aim_key_delay      = 1;
  int   aim_priority       = AP_CLOSEST_CROSS;
  int   aim_max_dist       = 184;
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
  int   aim_smoothing      = 4;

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

  // ---- Items (loot) ----
  bool  loot_enabled      = true;
  bool  loot_fast_reveal  = false;
  int   loot_reveal_speed = 1;
  bool  fence_cash_esp    = true;
  int   loot_min_value    = 0;
  bool  loot_hide_unpriced= false;
  int   esp_range_loot    = 250;
  int   esp_range_vehicle = 400;
  bool  world_vehicles    = false;
  bool  world_containers  = false;

  // ---- Widgets ----
  bool  radar_enabled = true;
  int   radar_scale   = 100;
  int   radar_range   = 200;
  bool  player_list   = true;
  bool  player_list_clan = true;
  bool  mannequin_preview = true;

  // ---- Crosshair & Homesteads ----
  bool  cross_enabled = false;
  int   cross_size    = 10;
  bool  home_doors    = false;
  bool  home_safes    = false;
  bool  home_alarms   = false;

  // ---- Misc ----
  bool  noclip        = false;
  int   noclip_speed  = 600;
  bool  freecam       = false;
  int   freecam_speed = 1200;
  bool  bhop          = false;
  bool  cheatmodel_flip = false;
  bool  autoaim_native  = false;
  int   sky_mode      = SKY_ORIG;
  int   sky_bright_p  = 100;
  int   sky_horiz_p   = 50;
  int   sky_rot       = 0;
  int   sun_pitch     = 45;
  int   sun_yaw       = 90;
  int   fog_mode      = FOG_ORIG;
  int   fog_density_p = 30;
  int   fog_start     = 500;
  int   fog_opacity_p = 70;

  // ---- Keys ----
  int   key_menu     = VK_F1;
  int   key_exit     = VK_END;
  int   key_freecam  = VK_F9;
} cfg;

static std::atomic<bool> g_run{true};
static std::atomic<bool> g_menu_open{true};
static std::atomic<bool> g_attached{false};
static std::atomic<float> g_fps{0}, g_snap_ms{0};
static DWORD   g_pid = 0;
static UINT64  g_base = 0;
static UINT64  g_battle_model = 0;

// ============================================================
// Auto-update
// ============================================================
static const int kVersion = 13;
// Default pointer to version descriptor.
// File format at this URL (plain text, mutable):
//   <version_integer>
//   <https-url-to-new-TripleSW.exe>
// Override by dropping a plain text file named triplesw.update
// next to the exe, with just the URL.
static const wchar_t* kDefaultVersionURL =
  L"https://gist.githubusercontent.com/ingyen-200-koveto/16646c4f25fd3b73f3b9cbc2838ad558/raw/";

static std::atomic<int>  g_remote_ver{-1};
static std::atomic<bool> g_updating{false};
static char g_update_status[160] = {};
static std::mutex g_update_status_mtx;
static void update_thread(); // fwd decl

// ============================================================
// Telemetry / Log
// ============================================================
static std::deque<std::string> g_log;        // ring buffer, newest at back
static std::mutex              g_log_mtx;
static FILE*                   g_log_file = nullptr;
static constexpr size_t        kLogRing = 500;

static void log_init() {
  wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH);
  std::wstring s(p); size_t i = s.find_last_of(L'\\');
  std::wstring dir = i == std::wstring::npos ? L"." : s.substr(0, i);
  std::wstring logpath = dir + L"\\TripleSW.log";
  g_log_file = _wfopen(logpath.c_str(), L"a+");
  if (g_log_file) fprintf(g_log_file, "\n===== TripleSW session start =====\n");
}
static void log_close() { if (g_log_file) { fclose(g_log_file); g_log_file = nullptr; } }

static void LOG(const char* fmt, ...) {
  char buf[512];
  SYSTEMTIME st; GetLocalTime(&st);
  int n = snprintf(buf, sizeof buf, "[%02u:%02u:%02u.%03u] ",
                   st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
  va_list ap; va_start(ap, fmt);
  vsnprintf(buf + n, sizeof buf - n, fmt, ap);
  va_end(ap);
  std::lock_guard<std::mutex> g(g_log_mtx);
  g_log.push_back(buf);
  while (g_log.size() > kLogRing) g_log.pop_front();
  if (g_log_file) { fprintf(g_log_file, "%s\n", buf); fflush(g_log_file); }
  OutputDebugStringA(buf);
  OutputDebugStringA("\n");
}
static void set_status(const char* s) {
  std::lock_guard<std::mutex> g(g_update_status_mtx);
  strncpy(g_update_status, s, sizeof g_update_status - 1);
  g_update_status[sizeof g_update_status - 1] = 0;
}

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
// Scanner & memory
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
static bool find_module_by_name(DWORD pid, const wchar_t* name, uint64_t* out_base, uint32_t* out_size) {
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
  if (snap == INVALID_HANDLE_VALUE) { LOG("find_module: snapshot failed GLE=%lu", GetLastError()); return false; }
  MODULEENTRY32W me = { sizeof(me) };
  bool found = false;
  if (Module32FirstW(snap, &me)) {
    do {
      if (_wcsicmp(me.szModule, name) == 0) {
        *out_base = (uint64_t)me.modBaseAddr;
        *out_size = (uint32_t)me.modBaseSize;
        found = true;
        break;
      }
    } while (Module32NextW(snap, &me));
  }
  CloseHandle(snap);
  return found;
}
struct ModInfo { uint64_t base; uint32_t size; std::wstring name; };
// Walk PEB.Ldr via driver (bypasses EAC user-mode handle stripping)
static std::vector<ModInfo> list_modules(DWORD pid) {
  std::vector<ModInfo> out;
  uint64_t peb = NaGetPeb(pid);
  if (!peb) { LOG("list_modules: NaGetPeb failed"); return out; }
  uint64_t ldr = NaRead<uint64_t>(pid, peb + 0x18);
  if (!ldr) { LOG("list_modules: PEB.Ldr null"); return out; }
  uint64_t head = ldr + 0x10;  // InLoadOrderModuleList
  uint64_t cur = NaRead<uint64_t>(pid, head);
  int guard = 0;
  while (cur && cur != head && guard++ < 512) {
    uint64_t dll_base = NaRead<uint64_t>(pid, cur + 0x30);
    uint32_t dll_size = NaRead<uint32_t>(pid, cur + 0x40);
    uint16_t name_len = NaRead<uint16_t>(pid, cur + 0x58);
    uint64_t name_buf = NaRead<uint64_t>(pid, cur + 0x60);
    if (dll_base && dll_size && name_buf && name_len > 0 && name_len < 512) {
      std::vector<wchar_t> wname(name_len / 2 + 1, 0);
      NaRead(pid, name_buf, name_len, wname.data());
      out.push_back({dll_base, dll_size, std::wstring(wname.data())});
    }
    cur = NaRead<uint64_t>(pid, cur);  // Flink
  }
  return out;
}
static bool scan_module_for_battle(uint64_t base, uint32_t SizeOfImage);
static bool resolve_battle_model() {
  if (!g_pid) { LOG("resolve: no pid"); return false; }
  auto mods = list_modules(g_pid);
  LOG("resolve: enumerated %zu modules", mods.size());
  // Sort big-to-small, big modules (> 10 MB) first — game code is big
  std::sort(mods.begin(), mods.end(), [](const ModInfo& a, const ModInfo& b){ return a.size > b.size; });
  for (auto& m : mods) {
    if (m.size < 0x100000) continue;  // skip modules < 1 MB
    char nm[256]; WideCharToMultiByte(CP_UTF8, 0, m.name.c_str(), -1, nm, sizeof nm, 0, 0);
    LOG("resolve: trying module '%s' @ 0x%llX size=0x%X (%u MB)", nm, (unsigned long long)m.base, m.size, m.size >> 20);
    g_base = m.base;
    if (scan_module_for_battle(m.base, m.size)) return true;
  }
  LOG("resolve: no module matched");
  return false;
}
static bool scan_module_for_battle(uint64_t g_base_local, uint32_t SizeOfImage) {
  g_base = g_base_local;
  constexpr size_t CHUNK = 0x10000 - 0x100;  // 64KB minus overlap, driver limit
  std::vector<uint8_t> buf(CHUNK);
  for (auto& pat : sig::Game_TypeInfo) {
    LOG("resolve: trying sig '%s'", pat.name);
    auto needle = parse_pattern(pat.pattern);
    for (uint64_t off = 0; off < SizeOfImage; off += CHUNK - 0x100) {
      size_t n = (SizeOfImage - off < CHUNK) ? (size_t)(SizeOfImage - off) : CHUNK;
      if (!NaRead(g_pid, g_base + off, (UINT32)n, buf.data())) { LOG("resolve: NaRead chunk @0x%llX fail", (unsigned long long)(g_base+off)); continue; }
      size_t hit = find_pattern(buf.data(), n, needle);
      if (hit == SIZE_MAX) continue;
      LOG("resolve: sig '%s' HIT at RVA 0x%llX", pat.name, (unsigned long long)(off + hit));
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
        LOG("resolve: BattleModel FOUND at 0x%llX", (unsigned long long)cand);
        return true;
      }
    }
  }
  return false;  // this module didn't match, caller will try next
}

// ============================================================
// Snapshot
// ============================================================
enum RoleKind { RK_OTHER=0, RK_POLICE, RK_CRIMINAL, RK_CIVILIAN };
struct Entity { uint64_t actor{}; V3 pos{}, head{}; int hp=100; int role=RK_OTHER; bool knocked=false; bool valid=false; };
struct View   { V3 pos; float yaw, pitch, fov; int w=1920, h=1080; };
static std::vector<Entity> g_ents;
static View g_view;

// is a heap pointer (Unity managed heap on Windows x64, roughly in 0x1XXX... - 0x7FFF... range)
static inline bool looks_heap(uint64_t p) {
  return p >= 0x10000 && p <= 0x7FFFFFFFFFFFULL && (p & 7) == 0;
}
static inline bool looks_dll(uint64_t p) {
  return p >= 0x7FF000000000ULL && p <= 0x7FFFFFFFFFFFULL && (p & 7) == 0;
}

static int g_snap_dbg_counter = 0;
static uint32_t g_auto_list_off = 0;  // cached hit for BattleCharacters list offset in worldEntitiesModel

// Quick character-shape check (reduced reads)
static bool looks_character(uint64_t obj) {
  for (uint32_t off = 0x10; off < 0x80; off += 8) {
    uint64_t t = NaRead<uint64_t>(g_pid, obj + off);
    if (!looks_heap(t)) continue;
    for (uint32_t po = 0x10; po < 0x60; po += 4) {
      float x = NaRead<float>(g_pid, t + po);
      float z = NaRead<float>(g_pid, t + po + 8);
      if (fabsf(x) > 5.f && fabsf(x) < 5000.f && fabsf(z) > 5.f && fabsf(z) < 5000.f)
        return true;
    }
  }
  return false;
}

struct ListHit { uint64_t owner; uint32_t off; uint64_t list; uint64_t items; int32_t cnt; };

// Shallow scan of one object: check each pointer field for a List<char>
static bool scan_object_for_char_list(uint64_t obj, ListHit* out, int* reads) {
  for (uint32_t off = 0x10; off < 0x200; off += 8) {
    if (*reads > 2000) return false;
    uint64_t cand = NaRead<uint64_t>(g_pid, obj + off); (*reads)++;
    if (!looks_heap(cand)) continue;
    uint64_t klass = NaRead<uint64_t>(g_pid, cand); (*reads)++;
    if (!looks_dll(klass)) continue;
    uint64_t items = NaRead<uint64_t>(g_pid, cand + 0x10); (*reads)++;
    int32_t  cnt   = NaRead<int32_t >(g_pid, cand + 0x18); (*reads)++;
    if (cnt < 1 || cnt > 128) continue;
    if (!looks_heap(items)) continue;
    uint64_t item0 = NaRead<uint64_t>(g_pid, items + 0x20); (*reads)++;
    if (!looks_heap(item0)) continue;
    uint64_t k0 = NaRead<uint64_t>(g_pid, item0); (*reads)++;
    if (!looks_dll(k0)) continue;
    if (!looks_character(item0)) continue;
    *out = {obj, off, cand, items, cnt};
    return true;
  }
  return false;
}

// Try 3 known paths from BattleModel; each is a shallow scan, bounded reads
static bool find_character_list(uint64_t bm, ListHit* out) {
  int reads = 0;
  LOG("auto: scanning BattleModel directly");
  if (scan_object_for_char_list(bm, out, &reads)) { LOG("auto: hit at BattleModel (%d reads)", reads); return true; }

  LOG("auto: scanning BattleModel's direct children");
  for (uint32_t off = 0x10; off < 0x400 && reads < 10000; off += 8) {
    uint64_t child = NaRead<uint64_t>(g_pid, bm + off); reads++;
    if (!looks_heap(child)) continue;
    uint64_t klass = NaRead<uint64_t>(g_pid, child); reads++;
    if (!looks_dll(klass)) continue;
    if (scan_object_for_char_list(child, out, &reads)) { LOG("auto: hit via BattleModel+0x%X (%d reads)", off, reads); return true; }
  }
  LOG("auto: no char list found (%d reads total)", reads);
  return false;
}

static ListHit g_hit{};
static bool read_world_entities(uint64_t bm, std::vector<Entity>& out) {
  bool dbg = (++g_snap_dbg_counter % 60 == 1);

  // One-time BFS from BattleModel for the character list
  if (!g_hit.list) {
    if (!find_character_list(bm, &g_hit)) {
      if (dbg) LOG("snap: BFS found no character list from BattleModel");
      return false;
    }
  }

  // Re-read the list (it may move between frames if holder pointer changed)
  uint64_t list = NaRead<uint64_t>(g_pid, g_hit.owner + g_hit.off);
  if (!looks_heap(list)) { g_hit = {}; return false; }
  uint64_t arr = NaRead<uint64_t>(g_pid, list + 0x10);
  int32_t  cnt = NaRead<int32_t >(g_pid, list + 0x18);
  if (dbg) LOG("snap: list=0x%llX arr=0x%llX cnt=%d", (unsigned long long)list, (unsigned long long)arr, cnt);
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
static uint32_t g_auto_cam_off = 0;
static bool read_view(uint64_t bm, View& v) {
  // Auto-discover a camera-shaped field in BattleModel (one-time, cached)
  if (!g_auto_cam_off) {
    for (uint32_t off = 0x10; off < 0x400; off += 8) {
      uint64_t cand = NaRead<uint64_t>(g_pid, bm + off);
      if (!looks_heap(cand)) continue;
      uint64_t klass = NaRead<uint64_t>(g_pid, cand);
      if (!looks_dll(klass)) continue;
      // scan the candidate object for a vec3 float that looks like a world position
      for (uint32_t off2 = 0x10; off2 < 0x200; off2 += 4) {
        float x = NaRead<float>(g_pid, cand + off2 + 0);
        float y = NaRead<float>(g_pid, cand + off2 + 4);
        float z = NaRead<float>(g_pid, cand + off2 + 8);
        if (fabsf(x) < 10.f || fabsf(x) > 5000.f) continue;
        if (fabsf(z) < 10.f || fabsf(z) > 5000.f) continue;
        if (fabsf(y) > 500.f) continue;
        // check that nearby there's a rotation (ox,oy in -180..180)
        for (uint32_t ro = off2 + 12; ro < off2 + 0x40; ro += 4) {
          float oy2 = NaRead<float>(g_pid, cand + ro + 4);
          if (oy2 < -720.f || oy2 > 720.f) continue;
          LOG("auto: camera? @+0x%03X obj=0x%llX pos_off=+0x%X rot_off=+0x%X pos=(%.1f,%.1f,%.1f) yaw=%.1f",
              off, (unsigned long long)cand, off2, ro, x, y, z, oy2);
          g_auto_cam_off = off;
          goto found;
        }
      }
    }
    return false;
    found:;
  }

  uint64_t cam = NaRead<uint64_t>(g_pid, bm + g_auto_cam_off);
  if (!looks_heap(cam)) { g_auto_cam_off = 0; return false; }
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
// Input / aim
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
    bool vok = read_view(g_battle_model, g_view);
    std::vector<Entity> ents;
    bool rok = read_world_entities(g_battle_model, ents);
    if (rok) g_ents = std::move(ents);
    if (g_snap_dbg_counter % 60 == 1) LOG("snap: view=%d read=%d ents=%zu view.pos=(%.1f,%.1f,%.1f) yaw=%.1f pitch=%.1f",
        vok, rok, g_ents.size(), g_view.pos.x, g_view.pos.y, g_view.pos.z, g_view.yaw, g_view.pitch);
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
static HFONT g_f_brand, g_f_title, g_f_sect, g_f_body, g_f_sm, g_f_key;
static POINT g_mouse{};
static bool  g_mdown=false, g_mprev=false, g_mclick=false;
static bool  g_last_menu_state = false;

// Palette — fekete + neon kék, premium contrast
static const COLORREF C_BG         = RGB(8,10,16);
static const COLORREF C_CARD       = RGB(18,22,30);
static const COLORREF C_CARD_HI    = RGB(26,32,44);
static const COLORREF C_SIDEBAR    = RGB(12,15,22);
static const COLORREF C_SIDE_ACT   = RGB(22,56,110);
static const COLORREF C_BORDER     = RGB(38,48,66);
static const COLORREF C_BORDER_DIM = RGB(26,32,46);
static const COLORREF C_TEXT       = RGB(238,242,250);
static const COLORREF C_TEXT_DIM   = RGB(130,144,170);
static const COLORREF C_TEXT_FAINT = RGB(80,92,112);
static const COLORREF C_NEON       = RGB(60,165,255);
static const COLORREF C_NEON_HI    = RGB(120,210,255);
static const COLORREF C_NEON_DARK  = RGB(20,90,200);
static const COLORREF C_POLICE     = RGB(80,160,255);
static const COLORREF C_CRIM       = RGB(255,80,80);
static const COLORREF C_CIVIL      = RGB(180,240,180);
static const COLORREF C_OTHER      = RGB(180,180,180);
static const COLORREF C_WARN       = RGB(255,170,60);
static const COLORREF C_SHADOW     = RGB(0,0,0);

// drawing primitives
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
  HGDIOBJ of = SelectObject(dc,f); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,c);
  TextOutA(dc,x,y,s,(int)strlen(s)); SelectObject(dc,of);
}
static int text_w(HDC dc, const char* s, HFONT f) {
  HGDIOBJ of = SelectObject(dc,f);
  SIZE sz{}; GetTextExtentPoint32A(dc, s, (int)strlen(s), &sz);
  SelectObject(dc,of); return sz.cx;
}
static void draw_circle(HDC dc, int cx, int cy, int r, COLORREF c, int t=1) {
  HPEN p=CreatePen(PS_SOLID,t,c); HGDIOBJ op=SelectObject(dc,p); HGDIOBJ ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
  Ellipse(dc,cx-r,cy-r,cx+r,cy+r); SelectObject(dc,op); SelectObject(dc,ob); DeleteObject(p);
}
static void fill_circle(HDC dc, int cx, int cy, int r, COLORREF c) {
  HBRUSH b = CreateSolidBrush(c); HGDIOBJ ob = SelectObject(dc, b);
  HPEN p = CreatePen(PS_SOLID, 1, c); HGDIOBJ op = SelectObject(dc, p);
  Ellipse(dc, cx-r, cy-r, cx+r, cy+r);
  SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(p); DeleteObject(b);
}
// Rounded rect (fill + stroke)
static void rr_fill(HDC dc, int x, int y, int w, int h, int radius, COLORREF c) {
  HBRUSH br = CreateSolidBrush(c); HGDIOBJ ob = SelectObject(dc, br);
  HPEN p = CreatePen(PS_SOLID, 1, c); HGDIOBJ op = SelectObject(dc, p);
  RoundRect(dc, x, y, x+w, y+h, radius*2, radius*2);
  SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(p); DeleteObject(br);
}
static void rr_stroke(HDC dc, int x, int y, int w, int h, int radius, COLORREF c, int t=1) {
  HPEN p = CreatePen(PS_SOLID, t, c); HGDIOBJ op = SelectObject(dc, p);
  HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, x, y, x+w, y+h, radius*2, radius*2);
  SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(p);
}
// Soft shadow (offset dark pad under a card)
static void rr_shadow(HDC dc, int x, int y, int w, int h, int radius) {
  for (int s = 6; s >= 1; --s) {
    int alpha_approx = s * 8;  // not real alpha; fake with dark fill
    COLORREF c = RGB(alpha_approx/2, alpha_approx/2, alpha_approx/2);
    rr_stroke(dc, x - s/2, y - s/2 + s*2, w + s, h + s, radius + s/2, c, 1);
  }
}
static bool point_in(POINT p, int x, int y, int w, int h) { return p.x >= x && p.x < x+w && p.y >= y && p.y < y+h; }
static bool click_in(int x, int y, int w, int h) { return g_mclick && point_in(g_mouse, x, y, w, h); }

// ============================================================
// Keybind rebinder — click to listen, next key wins
// ============================================================
static int* g_rebind_target = nullptr;
static bool g_rebind_need_release = false;
static char g_rebind_label[48] = {};

static void start_rebind(int* target, const char* label) {
  g_rebind_target = target;
  g_rebind_need_release = true;
  strncpy(g_rebind_label, label, sizeof g_rebind_label - 1);
  g_rebind_label[sizeof g_rebind_label - 1] = 0;
}
static void poll_rebind() {
  if (!g_rebind_target) return;
  // Wait until mouse + the triggering key is released, so we don't instantly capture the click
  if (g_rebind_need_release) {
    if (!khold(VK_LBUTTON)) g_rebind_need_release = false;
    return;
  }
  for (int vk = 1; vk < 256; ++vk) {
    if (vk == VK_LBUTTON) continue;
    if (khold(vk)) {
      *g_rebind_target = vk;
      g_rebind_target = nullptr;
      g_rebind_label[0] = 0;
      return;
    }
  }
}
static const char* key_name(int vk) {
  switch (vk) {
    case 0x01: return "Left Mouse"; case 0x02: return "Right Mouse";
    case 0x04: return "Middle Mouse"; case 0x05: return "Mouse 4"; case 0x06: return "Mouse 5";
    case VK_SHIFT: return "Shift"; case VK_CONTROL: return "Ctrl"; case VK_MENU: return "Alt";
    case VK_INSERT: return "Insert"; case VK_END: return "End"; case VK_HOME: return "Home";
    case VK_SPACE: return "Space"; case VK_TAB: return "Tab"; case VK_ESCAPE: return "Esc";
    case VK_F1: return "F1"; case VK_F2: return "F2"; case VK_F3: return "F3"; case VK_F4: return "F4";
    case VK_F5: return "F5"; case VK_F6: return "F6"; case VK_F7: return "F7"; case VK_F8: return "F8";
    case VK_F9: return "F9"; case VK_F10: return "F10"; case VK_F11: return "F11"; case VK_F12: return "F12";
  }
  static char b[16];
  if (vk >= 'A' && vk <= 'Z') { snprintf(b, sizeof b, "%c", vk); return b; }
  if (vk >= '0' && vk <= '9') { snprintf(b, sizeof b, "%c", vk); return b; }
  snprintf(b, sizeof b, "0x%02X", vk); return b;
}

// ============================================================
// Widgets (premium)
// ============================================================
static int wdg_toggle(HDC dc, int x, int y, int w, const char* label, bool* v) {
  int kh = 24;
  if (click_in(x - 4, y - 4, w + 8, kh + 8)) *v = !*v;
  draw_text(dc, x, y + 4, C_TEXT, label, g_f_body);
  int bw = 46, bh = 22;
  int bx = x + w - bw, by = y + 2;
  // shadow
  rr_fill(dc, bx + 1, by + 1, bw, bh, bh/2, RGB(2,4,8));
  // track
  rr_fill(dc, bx, by, bw, bh, bh/2, *v ? C_NEON_DARK : RGB(40,46,58));
  rr_stroke(dc, bx, by, bw, bh, bh/2, *v ? C_NEON : RGB(66,76,94), 1);
  // knob
  int kx = *v ? bx + bw - bh : bx;
  fill_circle(dc, kx + bh/2, by + bh/2, bh/2 - 3, C_TEXT);
  if (*v) fill_circle(dc, kx + bh/2, by + bh/2, 3, C_NEON);
  return y + 32;
}
static int wdg_checkbox(HDC dc, int x, int y, int w, const char* label, bool* v) {
  int box = 16;
  if (click_in(x - 4, y - 4, w + 8, box + 8)) *v = !*v;
  draw_text(dc, x, y + 1, C_TEXT, label, g_f_body);
  int bx = x + w - box, by = y + 2;
  if (*v) {
    rr_fill(dc, bx, by, box, box, 4, C_NEON);
    draw_line(dc, bx + 3, by + 8,  bx + 7,  by + 12, RGB(8,10,16), 2);
    draw_line(dc, bx + 7, by + 12, bx + 13, by + 4,  RGB(8,10,16), 2);
  } else {
    rr_stroke(dc, bx, by, box, box, 4, C_BORDER, 1);
  }
  return y + 26;
}
static int wdg_slider(HDC dc, int x, int y, int w, const char* label, int* val, int mn, int mx, const char* unit="") {
  char rbuf[48]; snprintf(rbuf, sizeof rbuf, "%d%s", *val, unit);
  draw_text(dc, x, y, C_TEXT, label, g_f_body);
  int rw = text_w(dc, rbuf, g_f_sm);
  draw_text(dc, x + w - rw, y + 2, C_NEON, rbuf, g_f_sm);
  int by = y + 22, h = 6;
  if (g_mdown && point_in(g_mouse, x, by - 6, w, h + 12)) {
    int rel = g_mouse.x - x; if (rel < 0) rel = 0; if (rel > w) rel = w;
    *val = mn + (mx - mn) * rel / w;
  }
  rr_fill(dc, x, by, w, h, h/2, RGB(28,34,46));
  int fw = w * (*val - mn) / (mx > mn ? (mx - mn) : 1);
  if (fw < 2) fw = 2; if (fw > w) fw = w;
  rr_fill(dc, x, by, fw, h, h/2, C_NEON);
  fill_circle(dc, x + fw, by + h/2, 7, C_TEXT);
  fill_circle(dc, x + fw, by + h/2, 4, C_NEON);
  return y + 34;
}
static int wdg_dropdown(HDC dc, int x, int y, int w, const char* label, const char* value, int* idx, int cycle_mod) {
  draw_text(dc, x, y + 2, C_TEXT, label, g_f_body);
  int bw = 180, by = y + 1, bh = 22;
  int bx = x + w - bw;
  if (click_in(bx, by, bw, bh)) *idx = (*idx + 1) % cycle_mod;
  rr_fill(dc, bx, by, bw, bh, 6, C_CARD_HI);
  rr_stroke(dc, bx, by, bw, bh, 6, C_BORDER, 1);
  draw_text(dc, bx + 10, by + 3, C_TEXT, value, g_f_sm);
  draw_line(dc, bx + bw - 14, by + 9,  bx + bw - 10, by + 13, C_NEON, 2);
  draw_line(dc, bx + bw - 10, by + 13, bx + bw - 6,  by + 9,  C_NEON, 2);
  return y + 30;
}
static int wdg_keybind(HDC dc, int x, int y, int w, const char* label, int* vk) {
  draw_text(dc, x, y + 4, C_TEXT, label, g_f_body);
  bool is_listening = (g_rebind_target == vk);
  const char* kn = is_listening ? "Press any key..." : key_name(*vk);
  int kw = text_w(dc, kn, g_f_key) + 28;
  if (kw < 90) kw = 90;
  int bh = 28;
  int bx = x + w - kw, by = y;
  bool hover = point_in(g_mouse, bx, by, kw, bh);
  if (click_in(bx, by, kw, bh)) start_rebind(vk, label);
  // shadow
  rr_fill(dc, bx + 1, by + 2, kw, bh, 10, RGB(2,4,8));
  // body
  rr_fill(dc, bx, by, kw, bh, 10,
          is_listening ? C_NEON_DARK : (hover ? C_CARD_HI : C_CARD));
  // border
  rr_stroke(dc, bx, by, kw, bh, 10,
            is_listening ? C_NEON : (hover ? C_NEON : C_BORDER), is_listening ? 2 : 1);
  // small key icon (dot)
  fill_circle(dc, bx + 10, by + bh/2, 3, is_listening ? C_TEXT : C_NEON);
  // label
  draw_text(dc, bx + 20, by + 7, is_listening ? C_TEXT : C_NEON_HI, kn, g_f_key);
  return y + bh + 8;
}
static int wdg_card_header(HDC dc, int x, int y, const char* title) {
  // neon dot + title + faint divider
  fill_circle(dc, x + 4, y + 8, 3, C_NEON);
  draw_text(dc, x + 14, y, C_NEON, title, g_f_sect);
  int tw = text_w(dc, title, g_f_sect);
  draw_line(dc, x + 20 + tw, y + 8, x + 240, y + 8, C_BORDER_DIM, 1);
  return y + 26;
}
// premium card with soft top highlight + outer shadow
static void draw_card(HDC dc, int x, int y, int w, int h) {
  // layered shadow
  rr_fill(dc, x + 2, y + 6, w, h, 14, RGB(0,0,0));
  rr_fill(dc, x + 1, y + 3, w, h, 14, RGB(4,6,10));
  // base
  rr_fill(dc, x, y, w, h, 14, C_CARD);
  // top highlight band (fake gradient)
  rr_fill(dc, x + 1, y + 1, w - 2, 20, 13, C_CARD_HI);
  rr_fill(dc, x + 1, y + 10, w - 2, h - 11, 13, C_CARD);
  // border
  rr_stroke(dc, x, y, w, h, 14, C_BORDER, 1);
  // inner subtle neon ring
  rr_stroke(dc, x + 1, y + 1, w - 2, h - 2, 13, RGB(18,24,36), 1);
}

// ============================================================
// Round menu-toggle gadget (floating, draggable, premium)
// ============================================================
static int   g_gadget_x = -1, g_gadget_y = -1;
static bool  g_drag_gadget = false;
static POINT g_drag_off{};

static void draw_gadget(HDC dc) {
  int r = 32;
  if (g_gadget_x < 0) { g_gadget_x = 48; g_gadget_y = g_h/2; }
  int cx = g_gadget_x, cy = g_gadget_y;
  bool hover = (g_mouse.x - cx)*(g_mouse.x - cx) + (g_mouse.y - cy)*(g_mouse.y - cy) <= (r+4)*(r+4);
  // halo (fake glow layers)
  for (int k = 10; k >= 1; --k) {
    int alpha_approx = 2 + k;
    COLORREF c = RGB(alpha_approx, alpha_approx*2, alpha_approx*4);
    draw_circle(dc, cx, cy, r + k, c, 1);
  }
  // ring
  draw_circle(dc, cx, cy, r + 2, C_NEON_DARK, 2);
  // main button body
  fill_circle(dc, cx, cy, r,     hover ? C_CARD_HI : C_CARD);
  draw_circle(dc, cx, cy, r,     C_NEON, 2);
  // inner highlight
  fill_circle(dc, cx, cy - r/3, r/4, RGB(40,60,90));
  // label
  int tw_ = text_w(dc, "SW", g_f_title);
  draw_text(dc, cx - tw_/2 + 1, cy - 12, C_NEON_HI, "SW", g_f_title);
  // open indicator dot
  if (g_menu_open.load()) fill_circle(dc, cx, cy + r - 6, 3, C_NEON);
  // drag / click
  if (g_mdown && !g_drag_gadget && (g_mouse.x - cx)*(g_mouse.x - cx) + (g_mouse.y - cy)*(g_mouse.y - cy) <= r*r) {
    g_drag_gadget = true;
    g_drag_off.x = g_mouse.x - cx;
    g_drag_off.y = g_mouse.y - cy;
  }
  if (!g_mdown && g_drag_gadget) {
    g_drag_gadget = false;
    int dx = g_mouse.x - cx, dy = g_mouse.y - cy;
    if (abs(dx) + abs(dy) < 6) g_menu_open = !g_menu_open.load();
  }
  if (g_drag_gadget) {
    g_gadget_x = g_mouse.x - g_drag_off.x;
    g_gadget_y = g_mouse.y - g_drag_off.y;
    if (g_gadget_x < r) g_gadget_x = r;
    if (g_gadget_y < r) g_gadget_y = r;
    if (g_gadget_x > g_w - r) g_gadget_x = g_w - r;
    if (g_gadget_y > g_h - r) g_gadget_y = g_h - r;
  }
}

// ============================================================
// Sidebar
// ============================================================
enum Page {
  PG_WEAPONRY = 0, PG_VISUALS, PG_WORLD, PG_MISC, PG_CONFIG, PG_TELEMETRY,
  PG_COUNT
};
static int g_page = PG_WEAPONRY;

struct SideEntry { const char* label; const char* sub; int page; };
static const SideEntry SIDE[] = {
  { "Weaponry",      "Aimbot, targeting, control",   PG_WEAPONRY },
  { "Visuals",       "ESP, radar, screen",           PG_VISUALS  },
  { "World",         "Loot, vehicles, map",          PG_WORLD    },
  { "Miscellaneous", "Movement, world mods",         PG_MISC     },
  { "Configuration", "Keys, driver, loader",         PG_CONFIG   },
  { "Telemetry",     "Live log, debug, diagnostics", PG_TELEMETRY},
};
static void draw_sidebar(HDC dc, int x, int y, int w, int h) {
  rr_fill(dc, x, y, w, h, 14, C_SIDEBAR);
  rr_stroke(dc, x, y, w, h, 14, C_BORDER_DIM, 1);
  // brand block — bigger, pill behind logo
  int by = y + 24;
  rr_fill(dc, x + 16, by - 4, w - 32, 50, 10, C_CARD);
  rr_stroke(dc, x + 16, by - 4, w - 32, 50, 10, C_NEON_DARK, 1);
  fill_circle(dc, x + 32, by + 20, 7, C_NEON);
  fill_circle(dc, x + 32, by + 20, 3, C_TEXT);
  draw_text(dc, x + 48, by + 2,  C_TEXT, "TripleSW", g_f_brand);
  draw_text(dc, x + 48, by + 30, C_TEXT_DIM, "Rob Run External", g_f_sm);

  int iy = y + 110;
  for (int i = 0; i < (int)(sizeof(SIDE)/sizeof(SIDE[0])); ++i) {
    int ih = 56;
    bool active = g_page == SIDE[i].page;
    bool over = point_in(g_mouse, x + 10, iy, w - 20, ih);
    if (active) rr_fill(dc, x + 10, iy, w - 20, ih, 10, C_SIDE_ACT);
    else if (over) rr_fill(dc, x + 10, iy, w - 20, ih, 10, C_CARD_HI);
    // left indicator
    if (active) fill_rect(dc, x + 10, iy + 12, 3, ih - 24, C_NEON);
    draw_text(dc, x + 26, iy + 10, active ? C_TEXT : (over ? C_TEXT : C_TEXT_DIM), SIDE[i].label, g_f_body);
    draw_text(dc, x + 26, iy + 30, C_TEXT_FAINT, SIDE[i].sub, g_f_sm);
    if (click_in(x + 10, iy, w - 20, ih)) g_page = SIDE[i].page;
    iy += ih + 6;
  }

  // Status card at bottom
  int sy = y + h - 94;
  draw_line(dc, x + 20, sy, x + w - 20, sy, C_BORDER_DIM, 1);
  const char* st; COLORREF sc;
  if (!g_attached.load()) { st = "DRIVER OFFLINE"; sc = C_CRIM; }
  else if (!g_battle_model) { st = "RESOLVING..."; sc = C_WARN; }
  else { st = "LIVE"; sc = C_CIVIL; }
  draw_text(dc, x + 22, sy + 16, C_TEXT_DIM, "STATUS", g_f_sm);
  fill_circle(dc, x + 22 + 4, sy + 46 + 7, 4, sc);
  draw_text(dc, x + 22 + 16, sy + 42, sc, st, g_f_body);
}

// ============================================================
// Page content — grouped into cards
// ============================================================
static void page_weaponry(HDC dc, int x, int y, int w, int h) {
  int gap = 14;
  int col = (w - gap) / 2;
  int card_pad = 18;
  int card_pad_y = 16;

  // --- Card 1: Aimbot core ---
  int c1h = 260;
  draw_card(dc, x, y, col, c1h);
  int ix = x + card_pad, iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "AIMBOT");
  iy = wdg_toggle (dc, ix, iy, col - card_pad*2, "Enable Aimbot",        &cfg.aim_enabled);
  iy = wdg_toggle (dc, ix, iy, col - card_pad*2, "Enable Aim Key",       &cfg.aim_key_enabled);
  iy = wdg_keybind(dc, ix, iy, col - card_pad*2, "Aim Key",              &cfg.aim_key);
  iy = wdg_slider (dc, ix, iy, col - card_pad*2, "Aim Key Delay",        &cfg.aim_key_delay, 0, 30, " Ticks");
  iy = wdg_slider (dc, ix, iy, col - card_pad*2, "Aim Radius",           &cfg.aim_radius,    2, 300, "px");
  iy = wdg_slider (dc, ix, iy, col - card_pad*2, "Smoothing",            &cfg.aim_smoothing, 1, 20, "");

  // --- Card 2: Targeting ---
  int c2y = y + c1h + gap;
  int c2h = h - c1h - gap;
  draw_card(dc, x, c2y, col, c2h);
  ix = x + card_pad; iy = c2y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "TARGETING");
  const char* prios[] = { "Closest To Crosshair", "Lowest Health", "Closest Distance" };
  iy = wdg_dropdown(dc, ix, iy, col - card_pad*2, "Priority", prios[cfg.aim_priority%3], &cfg.aim_priority, 3);
  iy = wdg_slider  (dc, ix, iy, col - card_pad*2, "Maximum Distance",     &cfg.aim_max_dist, 1, 2000, " Meters");
  iy = wdg_toggle  (dc, ix, iy, col - card_pad*2, "Stick To Target",      &cfg.aim_stick_target);
  iy = wdg_toggle  (dc, ix, iy, col - card_pad*2, "Target Non-Visible",   &cfg.aim_target_nonvis);
  iy = wdg_toggle  (dc, ix, iy, col - card_pad*2, "Skip Knocked",         &cfg.aim_skip_knocked);
  iy = wdg_toggle  (dc, ix, iy, col - card_pad*2, "Skip Civilians",       &cfg.aim_skip_civilians);
  iy = wdg_toggle  (dc, ix, iy, col - card_pad*2, "Target Police",        &cfg.aim_target_cops);
  iy = wdg_toggle  (dc, ix, iy, col - card_pad*2, "Target Clan Members",  &cfg.aim_target_clan);

  // --- Card 3: Advanced + Weapon ---
  int rx = x + col + gap;
  int c3h = 220;
  draw_card(dc, rx, y, col, c3h);
  ix = rx + card_pad; iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "ADVANCED");
  iy = wdg_toggle (dc, ix, iy, col - card_pad*2, "Camera-Only Aimbot",   &cfg.aim_camera_only);
  iy = wdg_toggle (dc, ix, iy, col - card_pad*2, "Silent Aim (Risky)",   &cfg.aim_silent);
  iy = wdg_toggle (dc, ix, iy, col - card_pad*2, "Glass Visibility Fix", &cfg.aim_glass_vis_fix);
  iy = wdg_slider (dc, ix, iy, col - card_pad*2, "Aim Speed",            &cfg.aim_speed,  1, 100, "%");
  iy = wdg_slider (dc, ix, iy, col - card_pad*2, "Assist Strength",      &cfg.aim_assist, 1, 100, "%");

  // --- Card 4: Weapon control + visuals ---
  int c4y = y + c3h + gap;
  int c4h = h - c3h - gap;
  draw_card(dc, rx, c4y, col, c4h);
  ix = rx + card_pad; iy = c4y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "WEAPON CONTROL");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "No Spread", &cfg.aim_no_spread);
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "No Recoil", &cfg.aim_no_recoil);
  iy += 10;
  iy = wdg_card_header(dc, ix, iy, "AIMBOT VISUALS");
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "FOV Circle",         &cfg.aim_fov_circle);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Dynamic FOV Circle", &cfg.aim_fov_dynamic);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Target Line",        &cfg.aim_target_line);
}

static void page_visuals(HDC dc, int x, int y, int w, int h) {
  int gap = 14;
  int col = (w - gap) / 2;
  int card_pad = 18;
  int card_pad_y = 16;

  int c1h = 340;
  draw_card(dc, x, y, col, c1h);
  int ix = x + card_pad, iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "PLAYERS ESP");
  iy = wdg_toggle (dc, ix, iy, col - card_pad*2, "Enable Player ESP", &cfg.esp_enabled);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Box",              &cfg.esp_box);
  const char* bs[] = { "Full", "Corner" };
  iy = wdg_dropdown(dc, ix, iy, col - card_pad*2, "Box Style", bs[cfg.esp_box_style%2], &cfg.esp_box_style, 2);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Skeleton",      &cfg.esp_skeleton);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Joint Dots",    &cfg.esp_joint_dots);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Name",          &cfg.esp_name);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Health Bar",    &cfg.esp_hp);
  const char* hp[] = { "Left", "Right", "Top", "Bottom" };
  iy = wdg_dropdown(dc, ix, iy, col - card_pad*2, "HP Placement", hp[cfg.esp_hp_place%4], &cfg.esp_hp_place, 4);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Distance",      &cfg.esp_distance);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Snaplines",     &cfg.esp_snaplines);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Hide Dead",     &cfg.esp_hide_dead);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Knocked Label", &cfg.esp_knocked_lbl);

  int c2y = y + c1h + gap;
  int c2h = h - c1h - gap;
  draw_card(dc, x, c2y, col, c2h);
  ix = x + card_pad; iy = c2y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "RADAR");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Enable Radar", &cfg.radar_enabled);
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Size",         &cfg.radar_scale, 50, 150, "%");
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Range",        &cfg.radar_range, 20, 500, "m");

  int rx = x + col + gap;
  int c3h = 220;
  draw_card(dc, rx, y, col, c3h);
  ix = rx + card_pad; iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "ROLE FILTERS");
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Show Police",     &cfg.role_show_police);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Show Criminals",  &cfg.role_show_criminal);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Show Civilians",  &cfg.role_show_civilian);
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Show Other",      &cfg.role_show_other);

  int c4y = y + c3h + gap;
  int c4h = h - c3h - gap;
  draw_card(dc, rx, c4y, col, c4h);
  ix = rx + card_pad; iy = c4y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "DISTANCES & HEALTH");
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Player Range",       &cfg.esp_range_player, 10, 2000, "m");
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Name Range",         &cfg.esp_range_name,   10, 1000, "m");
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Weapon/Armor Range", &cfg.esp_range_weapon, 10, 1000, "m");
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Text Size",          &cfg.esp_text_size, 9, 18, "px");
  iy = wdg_checkbox(dc, ix, iy, col - card_pad*2, "Text Outline",     &cfg.esp_text_outline);
  iy = wdg_toggle (dc, ix, iy, col - card_pad*2, "Low-HP Warning",    &cfg.esp_low_hp_warn);
  iy = wdg_slider (dc, ix, iy, col - card_pad*2, "Low-HP Threshold",  &cfg.esp_low_hp_th, 1, 99, "%");
}

static void page_world(HDC dc, int x, int y, int w, int h) {
  int gap = 14;
  int col = (w - gap) / 2;
  int card_pad = 18;
  int card_pad_y = 16;

  int c1h = 300;
  draw_card(dc, x, y, col, c1h);
  int ix = x + card_pad, iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "LOOT");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Loot ESP",            &cfg.loot_enabled);
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Fast Loot Reveal",    &cfg.loot_fast_reveal);
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Reveal Speed",        &cfg.loot_reveal_speed, 1, 20, "x");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Fence Cash ESP",      &cfg.fence_cash_esp);
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Minimum Value",       &cfg.loot_min_value, 0, 100000, "$");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Hide Unpriced",       &cfg.loot_hide_unpriced);
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Loot Range",          &cfg.esp_range_loot, 10, 1000, "m");

  int c2y = y + c1h + gap;
  int c2h = h - c1h - gap;
  draw_card(dc, x, c2y, col, c2h);
  ix = x + card_pad; iy = c2y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "HOMESTEADS");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Door ESP",    &cfg.home_doors);
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Safe ESP",    &cfg.home_safes);
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Alarm ESP",   &cfg.home_alarms);

  int rx = x + col + gap;
  int c3h = 220;
  draw_card(dc, rx, y, col, c3h);
  ix = rx + card_pad; iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "VEHICLES & OBJECTS");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Vehicle ESP",       &cfg.world_vehicles);
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Vehicle Range",     &cfg.esp_range_vehicle, 10, 2000, "m");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Container ESP",     &cfg.world_containers);

  int c4y = y + c3h + gap;
  int c4h = h - c3h - gap;
  draw_card(dc, rx, c4y, col, c4h);
  ix = rx + card_pad; iy = c4y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "PLAYER LIST");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Show Player List", &cfg.player_list);
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Show Clan Tags",   &cfg.player_list_clan);
  iy += 8;
  iy = wdg_card_header(dc, ix, iy, "CROSSHAIR");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Enable Crosshair", &cfg.cross_enabled);
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Size",             &cfg.cross_size, 2, 40, "px");
}

static void page_misc(HDC dc, int x, int y, int w, int h) {
  int gap = 14;
  int col = (w - gap) / 2;
  int card_pad = 18;
  int card_pad_y = 16;

  int c1h = 240;
  draw_card(dc, x, y, col, c1h);
  int ix = x + card_pad, iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "MOVEMENT");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Player Noclip (exp)",  &cfg.noclip);
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Noclip Speed",         &cfg.noclip_speed, 100, 3000, "");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Freecam",              &cfg.freecam);
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Freecam Speed",        &cfg.freecam_speed, 100, 5000, "");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Bhop",                 &cfg.bhop);

  int c2y = y + c1h + gap;
  int c2h = h - c1h - gap;
  draw_card(dc, x, c2y, col, c2h);
  ix = x + card_pad; iy = c2y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "NATIVE CHEAT FLAGS (RISKY)");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Flip CheatModel",       &cfg.cheatmodel_flip);
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Flip AutoAimIntention", &cfg.autoaim_native);
  draw_text(dc, ix, iy + 4, C_TEXT_FAINT, "write-stub mode — 1-byte writes", g_f_sm);

  int rx = x + col + gap;
  int c3h = 260;
  draw_card(dc, rx, y, col, c3h);
  ix = rx + card_pad; iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "LOCAL SKY");
  const char* sm[] = { "Original", "No Sky", "Custom" };
  iy = wdg_dropdown(dc, ix, iy, col - card_pad*2, "Sky Mode", sm[cfg.sky_mode%3], &cfg.sky_mode, 3);
  if (cfg.sky_mode == SKY_CUSTOM) {
    iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Brightness", &cfg.sky_bright_p, 0, 300, "%");
    iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Horizon",    &cfg.sky_horiz_p, 0, 100, "%");
    iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Rotation",   &cfg.sky_rot, 0, 360, " deg");
    iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Sun Pitch",  &cfg.sun_pitch, -90, 90, " deg");
  }

  int c4y = y + c3h + gap;
  int c4h = h - c3h - gap;
  draw_card(dc, rx, c4y, col, c4h);
  ix = rx + card_pad; iy = c4y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "LOCAL FOG");
  const char* fm[] = { "Original", "No Fog", "Custom" };
  iy = wdg_dropdown(dc, ix, iy, col - card_pad*2, "Fog Mode", fm[cfg.fog_mode%3], &cfg.fog_mode, 3);
  if (cfg.fog_mode == FOG_CUSTOM) {
    iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Density",        &cfg.fog_density_p, 0, 500, "%");
    iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Start Distance", &cfg.fog_start, 0, 5000, "m");
    iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Opacity",        &cfg.fog_opacity_p, 0, 100, "%");
  }
}

static void page_telemetry(HDC dc, int x, int y, int w, int h) {
  int pad = 16;
  draw_card(dc, x, y, w, h);
  int ix = x + pad, iy = y + pad;
  iy = wdg_card_header(dc, ix, iy, "LIVE LOG — TripleSW.log (next to exe)");
  // "Export" / "Clear" buttons
  int bw = 120, bh = 26;
  int bx1 = x + w - pad - bw;
  int bx2 = bx1 - bw - 10;
  if (click_in(bx2, y + pad, bw, bh)) {
    std::lock_guard<std::mutex> g(g_log_mtx);
    g_log.clear();
    LOG("telemetry: log cleared via UI");
  }
  rr_fill  (dc, bx2, y + pad, bw, bh, 8, C_CARD_HI);
  rr_stroke(dc, bx2, y + pad, bw, bh, 8, C_BORDER, 1);
  draw_text(dc, bx2 + 18, y + pad + 5, C_NEON, "Clear Log", g_f_body);
  if (click_in(bx1, y + pad, bw, bh)) {
    if (g_log_file) { fclose(g_log_file); g_log_file = nullptr; }
    log_init();
    LOG("telemetry: log file reopened");
  }
  rr_fill  (dc, bx1, y + pad, bw, bh, 8, C_CARD_HI);
  rr_stroke(dc, bx1, y + pad, bw, bh, 8, C_BORDER, 1);
  draw_text(dc, bx1 + 14, y + pad + 5, C_NEON, "Reopen File", g_f_body);

  // log viewport
  int vx = ix, vy = iy + 10;
  int vw = w - pad * 2;
  int vh = h - (vy - y) - pad;
  rr_fill(dc, vx, vy, vw, vh, 10, RGB(10, 14, 22));
  rr_stroke(dc, vx, vy, vw, vh, 10, C_BORDER_DIM, 1);

  // render last N log lines that fit
  int line_h = 15;
  int visible = (vh - 16) / line_h;
  if (visible < 5) visible = 5;

  std::lock_guard<std::mutex> g(g_log_mtx);
  int n = (int)g_log.size();
  int start = n - visible; if (start < 0) start = 0;
  int ly = vy + 8;
  for (int i = start; i < n; ++i) {
    const std::string& s = g_log[i];
    COLORREF c = C_TEXT;
    if (s.find("FAIL") != std::string::npos || s.find("ACCESS_DENIED") != std::string::npos) c = C_CRIM;
    else if (s.find("WARN") != std::string::npos || s.find("stale") != std::string::npos) c = C_WARN;
    else if (s.find("HIT") != std::string::npos || s.find("LIVE") != std::string::npos || s.find("FOUND") != std::string::npos || s.find("OK") != std::string::npos) c = C_CIVIL;
    else if (s.find("resolve:") != std::string::npos || s.find("attach:") != std::string::npos) c = C_NEON;
    draw_text(dc, vx + 10, ly, c, s.c_str(), g_f_sm);
    ly += line_h;
  }
  if (n == 0) draw_text(dc, vx + 10, ly, C_TEXT_DIM, "(log is empty — perform an action)", g_f_sm);
}

static void page_config(HDC dc, int x, int y, int w, int h) {
  int gap = 14;
  int col = (w - gap) / 2;
  int card_pad = 18;
  int card_pad_y = 16;

  int c1h = 260;
  draw_card(dc, x, y, col, c1h);
  int ix = x + card_pad, iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "SHORTCUTS");
  iy = wdg_keybind(dc, ix, iy, col - card_pad*2, "Menu Toggle",   &cfg.key_menu);
  iy = wdg_keybind(dc, ix, iy, col - card_pad*2, "Freecam",       &cfg.key_freecam);
  iy = wdg_keybind(dc, ix, iy, col - card_pad*2, "Exit",          &cfg.key_exit);
  iy = wdg_keybind(dc, ix, iy, col - card_pad*2, "Aim Key",       &cfg.aim_key);

  int c2y = y + c1h + gap;
  int c2h = h - c1h - gap;
  draw_card(dc, x, c2y, col, c2h);
  ix = x + card_pad; iy = c2y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "OVERLAY");
  iy = wdg_toggle(dc, ix, iy, col - card_pad*2, "Performance HUD",    &cfg.perf_hud);
  iy = wdg_slider(dc, ix, iy, col - card_pad*2, "Overlay FPS Limit",  &cfg.overlay_fps, 30, 240, "");

  int rx = x + col + gap;
  draw_card(dc, rx, y, col, h);
  ix = rx + card_pad; iy = y + card_pad_y;
  iy = wdg_card_header(dc, ix, iy, "STATUS");
  char buf[128];
  snprintf(buf, sizeof buf, "driver: %s", g_attached.load() ? "attached" : "not loaded");
  draw_text(dc, ix, iy, g_attached.load() ? C_CIVIL : C_CRIM, buf, g_f_body); iy += 22;
  snprintf(buf, sizeof buf, "pid: %lu", g_pid);
  draw_text(dc, ix, iy, C_TEXT, buf, g_f_body); iy += 22;
  snprintf(buf, sizeof buf, "base: 0x%llX", (unsigned long long)g_base);
  draw_text(dc, ix, iy, C_TEXT, buf, g_f_body); iy += 22;
  snprintf(buf, sizeof buf, "BattleModel: 0x%llX", (unsigned long long)g_battle_model);
  draw_text(dc, ix, iy, C_TEXT, buf, g_f_body); iy += 22;
  snprintf(buf, sizeof buf, "entities: %zu", g_ents.size());
  draw_text(dc, ix, iy, C_TEXT, buf, g_f_body); iy += 22;
  snprintf(buf, sizeof buf, "fps: %.0f  snap: %.1fms", g_fps.load(), g_snap_ms.load());
  draw_text(dc, ix, iy, C_TEXT, buf, g_f_body); iy += 28;

  // Auto-Update block
  iy = wdg_card_header(dc, ix, iy, "AUTO-UPDATE");
  snprintf(buf, sizeof buf, "local v%d   remote v%d", kVersion, g_remote_ver.load());
  draw_text(dc, ix, iy, C_TEXT, buf, g_f_body); iy += 22;
  {
    std::lock_guard<std::mutex> g(g_update_status_mtx);
    if (g_update_status[0])
      draw_text(dc, ix, iy, C_TEXT_DIM, g_update_status, g_f_sm);
  }
  iy += 22;
  // "Check now" button
  int bw2 = 140, bh2 = 26;
  bool hover = point_in(g_mouse, ix, iy, bw2, bh2);
  rr_fill(dc, ix, iy, bw2, bh2, 8, hover ? C_NEON_DARK : C_CARD_HI);
  rr_stroke(dc, ix, iy, bw2, bh2, 8, C_NEON, 1);
  draw_text(dc, ix + 14, iy + 5, C_NEON, "Check for Updates", g_f_sm);
  if (click_in(ix, iy, bw2, bh2) && !g_updating.load()) {
    std::thread(update_thread).detach();
  }
  iy += bh2 + 10;
  draw_text(dc, ix, iy, C_TEXT_FAINT, "URL from triplesw.update", g_f_sm); iy += 16;
  draw_text(dc, ix, iy, C_TEXT_FAINT, "(or default build URL)", g_f_sm); iy += 20;
  draw_text(dc, ix, iy, C_TEXT_DIM, "Loader: UpdateAgent.exe", g_f_sm); iy += 16;
  draw_text(dc, ix, iy, C_TEXT_DIM, "Built by Olivia", g_f_sm);
}

// ============================================================
// Menu shell
// ============================================================
static void draw_menu(HDC dc) {
  if (!g_menu_open.load()) return;
  int W = 980, H = 620;
  int X = (g_w - W) / 2, Y = (g_h - H) / 2;
  int SIDE_W = 240;
  int pad = 16;

  // soft shadow
  rr_fill(dc, X + 4, Y + 8, W, H, 18, RGB(2,4,8));
  rr_fill(dc, X + 2, Y + 4, W, H, 18, RGB(4,6,10));
  // base
  rr_fill(dc, X, Y, W, H, 18, C_BG);
  rr_stroke(dc, X, Y, W, H, 18, C_BORDER, 1);

  // sidebar panel inset
  draw_sidebar(dc, X + pad, Y + pad, SIDE_W, H - pad*2);

  // content area
  int cx = X + SIDE_W + pad * 2;
  int cy = Y + pad;
  int cw = W - SIDE_W - pad * 3;
  int ch = H - pad * 2;

  // content header
  const char* titles[] = { "Weaponry", "Visuals", "World", "Miscellaneous", "Configuration", "Telemetry" };
  const char* subs[]   = {
    "Aim, targeting, weapon control",
    "ESP, radar, overlay distances",
    "Loot, vehicles, homesteads",
    "Movement, world mods, native flags",
    "Shortcuts, driver status, overlay",
    "Live log, diagnostics, debug trail",
  };
  draw_text(dc, cx + 4, cy + 4,  C_TEXT, titles[g_page], g_f_title);
  draw_text(dc, cx + 4, cy + 38, C_TEXT_DIM, subs[g_page], g_f_sm);

  int by = cy + 72;
  int bh = ch - 72;
  switch (g_page) {
    case PG_WEAPONRY: page_weaponry(dc, cx, by, cw, bh); break;
    case PG_VISUALS:  page_visuals (dc, cx, by, cw, bh); break;
    case PG_WORLD:    page_world   (dc, cx, by, cw, bh); break;
    case PG_MISC:     page_misc    (dc, cx, by, cw, bh); break;
    case PG_CONFIG:   page_config  (dc, cx, by, cw, bh); break;
    case PG_TELEMETRY:page_telemetry(dc, cx, by, cw, bh); break;
  }

  // Rebind modal overlay
  if (g_rebind_target) {
    rr_fill(dc, X, Y, W, H, 18, RGB(0,0,0)); // dim
    rr_fill(dc, X, Y, W, H, 18, RGB(0,0,0));
    int mw = 380, mh = 140;
    int mx = X + (W - mw) / 2, my = Y + (H - mh) / 2;
    rr_fill(dc, mx, my, mw, mh, 12, C_CARD);
    rr_stroke(dc, mx, my, mw, mh, 12, C_NEON, 2);
    draw_text(dc, mx + 20, my + 20, C_NEON, "Rebind key", g_f_title);
    char b[80]; snprintf(b, sizeof b, "Press any key for %s", g_rebind_label);
    draw_text(dc, mx + 20, my + 60, C_TEXT, b, g_f_body);
    draw_text(dc, mx + 20, my + 100, C_TEXT_DIM, "Esc to cancel", g_f_sm);
    if (khold(VK_ESCAPE)) { g_rebind_target = nullptr; g_rebind_label[0] = 0; }
  }
}

// ============================================================
// In-game overlay (non-menu)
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
  draw_circle(dc, g_w/2, g_h/2, cfg.aim_radius, C_NEON, 1);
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
  rr_fill(dc, ox, oy, sz, sz, 10, RGB(10,14,22));
  rr_stroke(dc, ox, oy, sz, sz, 10, C_NEON_DARK, 1);
  draw_line(dc, ox+sz/2, oy, ox+sz/2, oy+sz, C_BORDER_DIM);
  draw_line(dc, ox, oy+sz/2, ox+sz, oy+sz/2, C_BORDER_DIM);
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
    fill_circle(dc, px, py, 3, role_color(e.role, e.knocked));
  }
  fill_circle(dc, ox+sz/2, oy+sz/2, 3, C_TEXT);
}
static void draw_player_list(HDC dc) {
  if (!cfg.player_list) return;
  int px = g_w - 280, py = 280, pw = 250, ph = 400;
  rr_fill(dc, px, py, pw, ph, 10, C_CARD);
  rr_stroke(dc, px, py, pw, ph, 10, C_BORDER, 1);
  draw_text(dc, px + 14, py + 10, C_NEON, "PLAYERS", g_f_sect);
  int ly = py + 36;
  for (auto& e : g_ents) {
    if (!e.valid) continue;
    char buf[80]; snprintf(buf, sizeof buf, "%3d hp  %s", e.hp,
                           e.role == RK_POLICE ? "COP" : e.role == RK_CRIMINAL ? "ROB" : e.role == RK_CIVILIAN ? "CIV" : "???");
    draw_text(dc, px + 14, ly, role_color(e.role, false), buf, g_f_sm);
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
  snprintf(buf, sizeof buf, "FPS %.0f  SNAP %.1fms  ENT %zu", g_fps.load(), g_snap_ms.load(), g_ents.size());
  int tw = text_w(dc, buf, g_f_sm);
  rr_fill(dc, g_w - tw - 30, g_h - 36, tw + 20, 24, 10, C_CARD);
  rr_stroke(dc, g_w - tw - 30, g_h - 36, tw + 20, 24, 10, C_BORDER_DIM, 1);
  draw_text(dc, g_w - tw - 20, g_h - 32, C_NEON, buf, g_f_sm);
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
  draw_gadget(dc);
}

// ============================================================
// Win32 / loop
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
  // ANTIALIASED_QUALITY plays nicer with colorkey layered windows than ClearType.
  // Larger sizes + heavier weights also kill the pixel look.
  g_f_brand = CreateFontA(30, 0, 0, 0, FW_BOLD,     0,0,0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, "Segoe UI Variable Display");
  g_f_title = CreateFontA(24, 0, 0, 0, FW_SEMIBOLD, 0,0,0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, "Segoe UI Variable Display");
  g_f_sect  = CreateFontA(14, 0, 0, 0, FW_BOLD,     0,0,0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, "Segoe UI Variable Small");
  g_f_body  = CreateFontA(16, 0, 0, 0, FW_NORMAL,   0,0,0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, "Segoe UI Variable Text");
  g_f_sm    = CreateFontA(13, 0, 0, 0, FW_NORMAL,   0,0,0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, "Segoe UI Variable Small");
  g_f_key   = CreateFontA(14, 0, 0, 0, FW_SEMIBOLD, 0,0,0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, "Segoe UI Variable Text");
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
  // interactive whenever menu open, rebinding, or near the gadget
  bool open = g_menu_open.load();
  bool near_gadget = false;
  if (g_gadget_x > 0) {
    int r = 28;
    int dx = g_mouse.x - g_gadget_x, dy = g_mouse.y - g_gadget_y;
    near_gadget = (dx*dx + dy*dy) <= r*r;
  }
  bool interactive = open || g_rebind_target != nullptr || near_gadget || g_drag_gadget;
  LONG ex = GetWindowLongW(g_hwnd, GWL_EXSTYLE);
  LONG want = ex;
  if (interactive) want = (ex & ~WS_EX_TRANSPARENT) & ~WS_EX_NOACTIVATE;
  else             want = (ex |  WS_EX_TRANSPARENT) |  WS_EX_NOACTIVATE;
  if (want != ex) SetWindowLongW(g_hwnd, GWL_EXSTYLE, want);
  if (interactive != g_last_menu_state) {
    if (interactive) { SetForegroundWindow(g_hwnd); SetFocus(g_hwnd); ShowCursor(TRUE); }
    else { ShowCursor(FALSE); }
    g_last_menu_state = interactive;
  }
}
static void poll_mouse() {
  GetCursorPos(&g_mouse);
  g_mprev = g_mdown;
  g_mdown = khold(VK_LBUTTON);
  g_mclick = (g_mdown && !g_mprev);
}
static void poll_hotkeys() {
  static bool prev_menu=false, prev_exit=false, prev_freec=false;
  bool cur_menu  = khold(cfg.key_menu);
  bool cur_exit  = khold(cfg.key_exit);
  bool cur_freec = khold(cfg.key_freecam);
  if (!g_rebind_target) {
    if (cur_menu  && !prev_menu)  g_menu_open = !g_menu_open.load();
    if (cur_exit  && !prev_exit)  g_run = false;
    if (cur_freec && !prev_freec) cfg.freecam = !cfg.freecam;
  }
  prev_menu = cur_menu; prev_exit = cur_exit; prev_freec = cur_freec;
}
// ============================================================
// WinHTTP GET → byte vector
// ============================================================
static bool http_get_url(const wchar_t* url, std::vector<uint8_t>& data) {
  URL_COMPONENTS uc{}; uc.dwStructSize = sizeof(uc);
  wchar_t host[256] = {}, path[2048] = {};
  uc.lpszHostName = host; uc.dwHostNameLength = 255;
  uc.lpszUrlPath = path; uc.dwUrlPathLength = 2047;
  if (!WinHttpCrackUrl(url, 0, 0, &uc)) return false;
  bool secure = (uc.nScheme == INTERNET_SCHEME_HTTPS);
  INTERNET_PORT port = uc.nPort ? uc.nPort : (secure ? 443 : 80);
  HINTERNET sess = WinHttpOpen(L"TripleSW/5", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!sess) return false;
  HINTERNET conn = WinHttpConnect(sess, host, port, 0);
  if (!conn) { WinHttpCloseHandle(sess); return false; }
  HINTERNET req = WinHttpOpenRequest(conn, L"GET", path, NULL,
                                     WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                     secure ? WINHTTP_FLAG_SECURE : 0);
  if (!req) { WinHttpCloseHandle(conn); WinHttpCloseHandle(sess); return false; }
  bool ok = false;
  if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                         WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
   && WinHttpReceiveResponse(req, NULL)) {
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(req, &avail) && avail > 0) {
      std::vector<uint8_t> buf(avail);
      DWORD read = 0;
      if (!WinHttpReadData(req, buf.data(), avail, &read)) break;
      data.insert(data.end(), buf.begin(), buf.begin() + read);
      if (data.size() > 100 * 1024 * 1024) break;  // 100 MB safety
    }
    ok = !data.empty();
  }
  WinHttpCloseHandle(req);
  WinHttpCloseHandle(conn);
  WinHttpCloseHandle(sess);
  return ok;
}

// ============================================================
// Updater
// ============================================================
static std::wstring get_self_dir() {
  wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH);
  std::wstring s(p); size_t i = s.find_last_of(L'\\');
  return i == std::wstring::npos ? L"." : s.substr(0, i);
}
static std::wstring get_self_path() {
  wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH);
  return std::wstring(p);
}
static std::wstring load_configured_url() {
  std::wstring dir = get_self_dir();
  std::wstring cfg = dir + L"\\triplesw.update";
  HANDLE f = CreateFileW(cfg.c_str(), GENERIC_READ, FILE_SHARE_READ,
                         NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (f == INVALID_HANDLE_VALUE) return kDefaultVersionURL;
  char buf[2048] = {}; DWORD rd = 0;
  ReadFile(f, buf, sizeof buf - 1, &rd, NULL);
  CloseHandle(f);
  // trim
  while (rd > 0 && (buf[rd-1] == '\r' || buf[rd-1] == '\n' || buf[rd-1] == ' ' || buf[rd-1] == '\t')) buf[--rd] = 0;
  if (rd < 8) return kDefaultVersionURL;
  // utf8 → utf16 (ASCII subset is 1:1)
  std::wstring w; w.reserve(rd);
  for (DWORD i = 0; i < rd; ++i) w.push_back((wchar_t)(uint8_t)buf[i]);
  return w;
}

static void update_thread() {
  using namespace std::chrono_literals;
  std::this_thread::sleep_for(2s);

  // Cleanup any .old left from a previous swap
  {
    std::wstring self = get_self_path();
    size_t dot = self.rfind(L'.');
    std::wstring oldp = self.substr(0, dot) + L".old.exe";
    DeleteFileW(oldp.c_str());
  }

  std::wstring version_url = load_configured_url();
  set_status("checking for updates...");

  std::vector<uint8_t> ver_data;
  if (!http_get_url(version_url.c_str(), ver_data)) {
    set_status("update check failed (no network / URL)");
    return;
  }
  ver_data.push_back(0);
  std::string s((char*)ver_data.data());
  int remote = atoi(s.c_str());
  g_remote_ver = remote;
  if (remote <= kVersion) {
    char buf[96]; snprintf(buf, sizeof buf, "up to date (v%d, remote v%d)", kVersion, remote);
    set_status(buf);
    return;
  }
  size_t nl = s.find('\n');
  if (nl == std::string::npos) { set_status("update: VERSION.txt missing exe url"); return; }
  std::string exe_url_a = s.substr(nl + 1);
  while (!exe_url_a.empty() && (exe_url_a.back() == '\n' || exe_url_a.back() == '\r' || exe_url_a.back() == ' '))
    exe_url_a.pop_back();
  std::wstring exe_url;
  for (char c : exe_url_a) exe_url.push_back((wchar_t)(uint8_t)c);

  char statbuf[128]; snprintf(statbuf, sizeof statbuf, "downloading update v%d...", remote);
  set_status(statbuf);
  g_updating = true;

  std::vector<uint8_t> exe_data;
  if (!http_get_url(exe_url.c_str(), exe_data)) {
    g_updating = false;
    set_status("update download failed");
    return;
  }
  if (exe_data.size() < 4096 || exe_data[0] != 'M' || exe_data[1] != 'Z') {
    g_updating = false;
    set_status("update file is not a valid exe — aborted");
    return;
  }

  std::wstring self = get_self_path();
  size_t dot = self.rfind(L'.');
  std::wstring base = self.substr(0, dot);
  std::wstring newp = base + L".new.exe";
  std::wstring oldp = base + L".old.exe";

  // write new
  HANDLE wf = CreateFileW(newp.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (wf == INVALID_HANDLE_VALUE) { g_updating = false; set_status("update: cannot write .new"); return; }
  DWORD written = 0;
  WriteFile(wf, exe_data.data(), (DWORD)exe_data.size(), &written, NULL);
  CloseHandle(wf);
  if (written != exe_data.size()) { DeleteFileW(newp.c_str()); g_updating = false; set_status("update: short write"); return; }

  // rename self → .old (works while running on Windows), new → self
  if (!MoveFileW(self.c_str(), oldp.c_str())) {
    DeleteFileW(newp.c_str()); g_updating = false; set_status("update: rename self failed"); return;
  }
  if (!MoveFileW(newp.c_str(), self.c_str())) {
    MoveFileW(oldp.c_str(), self.c_str()); // rollback
    g_updating = false; set_status("update: rename new failed"); return;
  }

  // launch new exe and exit
  STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
  if (CreateProcessW(self.c_str(), NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    set_status("relaunching...");
    g_run = false;
    Sleep(300);
    ExitProcess(0);
  }
  g_updating = false;
  set_status("update staged, restart to apply");
}

static void attach_loop() {
  LOG("attach: loop starting");
  int tick = 0;
  while (g_run.load()) {
    if (g_attached.load()) { std::this_thread::sleep_for(std::chrono::seconds(5)); continue; }
    if (!NaInit()) {
      if ((tick++ % 10) == 0) LOG("attach: NaInit FAIL — driver not loaded (HKLM\\SYSTEM\\NaCoreFilter missing)");
      std::this_thread::sleep_for(std::chrono::seconds(2));
      continue;
    }
    LOG("attach: NaInit OK — shared memory mapped");
    g_pid = find_pid_by_name(L"ROB RUN.exe");
    if (!g_pid) {
      LOG("attach: 'ROB RUN.exe' NOT FOUND in process list — is the game running?");
      NaClose(); std::this_thread::sleep_for(std::chrono::seconds(2)); continue;
    }
    LOG("attach: found ROB RUN.exe pid=%lu", g_pid);
    if (!resolve_battle_model()) {
      LOG("attach: resolve_battle_model FAIL — retry in 2s");
      NaClose(); std::this_thread::sleep_for(std::chrono::seconds(2)); continue;
    }
    g_attached = true;
    LOG("attach: LIVE — BattleModel=0x%llX base=0x%llX", (unsigned long long)g_battle_model, (unsigned long long)g_base);
  }
  LOG("attach: loop exit");
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
  log_init();
  LOG("boot: TripleSW v%d starting", kVersion);
  if (!overlay_init()) { LOG("boot: overlay_init FAIL"); return 1; }
  LOG("boot: overlay_init OK (%dx%d)", g_w, g_h);
  std::thread att(attach_loop);
  std::thread wk(worker);
  std::thread upd(update_thread);
  upd.detach();
  auto next = std::chrono::steady_clock::now();
  MSG msg{};
  while (msg.message != WM_QUIT && g_run.load()) {
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg); DispatchMessageW(&msg);
      if (msg.message == WM_QUIT) g_run = false;
    }
    poll_mouse();
    poll_hotkeys();
    poll_rebind();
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
  DeleteObject(g_f_brand); DeleteObject(g_f_title); DeleteObject(g_f_sect);
  DeleteObject(g_f_body);  DeleteObject(g_f_sm); DeleteObject(g_f_key);
  DestroyWindow(g_hwnd);
  LOG("boot: TripleSW shutdown");
  log_close();
  return 0;
}
