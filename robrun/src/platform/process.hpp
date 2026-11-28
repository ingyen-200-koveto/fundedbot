#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "core/offsets.hpp"

namespace rr {

bool PlausiblePointer(std::uintptr_t p);

std::wstring Widen(const std::string& s);
std::string Narrow(const std::wstring& s);

class Process {
public:
    Process() = default;
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    ~Process();

    bool Attach(const std::string& image_name, bool writable, std::string& error);

    // In-process mode for the injected build: no handle, no WriteProcessMemory,
    // reads and writes go straight through memcpy after a VirtualQuery check.
    bool AttachSelf(bool writable, std::string& error);

    void Detach();

    bool Attached() const { return handle_ != nullptr || internal_; }
    bool Internal() const { return internal_; }
    bool Alive() const;
    bool Writable() const { return writable_; }
    DWORD Pid() const { return pid_; }
    std::uintptr_t Base() const { return base_; }
    std::size_t ImageSize() const { return image_size_; }
    const std::string& ImageName() const { return image_name_; }

    bool InImage(std::uintptr_t addr, std::size_t size) const;

    bool ReadRaw(std::uintptr_t addr, void* dst, std::size_t size) const;
    bool WriteRaw(std::uintptr_t addr, const void* src, std::size_t size) const;

    template <class T>
    bool Read(std::uintptr_t addr, T& out) const {
        return ReadRaw(addr, &out, sizeof(T));
    }

    template <class T>
    std::optional<T> ReadAs(std::uintptr_t addr) const {
        T value{};
        if (!ReadRaw(addr, &value, sizeof(T))) {
            return std::nullopt;
        }
        return value;
    }

    template <class T>
    bool Write(std::uintptr_t addr, const T& value) const {
        return WriteRaw(addr, &value, sizeof(T));
    }

    // Reads a pointer and rejects anything outside plausible user space.
    std::optional<std::uintptr_t> ReadPointer(std::uintptr_t addr) const;

    // Reads a NUL-terminated byte string and rejects non-printable payloads.
    bool ReadString(std::uintptr_t addr, std::size_t max_bytes, std::string& out) const;

    // Turns a table entry into an address. Returns 0 when the entry is unusable.
    std::uintptr_t Resolve(const Offset& o) const;

private:
    HANDLE handle_ = nullptr;
    DWORD pid_ = 0;
    std::uintptr_t base_ = 0;
    std::size_t image_size_ = 0;
    bool writable_ = false;
    bool internal_ = false;
    std::string image_name_;
};

}  // namespace rr
