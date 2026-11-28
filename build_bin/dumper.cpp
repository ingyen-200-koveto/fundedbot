// robrun_dump.exe — attach to RobRun, sig-scan the mapped image, write offsets.json
// Built by Olivia — https://discord.gg/ojailbreaks
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <winternl.h>

// NtQueryInformationProcess prototype (winternl has it but not always with full struct)
extern "C" NTSTATUS NTAPI NtQueryInformationProcess(
  HANDLE, PROCESSINFOCLASS, PVOID, ULONG, PULONG);
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <thread>

static const wchar_t* kProcess = L"ROB RUN.exe";

// ---------------- memory attach ----------------
struct Mem {
  HANDLE h{}; DWORD pid{}; uintptr_t base{}; size_t msize{};

  // method 1: toolhelp (works unless anti-cheat hides the process)
  bool find_pid_toolhelp() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{ sizeof pe };
    if (Process32FirstW(snap, &pe))
      do { if (_wcsicmp(pe.szExeFile, kProcess) == 0) { pid = pe.th32ProcessID; break; } }
      while (Process32NextW(snap, &pe));
    CloseHandle(snap);
    return pid != 0;
  }

  // method 2: EnumProcesses (psapi) - different kernel path, less commonly hooked
  bool find_pid_psapi() {
    DWORD pids[4096], cb = 0;
    if (!EnumProcesses(pids, sizeof pids, &cb)) return false;
    DWORD n = cb / sizeof(DWORD);
    for (DWORD i = 0; i < n; ++i) {
      if (!pids[i]) continue;
      HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[i]);
      if (!p) continue;
      wchar_t path[MAX_PATH] = {};
      DWORD sz = MAX_PATH;
      if (QueryFullProcessImageNameW(p, 0, path, &sz)) {
        wchar_t* name = wcsrchr(path, L'\\'); name = name ? name + 1 : path;
        if (_wcsicmp(name, kProcess) == 0) { pid = pids[i]; CloseHandle(p); return true; }
      }
      CloseHandle(p);
    }
    return false;
  }

  bool resolve_module_toolhelp() {
    HANDLE ms = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (ms == INVALID_HANDLE_VALUE) return false;
    MODULEENTRY32W me{ sizeof me }; bool ok = false;
    if (Module32FirstW(ms, &me))
      do { if (_wcsicmp(me.szModule, kProcess) == 0) { base = (uintptr_t)me.modBaseAddr; msize = me.modBaseSize; ok = true; break; } }
      while (Module32NextW(ms, &me));
    CloseHandle(ms);
    return ok;
  }

  // module via PEB — bypasses toolhelp AND psapi hooks.
  // Reads PEB->ImageBaseAddress directly, then the PE header for SizeOfImage.
  bool resolve_module_peb() {
    PROCESS_BASIC_INFORMATION pbi{};
    ULONG ret = 0;
    NTSTATUS s = NtQueryInformationProcess(h, ProcessBasicInformation, &pbi, sizeof pbi, &ret);
    if (s != 0 || !pbi.PebBaseAddress) {
      fprintf(stderr, "[-] NtQueryInformationProcess -> status=0x%lx\n", s);
      return false;
    }
    uintptr_t peb = (uintptr_t)pbi.PebBaseAddress;
    uintptr_t imageBase = 0;
    SIZE_T got = 0;
    // PEB64: ImageBaseAddress at +0x10
    if (!ReadProcessMemory(h, (LPCVOID)(peb + 0x10), &imageBase, sizeof imageBase, &got) || !imageBase) {
      fprintf(stderr, "[-] PEB read failed, GetLastError=%lu\n", GetLastError());
      return false;
    }
    IMAGE_DOS_HEADER dos{};
    if (!ReadProcessMemory(h, (LPCVOID)imageBase, &dos, sizeof dos, &got) || dos.e_magic != IMAGE_DOS_SIGNATURE) {
      fprintf(stderr, "[-] DOS header read failed\n");
      return false;
    }
    IMAGE_NT_HEADERS64 nt{};
    if (!ReadProcessMemory(h, (LPCVOID)(imageBase + dos.e_lfanew), &nt, sizeof nt, &got) || nt.Signature != IMAGE_NT_SIGNATURE) {
      fprintf(stderr, "[-] NT headers read failed\n");
      return false;
    }
    base = imageBase;
    msize = nt.OptionalHeader.SizeOfImage;
    return true;
  }

  // module via psapi — works even when toolhelp module snap is blocked
  bool resolve_module_psapi() {
    HMODULE mods[1024]; DWORD cb = 0;
    if (!EnumProcessModulesEx(h, mods, sizeof mods, &cb, LIST_MODULES_64BIT)) return false;
    DWORD n = cb / sizeof(HMODULE);
    for (DWORD i = 0; i < n; ++i) {
      wchar_t name[MAX_PATH] = {};
      if (GetModuleBaseNameW(h, mods[i], name, MAX_PATH)) {
        if (_wcsicmp(name, kProcess) == 0) {
          MODULEINFO mi{};
          if (GetModuleInformation(h, mods[i], &mi, sizeof mi)) {
            base = (uintptr_t)mi.lpBaseOfDll; msize = mi.SizeOfImage; return true;
          }
        }
      }
    }
    // fallback: just use the first module (main exe is always first)
    if (n > 0) {
      MODULEINFO mi{};
      if (GetModuleInformation(h, mods[0], &mi, sizeof mi)) {
        base = (uintptr_t)mi.lpBaseOfDll; msize = mi.SizeOfImage; return true;
      }
    }
    return false;
  }

  bool attach(DWORD forced_pid = 0) {
    if (forced_pid) { pid = forced_pid; }
    else if (!find_pid_toolhelp()) { if (!find_pid_psapi()) { fprintf(stderr, "[-] find_pid: both toolhelp and psapi failed\n"); return false; } }
    fprintf(stderr, "[*] opening process pid=%lu ...\n", pid);

    struct F { DWORD f; const char* n; } flags[] = {
      { PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, "VM_READ|QUERY_INFO" },
      { PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION, "VM_READ|QUERY_LIMITED" },
      { PROCESS_QUERY_INFORMATION, "QUERY_INFO" },
      { PROCESS_QUERY_LIMITED_INFORMATION, "QUERY_LIMITED" },
    };
    for (auto& fl : flags) {
      h = OpenProcess(fl.f, FALSE, pid);
      if (h) { fprintf(stderr, "[+] OpenProcess OK with flags: %s\n", fl.n); break; }
      fprintf(stderr, "[-] OpenProcess %s -> GetLastError = %lu\n", fl.n, GetLastError());
    }
    if (!h) {
      fprintf(stderr, "[!] all OpenProcess attempts blocked.\n");
      fprintf(stderr, "[!] likely cause: anti-cheat ObRegisterCallbacks filter in the kernel.\n");
      fprintf(stderr, "[!] user-mode cannot bypass this — a kernel driver is required.\n");
      return false;
    }
    if (resolve_module_peb())      { fprintf(stderr, "[+] module base via PEB:      0x%llx (size=0x%zx)\n", (unsigned long long)base, msize); return true; }
    if (resolve_module_toolhelp()) { fprintf(stderr, "[+] module base via toolhelp: 0x%llx\n", (unsigned long long)base); return true; }
    if (resolve_module_psapi())    { fprintf(stderr, "[+] module base via psapi:    0x%llx\n", (unsigned long long)base); return true; }
    fprintf(stderr, "[-] attach: have handle but could not resolve module base (all 3 methods failed)\n");
    CloseHandle(h); h = nullptr;
    return false;
  }
  bool read(uintptr_t a, void* b, size_t n) const {
    SIZE_T got = 0; return ReadProcessMemory(h, (LPCVOID)a, b, n, &got);
  }
} g_mem;

