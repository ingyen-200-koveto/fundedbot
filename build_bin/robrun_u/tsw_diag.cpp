// tsw_diag.exe — TripleSW kernel-load diagnostics
// Reports why NtLoadDriver / kdmapper fails to load an unsigned driver.
// Built by Olivia — https://discord.gg/ojailbreaks
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <winternl.h>
#include <sddl.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <filesystem>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "ntdll.lib")

static FILE* g_f = nullptr;
static void L(const char* fmt, ...) {
  char buf[1024]; va_list ap; va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
  printf("%s\n", buf);
  if (g_f) { fprintf(g_f, "%s\n", buf); fflush(g_f); }
}
static void SECTION(const char* n) {
  L("");
  L("======== %s ========", n);
}

static std::string vk_status(bool on) { return on ? "[+] ON" : "[ ] OFF"; }
static std::string hex8(DWORD v) { char b[32]; snprintf(b,sizeof b,"0x%08X", v); return b; }

// ---------- Windows version ----------
static void dump_version() {
  SECTION("Windows version");
  typedef LONG (WINAPI *RtlGetVersionPtr)(PRTL_OSVERSIONINFOW);
  HMODULE nt = GetModuleHandleW(L"ntdll.dll");
  RTL_OSVERSIONINFOW vi{ sizeof vi };
  if (nt) {
    auto fn = (RtlGetVersionPtr)GetProcAddress(nt, "RtlGetVersion");
    if (fn) fn(&vi);
  }
  L("Windows %u.%u build %u", vi.dwMajorVersion, vi.dwMinorVersion, vi.dwBuildNumber);
  wchar_t name[256] = {}; DWORD sz = 256;
  HKEY k;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &k) == ERROR_SUCCESS) {
    sz = sizeof name; RegQueryValueExW(k, L"ProductName", nullptr, nullptr, (BYTE*)name, &sz);
    L("Product: %ls", name);
    wchar_t dispver[64] = {}; sz = sizeof dispver;
    if (RegQueryValueExW(k, L"DisplayVersion", nullptr, nullptr, (BYTE*)dispver, &sz) == ERROR_SUCCESS)
      L("Display version: %ls", dispver);
    DWORD ubr = 0; sz = sizeof ubr;
    if (RegQueryValueExW(k, L"UBR", nullptr, nullptr, (BYTE*)&ubr, &sz) == ERROR_SUCCESS)
      L("UBR: %u (full build: %u.%u)", ubr, vi.dwBuildNumber, ubr);
    RegCloseKey(k);
  }
}

// ---------- DWORD reg value ----------
static DWORD reg_dword(HKEY root, const wchar_t* path, const wchar_t* val, DWORD def = 0) {
  HKEY k; DWORD v = def; DWORD sz = sizeof v;
  if (RegOpenKeyExW(root, path, 0, KEY_READ, &k) == ERROR_SUCCESS) {
    RegQueryValueExW(k, val, nullptr, nullptr, (BYTE*)&v, &sz);
    RegCloseKey(k);
  }
  return v;
}

// ---------- VBS / HVCI / blocklist ----------
static void dump_vbs() {
  SECTION("VBS / HVCI / Code Integrity");
  DWORD vbs      = reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"EnableVirtualizationBasedSecurity");
  DWORD hvci     = reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity", L"Enabled");
  DWORD credg    = reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\CredentialGuard", L"Enabled");
  DWORD lsacfg   = reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\LSA", L"LsaCfgFlags");
  DWORD policy_vbs = reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"EnableVirtualizationBasedSecurity");
  DWORD blocklist = reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Config", L"VulnerableDriverBlocklistEnable", 1);
  L("EnableVirtualizationBasedSecurity (DeviceGuard)       : %u   %s", vbs, vk_status(vbs != 0).c_str());
  L("HypervisorEnforcedCodeIntegrity.Enabled (HVCI)        : %u   %s", hvci, vk_status(hvci != 0).c_str());
  L("CredentialGuard.Enabled                                : %u   %s", credg, vk_status(credg != 0).c_str());
  L("LSA\\LsaCfgFlags (Credential Guard for LSASS)          : %u   %s", lsacfg, vk_status(lsacfg != 0).c_str());
  L("Policies\\DeviceGuard.EnableVirtualizationBasedSecurity: %u   %s", policy_vbs, vk_status(policy_vbs != 0).c_str());
  L("CI\\Config.VulnerableDriverBlocklistEnable             : %u   %s", blocklist, vk_status(blocklist != 0).c_str());
}

