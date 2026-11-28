#include <windows.h>
#include <tlhelp32.h>

#include <cstdio>
#include <cstring>
#include <cwctype>
#include <string>

// LoadLibrary injector. Chosen because it is three calls and leaves the module
// in the loader's list, which is what you want while resolving offsets: the
// module is visible in System Informer and can be reloaded. Swap to a manual
// map once the build is confirmed to walk its own module list.

namespace {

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

DWORD FindPid(const std::wstring& image_name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return 0;
    }
    DWORD found = 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (EqualsNoCase(pe.szExeFile, image_name)) {
                found = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

int Fail(const char* message) {
    std::printf("[inject] %s (error %lu)\n", message, GetLastError());
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string process_name = argc > 1 ? argv[1] : "RobRun.exe";
    const std::string dll_name = argc > 2 ? argv[2] : "robrun_int.dll";

    char full_path[MAX_PATH] = {};
    if (GetFullPathNameA(dll_name.c_str(), MAX_PATH, full_path, nullptr) == 0) {
        return Fail("could not expand the dll path");
    }
    if (GetFileAttributesA(full_path) == INVALID_FILE_ATTRIBUTES) {
        std::printf("[inject] %s does not exist\n", full_path);
        return 1;
    }

    const DWORD pid = FindPid(Widen(process_name));
    if (pid == 0) {
        std::printf("[inject] %s is not running\n", process_name.c_str());
        return 1;
    }

    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION | PROCESS_VM_WRITE |
                                     PROCESS_VM_READ | PROCESS_QUERY_INFORMATION,
                                 FALSE, pid);
    if (process == nullptr) {
        return Fail("OpenProcess failed");
    }

    const std::size_t bytes = std::strlen(full_path) + 1;
    void* remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE,
                                  PAGE_READWRITE);
    if (remote == nullptr) {
        CloseHandle(process);
        return Fail("VirtualAllocEx failed");
    }

    SIZE_T written = 0;
    if (WriteProcessMemory(process, remote, full_path, bytes, &written) == 0 || written != bytes) {
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        CloseHandle(process);
        return Fail("WriteProcessMemory failed");
    }

    HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    FARPROC loader = kernel != nullptr ? GetProcAddress(kernel, "LoadLibraryA") : nullptr;
    if (loader == nullptr) {
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        CloseHandle(process);
        return Fail("could not resolve LoadLibraryA");
    }

    // LoadLibraryA takes one pointer and returns one, so it is call-compatible
    // with a thread start routine; the cast goes via void* because the compiler
    // cannot know that.
    auto start = reinterpret_cast<LPTHREAD_START_ROUTINE>(reinterpret_cast<void*>(loader));
    HANDLE thread = CreateRemoteThread(process, nullptr, 0, start, remote, 0, nullptr);
    if (thread == nullptr) {
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        CloseHandle(process);
        return Fail("CreateRemoteThread failed");
    }

    WaitForSingleObject(thread, 10000);
    DWORD module_low = 0;
    GetExitCodeThread(thread, &module_low);
    CloseHandle(thread);
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    CloseHandle(process);

    if (module_low == 0) {
        std::printf("[inject] LoadLibraryA returned 0 inside pid %lu; check the log next to the "
                    "dll\n",
                    pid);
        return 1;
    }
    std::printf("[inject] %s loaded into %s (pid %lu)\n", full_path, process_name.c_str(), pid);
    return 0;
}