// ---------------- pattern scanner ----------------
struct Scanner {
  std::vector<uint8_t> img;
  uintptr_t base{}; size_t size{};

  bool snapshot() {
    base = g_mem.base; size = g_mem.msize;
    img.assign(size, 0);
    const size_t chunk = 1 << 20;
    size_t read_total = 0;
    for (size_t off = 0; off < size; off += chunk) {
      size_t n = (chunk < size - off) ? chunk : (size - off);
      SIZE_T got = 0;
      ReadProcessMemory(g_mem.h, (LPCVOID)(base + off), img.data() + off, n, &got);
      read_total += got;
    }
    printf("[+] snapshot: %zu / %zu bytes\n", read_total, size);
    return read_total > size / 2;
  }

  static bool parse(const char* s, std::vector<int>& out) {
    out.clear();
    std::istringstream is(s); std::string t;
    while (is >> t) {
      if (t == "?" || t == "??") out.push_back(-1);
      else out.push_back((int)std::stoul(t, nullptr, 16));
    }
    return !out.empty();
  }

  uintptr_t find(const char* pat) const {
    std::vector<int> p; if (!parse(pat, p)) return 0;
    if (p.empty() || p.size() > size) return 0;
    const uint8_t* buf = img.data();
    for (size_t i = 0; i + p.size() <= size; ++i) {
      bool ok = true;
      for (size_t j = 0; j < p.size(); ++j) {
        if (p[j] == -1) continue;
        if (buf[i + j] != (uint8_t)p[j]) { ok = false; break; }
      }
      if (ok) return base + i;
    }
    return 0;
  }

