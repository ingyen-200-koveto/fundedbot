#pragma once

#include <Windows.h>
#include <d3d11.h>

#include <string>

namespace rr {

// Transparent, topmost, click-through D3D11 window with ImGui on top. Owns
// every handle and device object it creates and releases them in the one
// Destroy() path shared by failed init and normal shutdown.
class Overlay {
public:
    Overlay() = default;
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;
    ~Overlay();

    bool Create(std::string& error);
    void Destroy();

    // false means a quit message arrived.
    bool PumpMessages();

    bool BeginFrame();
    void EndFrame();

    void SetInteractive(bool interactive, HWND return_focus_to);
    bool Interactive() const { return interactive_; }

    int Width() const { return width_; }
    int Height() const { return height_; }
    HWND Handle() const { return hwnd_; }

private:
    bool CreateDevice(std::string& error);
    void DestroyDevice();
    bool CreateRenderTarget();
    void DestroyRenderTarget();
    void ApplyGeometry();

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    bool class_registered_ = false;
    bool imgui_ready_ = false;
    bool win32_backend_ = false;
    bool dx11_backend_ = false;
    bool interactive_ = false;
    bool quit_ = false;
    bool occluded_ = false;
    bool device_lost_ = false;
    UINT pending_width_ = 0;
    UINT pending_height_ = 0;
    int width_ = 0;
    int height_ = 0;

    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGISwapChain* swap_chain_ = nullptr;
    ID3D11RenderTargetView* render_target_ = nullptr;
};

}  // namespace rr
