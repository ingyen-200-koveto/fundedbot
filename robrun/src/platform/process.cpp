#include "platform/process.hpp"

#include <tlhelp32.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cwctype>
#include <vector>

namespace rr {
namespace {

// Canonical x64 user-mode range. Anything outside it is a failed read, not data.
constexpr std::uintptr_t kUserMin = 0x0000000000010000ull;
constexpr std::uintptr_t kUserMax = 0x00007FFFFFFEFFFFull;

bool EqualsNoCase(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (towlower(a[i]) != towlower(b[i])) {
            return false;
        }
    }
    return true;
}

// True when [addr, addr + size) sits in one committed region this process may
// touch. Used only by the in-process path, where there is no kernel check.
bool RegionAllows(std::uintptr_t addr, std::size_t size, bool for_write,
                  MEMORY_BASIC_INFORMATION& mbi) {
    if (VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) != sizeof(mbi)) {
        return false;
    }
    if (mbi.State != MEM_COMMIT) {
        return false;
    }
    if ((mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
        return false;
    }
    const std::uintptr_t region = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
    if (addr < region || size > mbi.RegionSize - (addr - region)) {
        return false;
    }
    if (!for_write) {
        constexpr DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                                    PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                                    PAGE_EXECUTE_WRITECOPY;
        return (mbi.Protect & kReadable) != 0;
    }
    return true;
}

}  // namespace

bool PlausiblePointer(std::uintptr_t p) { return p >= kUserMin && p <= kUserMax; }

std::wstring Widen(const std::string& s) {
    if (s.empty()) {
        return {};
    }
    const int needed =
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

std::string Narrow(const std::wstring& s) {
    if (s.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), needed,
                        nullptr, nullptr);
    return out;
}

Process::~Process() { Detach(); }

void Process::Detach() {
    if (handle_ != nullptr) {
        CloseHandle(handle_);
        handle_ = nullptr;
    }
    pid_ = 0;
    base_ = 0;
    image_size_ = 0;
    writable_ = false;
    internal_ = false;
    image_name_.clear();
}

bool Process::Attach(const std::string& image_name, bool writable, std::string& error) {
    Detach();
    if (image_name.empty()) {
        error = "no process name configured";
        return false;
    }
    const std::wstring wanted = Widen(image_name);

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        error = "CreateToolhelp32Snapshot(process) failed: " + std::to_string(GetLastError());
        return false;
    }
    DWORD found = 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (EqualsNoCase(pe.szExeFile, wanted)) {
                found = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);

    if (found == 0) {
        error = image_name + " is not running";
        return false;
    }

    // Read-only by default. The access mask is the whole footprint of this tool.
    // external handle only, no injection -- VM_WRITE is the first thing any
    // anti-cheat on this build will flag, so leave misc.writable off while probing.
    DWORD access = PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ;
    if (writable) {
        access |= PROCESS_VM_WRITE | PROCESS_VM_OPERATION;
    }
    HANDLE handle = OpenProcess(access, FALSE, found);
    if (handle == nullptr) {
        error = "OpenProcess failed: " + std::to_string(GetLastError());
        return false;
    }

    BOOL wow64 = FALSE;
    if (IsWow64Process(handle, &wow64) && wow64) {
        CloseHandle(handle);
        error = image_name + " is a 32-bit process; this build is x64 only";
        return false;
    }

    HANDLE msnap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, found);
    if (msnap == INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
        error = "CreateToolhelp32Snapshot(module) failed: " + std::to_string(GetLastError());
        return false;
    }
    std::uintptr_t base = 0;
    std::size_t size = 0;
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    if (Module32FirstW(msnap, &me)) {
        do {
            if (EqualsNoCase(me.szModule, wanted)) {
                base = reinterpret_cast<std::uintptr_t>(me.modBaseAddr);
                size = me.modBaseSize;
                break;
            }
        } while (Module32NextW(msnap, &me));
    }
    CloseHandle(msnap);

    if (base == 0 || size == 0) {
        CloseHandle(handle);
        error = "main module of " + image_name + " not found in the module list";
        return false;
    }

    handle_ = handle;
    pid_ = found;
    base_ = base;
    image_size_ = size;
    writable_ = writable;
    image_name_ = image_name;
    return true;
}

bool Process::AttachSelf(bool writable, std::string& error) {
    Detach();
    HMODULE module = GetModuleHandleW(nullptr);
    if (module == nullptr) {
        error = "GetModuleHandleW(nullptr) failed: " + std::to_string(GetLastError());
        return false;
    }
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        error = "main module has no DOS signature";
        return false;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        error = "main module has no NT signature";
        return false;
    }
    if (nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) {
        error = "main module is not x64";
        return false;
    }

    wchar_t path[MAX_PATH] = {};
    std::string name = "unknown";
    if (GetModuleFileNameW(module, path, MAX_PATH) != 0) {
        const std::wstring full(path);
        const std::size_t slash = full.find_last_of(L"\\/");
        name = Narrow(slash == std::wstring::npos ? full : full.substr(slash + 1));
    }

    base_ = base;
    image_size_ = nt->OptionalHeader.SizeOfImage;
    pid_ = GetCurrentProcessId();
    writable_ = writable;
    internal_ = true;
    image_name_ = name;
    return true;
}