  uintptr_t rip_rel(uintptr_t at, int disp_off, int inst_len) const {
    if (!at) return 0;
    int32_t d = *reinterpret_cast<const int32_t*>(img.data() + (at - base) + disp_off);
    return at + inst_len + (int64_t)d;
  }
};

// ---------------- signatures ----------------
// UE4/5 shipping standard anchors — proven patterns for the three big pointers.
struct Sig { const char* name; const char* pat; int disp_off; int inst_len; };
static const Sig g_sigs[] = {
  // GWorld / UWorld singleton:  48 8B 05 ?? ?? ?? ??   mov rax, [rip+disp]
  { "UWorld",      "48 8B 05 ? ? ? ? 48 8B 88 ? ? ? ? 48 85 C9 74",  3, 7 },
  { "UWorld_alt",  "48 8B 05 ? ? ? ? 48 85 C0 74 ? 48 8D",            3, 7 },
  // FNamePool GNames: 48 8D 05 ?? ?? ?? ??   lea rax, [rip+disp]
  { "GNames",      "48 8D 05 ? ? ? ? EB ? 48 8D 0D",                  3, 7 },
  { "GNames_alt",  "48 8D 0D ? ? ? ? E8 ? ? ? ? C6 05",               3, 7 },
  // GUObjectArray singleton
  { "GObjects",    "48 8B 05 ? ? ? ? 48 8B 0C C8 48 8D 04 D1 EB",     3, 7 },
  { "GObjects_alt","48 8D 0D ? ? ? ? E8 ? ? ? ? 48 8B C8 E8 ? ? ? ? 48 8B 0D", 3, 7 },
  // GEngine
  { "GEngine",     "48 8B 05 ? ? ? ? 48 8B 88 ? ? ? ? 48 85 C9 74 ? 48 8B 01", 3, 7 },
  // ProcessEvent prologue
  { "ProcessEvent","40 55 56 57 41 54 41 55 41 56 41 57 48 81 EC ? ? ? ? 48 8D 6C 24 ? 48 89 9D", 0, 0 },
};

static void write_json(const std::filesystem::path& out,
                       const std::vector<std::pair<std::string,uintptr_t>>& rvas) {
  std::ofstream f(out);
  f << "{\n";
  f << "  \"process\": \"ROB RUN.exe\",\n";
  f << "  \"module_base\": \"0x" << std::hex << g_mem.base << "\",\n";
  f << "  \"module_size\": \"0x" << std::hex << g_mem.msize << "\",\n";
  f << "  \"timestamp\":   " << std::dec << std::chrono::duration_cast<std::chrono::seconds>(
       std::chrono::system_clock::now().time_since_epoch()).count() << ",\n";
  f << "  \"offsets\": {\n";
  for (size_t i = 0; i < rvas.size(); ++i) {
    f << "    \"" << rvas[i].first << "_rva\": \"0x" << std::hex << rvas[i].second << "\"";
    if (i + 1 < rvas.size()) f << ",";
    f << "\n";
  }
  f << "  }\n";
  f << "}\n";
  f.close();
}