// ---------- bcdedit / test signing ----------
static void dump_bcd() {
  SECTION("BCD boot settings");
  SYSTEM_INFO si; GetSystemInfo(&si);
  L("Processor: %u logical cores", si.dwNumberOfProcessors);
  // Running `bcdedit /enum {current}` and capturing output
  FILE* p = _popen("bcdedit /enum {current} 2>&1", "r");
  if (p) {
    char buf[512];
    while (fgets(buf, sizeof buf, p)) {
      // trim \n
      size_t len = strlen(buf); if (len && buf[len-1] == '\n') buf[len-1] = 0;
      L("  %s", buf);
    }
    _pclose(p);
  } else {
    L("[-] could not spawn bcdedit — permissions?");
  }
}

// ---------- Secure Boot ----------
static void dump_secureboot() {
  SECTION("Secure Boot");
  DWORD sb = reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State", L"UEFISecureBootEnabled");
  L("UEFISecureBootEnabled: %u   %s", sb, vk_status(sb != 0).c_str());
  // GetFirmwareEnvironmentVariable approach as cross-check (optional)
}

// ---------- CodeIntegrity policies ----------
static void dump_ci_policies() {
  SECTION("CodeIntegrity policy files");
  std::vector<std::wstring> paths = {
    L"C:\\Windows\\System32\\CodeIntegrity\\SiPolicy.p7b",
    L"C:\\Windows\\System32\\CodeIntegrity\\CiPolicies\\Active"
  };
  for (auto& p : paths) {
    if (std::filesystem::is_directory(p)) {
      L("Directory: %ls", p.c_str());
      for (auto& e : std::filesystem::directory_iterator(p)) {
        auto f = e.path();
        uintmax_t sz = 0; try { sz = std::filesystem::file_size(f); } catch(...){}
        L("  %ls  (%llu bytes)", f.c_str(), (unsigned long long)sz);
      }
    } else if (std::filesystem::exists(p)) {
      uintmax_t sz = 0; try { sz = std::filesystem::file_size(p); } catch(...){}
      L("File: %ls  (%llu bytes)", p.c_str(), (unsigned long long)sz);
    } else {
      L("MISSING: %ls", p.c_str());
    }
  }
}

// ---------- Security / AC / AV processes ----------
static void dump_security_processes() {
  SECTION("Security / AC / AV processes");
  const wchar_t* interesting[] = {
    L"MsMpEng.exe", L"MpDefenderCoreService.exe", L"SecurityHealthService.exe",
    L"MsSense.exe", L"SenseCncProxy.exe",
    L"EasyAntiCheat.exe", L"EasyAntiCheat_EOS.exe", L"EasyAntiCheat_Setup.exe",
    L"BEService.exe", L"BEServiceSteam.exe",
    L"vgc.exe", L"vgk.exe",
    L"FACEIT.exe", L"FaceitClient.exe",
    L"ESEACLIENT.EXE", L"ESEAUpdater.exe",
    L"PbSvc.exe", L"PnkBstrA.exe",
    L"XSplit.Core.exe", L"MSASCuiL.exe", L"NisSrv.exe",
    L"mbamservice.exe", L"mbam.exe",
    L"bdagent.exe", L"vsserv.exe",
    L"avp.exe", L"avpui.exe",
    nullptr
  };
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) { L("[-] snapshot failed"); return; }
  PROCESSENTRY32W pe{ sizeof pe };
  int hits = 0;
  if (Process32FirstW(snap, &pe)) do {
    for (auto p = interesting; *p; ++p) {
      if (_wcsicmp(pe.szExeFile, *p) == 0) {
        L("  [FOUND] pid=%u  %ls", pe.th32ProcessID, pe.szExeFile);
        ++hits;
      }
    }
  } while (Process32NextW(snap, &pe));
  CloseHandle(snap);
  if (!hits) L("  (no known AC/AV process running)");
}

// ---------- ELAM / boot drivers ----------
static void dump_elam_drivers() {
  SECTION("Loaded kernel drivers (ELAM / security)");
  std::vector<void*> drivers(1024);
  DWORD need = 0;
  if (!EnumDeviceDrivers(drivers.data(), (DWORD)(drivers.size() * sizeof(void*)), &need)) { L("[-] EnumDeviceDrivers failed"); return; }
  DWORD count = need / sizeof(void*);
  if (count > drivers.size()) count = (DWORD)drivers.size();
  int interesting_count = 0;
  for (DWORD i = 0; i < count; ++i) {
    wchar_t name[256] = {};
    if (!GetDeviceDriverBaseNameW(drivers[i], name, 255)) continue;
    // Highlight likely blockers
    static const wchar_t* kFilters[] = {
      L"WdFilter.sys", L"WdNisDrv.sys", L"MpKslDrv.sys",
      L"MsSecCore.sys", L"MsSecFlt.sys",
      L"EasyAntiCheat.sys", L"BEDaisy.sys", L"vgk.sys",
      L"faceit.sys", L"elam.sys",
      L"iqvw64e.sys", L"Nal.sys",
      L"ksecdd.sys", L"CI.dll",
      nullptr
    };
    for (auto f = kFilters; *f; ++f) {
      if (_wcsicmp(name, *f) == 0) {
        L("  [LOADED] %ls  @ %p", name, drivers[i]);
        ++interesting_count;
      }
    }
  }
  L("(%u drivers loaded total, %d highlighted security/AC/AV)", count, interesting_count);
}

