#pragma once

#include <windows.h>

#include <array>
#include <cstdint>

namespace rr {

class Hotkeys {
public:
    void Poll();
    bool Down(int vk) const;
    bool Pressed(int vk) const;   // edge: went down since the previous Poll
    bool Released(int vk) const;

private:
    static constexpr std::size_t kKeys = 256;
    std::array<bool, kKeys> now_{};
    std::array<bool, kKeys> previous_{};
};

// Relative mouse motion with sub-count accumulation, so a small per-frame delta
// is not rounded away to nothing.
class Mouse {
public:
    void Move(float dx, float dy, int clamp_counts);
    void SetLeft(bool down);
    void SetRight(bool down);
    void ReleaseAll();
    void ResetAccumulator();

private:
    float accum_x_ = 0.0f;
    float accum_y_ = 0.0f;
    bool left_down_ = false;
    bool right_down_ = false;
};

bool TargetWindowFocused(DWORD pid);
HWND TargetWindow(DWORD pid);

}  // namespace rr