static void write_header(const std::filesystem::path& out,
                         const std::vector<std::pair<std::string,uintptr_t>>& rvas) {
  std::ofstream f(out);
  f << "// auto-generated by robrun_dump — paste into ollie.cpp off{} block\n";
  f << "#pragma once\n#include <cstdint>\nnamespace off {\n";
  for (auto& r : rvas)
    f << "  inline constexpr uintptr_t " << r.first << " = 0x" << std::hex << r.second << ";\n";
  f << "}\n";
}

int wmain(int argc, wchar_t** argv) {
  SetConsoleTitleW(L"robrun_dump — ollie bench");
  printf("robrun_dump — Built by Olivia — https://discord.gg/ojailbreaks\n");

  DWORD forced_pid = 0;
  if (argc > 1) {
    forced_pid = (DWORD)_wtoi(argv[1]);
    wprintf(L"[*] using PID from command line: %lu\n", forced_pid);
  } else {
    wprintf(L"[*] searching for %ls (toolhelp + psapi) ...\n", kProcess);
    wprintf(L"[*] if anti-cheat hides the process, run with PID:\n");
    wprintf(L"      robrun_dump_v4.exe 376\n");
  }

  for (int i = 0; i < 60; ++i) {
    if (g_mem.attach(forced_pid)) break;
    std::this_thread::sleep_for(std::chrono::seconds(1));
    if (forced_pid) break;  // no retry when PID given
  }
  if (!g_mem.base) { wprintf(L"[-] process %ls not found after 5 min. launch the game and run this again.\n", kProcess); printf("press enter to exit."); getchar(); return 1; }

  printf("[+] attached pid=%lu base=0x%llx size=0x%zx\n",
         g_mem.pid, (unsigned long long)g_mem.base, g_mem.msize);

  Scanner sc;
  if (!sc.snapshot()) { printf("[-] snapshot failed.\n"); getchar(); return 2; }

  std::vector<std::pair<std::string, uintptr_t>> rvas;
  int hits = 0;
  for (auto& s : g_sigs) {
    uintptr_t at = sc.find(s.pat);
    if (!at) { printf("[-] %-14s  no hit\n", s.name); continue; }
    uintptr_t abs = s.inst_len ? sc.rip_rel(at, s.disp_off, s.inst_len) : at;
    uintptr_t rva = abs - g_mem.base;
    printf("[+] %-14s  sig=0x%llx  abs=0x%llx  rva=0x%llx\n",
           s.name, (unsigned long long)at, (unsigned long long)abs,
           (unsigned long long)rva);
    // dedupe by canonical name (strip _alt)
    std::string key = s.name;
    auto u = key.find("_alt"); if (u != std::string::npos) key.erase(u);
    bool already = false;
    for (auto& r : rvas) if (r.first == key) { already = true; break; }
    if (!already) { rvas.push_back({ key, rva }); ++hits; }
  }

  std::filesystem::path self;
  {
    wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH);
    self = std::filesystem::path(p).parent_path();
  }
  auto json_path = self / "offsets.json";
  auto head_path = self / "offsets_generated.h";
  write_json(json_path, rvas);
  write_header(head_path, rvas);

  printf("\n[+] wrote %ws\n",   json_path.wstring().c_str());
  printf("[+] wrote %ws\n\n", head_path.wstring().c_str());
  printf("hits: %d / %zu signatures\n", hits, sizeof(g_sigs)/sizeof(g_sigs[0]));
  printf("upload offsets.json back to the bench.\n");
  printf("\npress enter to exit."); getchar();
  return hits > 0 ? 0 : 3;
}