bool Process::Alive() const {
    if (internal_) {
        return true;
    }
    if (handle_ == nullptr) {
        return false;
    }
    DWORD code = 0;
    if (GetExitCodeProcess(handle_, &code) == 0) {
        return false;
    }
    return code == STILL_ACTIVE;
}

bool Process::InImage(std::uintptr_t addr, std::size_t size) const {
    if (base_ == 0 || image_size_ == 0 || size == 0) {
        return false;
    }
    if (addr < base_) {
        return false;
    }
    const std::uintptr_t end = base_ + image_size_;
    if (addr > end || size > end - addr) {
        return false;
    }
    return true;
}

bool Process::ReadRaw(std::uintptr_t addr, void* dst, std::size_t size) const {
    if (dst == nullptr || size == 0) {
        return false;
    }
    if (!PlausiblePointer(addr) || !PlausiblePointer(addr + size - 1)) {
        return false;
    }
    if (internal_) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!RegionAllows(addr, size, false, mbi)) {
            return false;
        }
        std::memcpy(dst, reinterpret_cast<const void*>(addr), size);
        return true;
    }
    if (handle_ == nullptr) {
        return false;
    }
    SIZE_T moved = 0;
    if (ReadProcessMemory(handle_, reinterpret_cast<LPCVOID>(addr), dst, size, &moved) == 0) {
        return false;
    }
    return moved == size;  // a partial read is a failure, never a zero
}

bool Process::WriteRaw(std::uintptr_t addr, const void* src, std::size_t size) const {
    if (!writable_ || src == nullptr || size == 0) {
        return false;
    }
    if (!PlausiblePointer(addr) || !PlausiblePointer(addr + size - 1)) {
        return false;
    }
    if (internal_) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!RegionAllows(addr, size, true, mbi)) {
            return false;
        }
        constexpr DWORD kWritable = PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE |
                                    PAGE_EXECUTE_WRITECOPY;
        DWORD previous = 0;
        const bool needs_unprotect = (mbi.Protect & kWritable) == 0;
        if (needs_unprotect &&
            VirtualProtect(reinterpret_cast<LPVOID>(addr), size, PAGE_READWRITE, &previous) == 0) {
            return false;
        }
        std::memcpy(reinterpret_cast<void*>(addr), src, size);
        if (needs_unprotect) {
            VirtualProtect(reinterpret_cast<LPVOID>(addr), size, previous, &previous);
        }
        return true;
    }
    if (handle_ == nullptr) {
        return false;
    }
    SIZE_T moved = 0;
    if (WriteProcessMemory(handle_, reinterpret_cast<LPVOID>(addr), src, size, &moved) == 0) {
        return false;
    }
    return moved == size;
}

std::optional<std::uintptr_t> Process::ReadPointer(std::uintptr_t addr) const {
    std::uintptr_t value = 0;
    if (!ReadRaw(addr, &value, sizeof(value))) {
        return std::nullopt;
    }
    if (!PlausiblePointer(value)) {
        return std::nullopt;
    }
    return value;
}

bool Process::ReadString(std::uintptr_t addr, std::size_t max_bytes, std::string& out) const {
    out.clear();
    if (max_bytes == 0 || max_bytes > 512) {
        max_bytes = 64;
    }
    std::vector<char> buffer(max_bytes + 1, '\0');
    if (!ReadRaw(addr, buffer.data(), max_bytes)) {
        return false;
    }
    buffer[max_bytes] = '\0';
    for (std::size_t i = 0; i < max_bytes; ++i) {
        const char c = buffer[i];
        if (c == '\0') {
            break;
        }
        const unsigned char uc = static_cast<unsigned char>(c);
        if (uc < 0x20 || uc > 0x7E) {
            out.clear();
            return false;  // not a printable name, so not the field we wanted
        }
        out.push_back(c);
    }
    return !out.empty();
}

std::uintptr_t Process::Resolve(const Offset& o) const {
    if (!o.known()) {
        return 0;
    }
    switch (o.kind) {
        case AddrKind::Rva: {
            if (base_ == 0 || o.value == 0 || o.value >= image_size_) {
                return 0;
            }
            return base_ + static_cast<std::uintptr_t>(o.value);
        }
        case AddrKind::RuntimeVa: {
            const std::uintptr_t addr = static_cast<std::uintptr_t>(o.value);
            return PlausiblePointer(addr) ? addr : 0;
        }
        case AddrKind::FileOffset:
        case AddrKind::Size:
        case AddrKind::Value:
        case AddrKind::Unknown:
        default:
            return 0;  // relative fields and raw values are not addresses
    }
}

}  // namespace rr