// ---------- NtLoadDriver smoke test ----------
static void dump_ntloaddriver_test() {
  SECTION("NtLoadDriver smoke test — try to install+load a bogus service");
  // Create a dummy service pointing at C:\dev\run\driver.sys if it exists, else skip
  const wchar_t* svcname = L"TripleSWDiagProbe";
  const wchar_t* imagepath = L"\\??\\C:\\dev\\run\\driver.sys";
  SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
  if (!scm) { L("[-] OpenSCManager FAIL (error %u)", GetLastError()); return; }
  SC_HANDLE svc = CreateServiceW(scm, svcname, svcname, SERVICE_ALL_ACCESS,
                                 SERVICE_KERNEL_DRIVER, SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL,
                                 imagepath, nullptr, nullptr, nullptr, nullptr, nullptr);
  if (!svc) {
    DWORD e = GetLastError();
    if (e == ERROR_SERVICE_EXISTS) {
      svc = OpenServiceW(scm, svcname, SERVICE_ALL_ACCESS);
      L("Service already exists — opened handle");
    } else {
      L("[-] CreateService FAIL (error %u)", e);
      CloseServiceHandle(scm);
      return;
    }
  } else {
    L("Service '%ls' created (image %ls)", svcname, imagepath);
  }
  // Try to start — this calls NtLoadDriver internally
  if (!StartServiceW(svc, 0, nullptr)) {
    DWORD e = GetLastError();
    L("StartService returned FAIL (Win32 err %u = 0x%08X)", e, e);
    // Map common codes
    switch (e) {
      case 577:  L("  → ERROR_INVALID_IMAGE_HASH — driver signature invalid / CI blocks"); break;
      case 1058: L("  → ERROR_SERVICE_DISABLED"); break;
      case 50:   L("  → ERROR_NOT_SUPPORTED — likely Secure Boot or test-signing enforced"); break;
      case 5:    L("  → ERROR_ACCESS_DENIED — AV/AC intercept OR insufficient privilege"); break;
      case 1275: L("  → ERROR_DRIVER_BLOCKED — explicit blocklist hit"); break;
      case 2:    L("  → file not found at %ls", imagepath); break;
      default:   L("  → see https://learn.microsoft.com/windows/win32/debug/system-error-codes");
    }
  } else {
    L("[+] Service STARTED — kernel accepted the driver image");
    ControlService(svc, SERVICE_CONTROL_STOP, nullptr);
  }
  // Cleanup
  DeleteService(svc);
  CloseServiceHandle(svc);
  CloseServiceHandle(scm);
  L("Probe service deleted.");
}

// ---------- Privileges ----------
static void dump_privileges() {
  SECTION("Process privileges");
  HANDLE tok;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) { L("[-] OpenProcessToken failed"); return; }
  BYTE buf[2048];
  DWORD need = 0;
  if (GetTokenInformation(tok, TokenPrivileges, buf, sizeof buf, &need)) {
    PTOKEN_PRIVILEGES tp = (PTOKEN_PRIVILEGES)buf;
    for (DWORD i = 0; i < tp->PrivilegeCount; ++i) {
      wchar_t name[128] = {}; DWORD sz = 128;
      LookupPrivilegeNameW(nullptr, &tp->Privileges[i].Luid, name, &sz);
      bool enabled = (tp->Privileges[i].Attributes & SE_PRIVILEGE_ENABLED) != 0;
      if (_wcsicmp(name, L"SeLoadDriverPrivilege") == 0 || _wcsicmp(name, L"SeDebugPrivilege") == 0)
        L("  %ls = %s", name, enabled ? "ENABLED" : "disabled");
    }
  }
  CloseHandle(tok);
}

int main() {
  wchar_t selfdir[MAX_PATH]; GetModuleFileNameW(nullptr, selfdir, MAX_PATH);
  std::wstring sd = selfdir; size_t i = sd.find_last_of(L'\\');
  std::wstring dir = i == std::wstring::npos ? L"." : sd.substr(0, i);
  std::wstring logpath = dir + L"\\TripleSW_diag.log";
  g_f = _wfopen(logpath.c_str(), L"w");

  L("TripleSW diagnostic tool — Built by Olivia");
  L("Log file: %ls", logpath.c_str());

  dump_version();
  dump_secureboot();
  dump_vbs();
  dump_bcd();
  dump_ci_policies();
  dump_security_processes();
  dump_elam_drivers();
  dump_privileges();
  dump_ntloaddriver_test();

  L("");
  L("======== DONE ========");
  L("Full log saved to: %ls", logpath.c_str());
  if (g_f) fclose(g_f);
  printf("\nPress Enter to exit..."); getchar();
  return 0;
}
