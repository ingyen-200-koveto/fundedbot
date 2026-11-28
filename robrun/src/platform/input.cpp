#include "platform/input.hpp"

#include <algorithm>
#include <cmath>

namespace rr {
namespace {

struct FindWindowContext {
    DWORD pid = 0;
    HWND found = nullptr;
};

BOOL CALLBACK EnumTargetWindow(HWND hwnd, LPARAM param) {
    auto* ctx = reinterpret_cast<FindWindowContext*>(param);
    DWORD owner = 0;
    GetWindowThreadProcessId(hwnd, &owner);
    if (owner != ctx->pid) {
        return TRUE;
    }
    if (GetWindow(hwnd, GW_OWNER) != nullptr || IsWindowVisible(hwnd) == 0) {
        return TRUE;
    }
    ctx->found = hwnd;
    return FALSE;
}

void SendMouseFlags(DWORD flags, LONG dx, LONG dy) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = dx;
    input.mi.dy = dy;
    input.mi.dwFlags = flags;
    SendInput(1, &input, sizeof(INPUT));
}

}  // namespace

void Hotkeys::Poll() {
    previous_ = now_;
    for (std::size_t vk = 1; vk < kKeys; ++vk) {
        now_[vk] = (GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0;
    }
}

bool Hotkeys::Down(int vk) const {
    if (vk <= 0 || static_cast<std::size_t>(vk) >= kKeys) {
        return false;
    }
    return now_[static_cast<std::size_t>(vk)];
}

bool Hotkeys::Pressed(int vk) const {
    if (vk <= 0 || static_cast<std::size_t>(vk) >= kKeys) {
        return false;
    }
    const std::size_t i = static_cast<std::size_t>(vk);
    return now_[i] && !previous_[i];
}

bool Hotkeys::Released(int vk) const {
    if (vk <= 0 || static_cast<std::size_t>(vk) >= kKeys) {
        return false;
    }
    const std::size_t i = static_cast<std::size_t>(vk);
    return !now_[i] && previous_[i];
}

void Mouse::Move(float dx, float dy, int clamp_counts) {
    if (!std::isfinite(dx) || !std::isfinite(dy)) {
        ResetAccumulator();
        return;
    }
    accum_x_ += dx;
    accum_y_ += dy;

    float whole_x = std::trunc(accum_x_);
    float whole_y = std::trunc(accum_y_);
    accum_x_ -= whole_x;
    accum_y_ -= whole_y;

    const float limit = static_cast<float>(std::max(1, clamp_counts));
    whole_x = std::clamp(whole_x, -limit, limit);
    whole_y = std::clamp(whole_y, -limit, limit);

    const LONG ix = static_cast<LONG>(whole_x);
    const LONG iy = static_cast<LONG>(whole_y);
    if (ix == 0 && iy == 0) {
        return;
    }
    SendMouseFlags(MOUSEEVENTF_MOVE, ix, iy);
}

void Mouse::SetLeft(bool down) {
    if (down == left_down_) {
        return;
    }
    left_down_ = down;
    SendMouseFlags(down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP, 0, 0);
}

void Mouse::SetRight(bool down) {
    if (down == right_down_) {
        return;
    }
    right_down_ = down;
    SendMouseFlags(down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP, 0, 0);
}

void Mouse::ReleaseAll() {
    SetLeft(false);
    SetRight(false);
    ResetAccumulator();
}

void Mouse::ResetAccumulator() {
    accum_x_ = 0.0f;
    accum_y_ = 0.0f;
}

HWND TargetWindow(DWORD pid) {
    FindWindowContext ctx;
    ctx.pid = pid;
    EnumWindows(EnumTargetWindow, reinterpret_cast<LPARAM>(&ctx));
    return ctx.found;
}

bool TargetWindowFocused(DWORD pid) {
    const HWND fg = GetForegroundWindow();
    if (fg == nullptr || pid == 0) {
        return false;
    }
    DWORD owner = 0;
    GetWindowThreadProcessId(fg, &owner);
    return owner == pid;
}

}  // namespace rr
