#include "ui/overlay.hpp"

#include <dwmapi.h>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wparam,
                                                             LPARAM lparam);

namespace rr {
namespace {

constexpr wchar_t kClassName[] = L"rr_overlay_window";
Overlay* g_overlay = nullptr;

}  // namespace

Overlay::~Overlay() { Destroy(); }

LRESULT CALLBACK Overlay::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (g_overlay != nullptr && g_overlay->imgui_ready_ &&
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
        return 1;
    }
    switch (msg) {
        case WM_SIZE:
            if (g_overlay != nullptr && wparam != SIZE_MINIMIZED) {
                g_overlay->pending_width_ = LOWORD(lparam);
                g_overlay->pending_height_ = HIWORD(lparam);
            }
            return 0;
        case WM_DISPLAYCHANGE:
            if (g_overlay != nullptr) {
                g_overlay->ApplyGeometry();
            }
            return 0;
        case WM_CLOSE:
        case WM_DESTROY:
            if (g_overlay != nullptr) {
                g_overlay->quit_ = true;
            }
            PostQuitMessage(0);
            return 0;
        case WM_NCHITTEST:
            return HTCLIENT;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

void Overlay::ApplyGeometry() {
    if (hwnd_ == nullptr) {
        return;
    }
    const int w = GetSystemMetrics(SM_CXSCREEN);
    const int h = GetSystemMetrics(SM_CYSCREEN);
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

bool Overlay::Create(std::string& error) {
    if (g_overlay != nullptr) {
        error = "an overlay already exists in this process";
        return false;
    }
    g_overlay = this;
    instance_ = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Overlay::WindowProc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = "RegisterClassExW failed: " + std::to_string(GetLastError());
        Destroy();
        return false;
    }
    class_registered_ = true;

    const int screen_w = GetSystemMetrics(SM_CXSCREEN);
    const int screen_h = GetSystemMetrics(SM_CYSCREEN);

    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE |
                                WS_EX_TOOLWINDOW,
                            kClassName, L"", WS_POPUP, 0, 0, screen_w, screen_h, nullptr, nullptr,
                            instance_, nullptr);
    if (hwnd_ == nullptr) {
        error = "CreateWindowExW failed: " + std::to_string(GetLastError());
        Destroy();
        return false;
    }

    // Per-pixel alpha through DWM: everything cleared to alpha 0 stays invisible.
    MARGINS margins{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(hwnd_, &margins);
    SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);

    width_ = screen_w;
    height_ = screen_h;

    if (!CreateDevice(error)) {
        Destroy();
        return false;
    }

    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd_);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.WindowBorderSize = 1.0f;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.07f, 0.07f, 0.08f, 0.94f);
    style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.15f, 0.15f, 0.17f, 1.0f);

    if (!ImGui_ImplWin32_Init(hwnd_)) {
        error = "ImGui_ImplWin32_Init failed";
        Destroy();
        return false;
    }
    win32_backend_ = true;
    if (!ImGui_ImplDX11_Init(device_, context_)) {
        error = "ImGui_ImplDX11_Init failed";
        Destroy();
        return false;
    }
    dx11_backend_ = true;
    imgui_ready_ = true;
    return true;
}

bool Overlay::CreateDevice(std::string& error) {
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Width = 0;
    desc.BufferDesc.Height = 0;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferDesc.RefreshRate.Numerator = 60;
    desc.BufferDesc.RefreshRate.Denominator = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd_;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
    const HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels,
        static_cast<UINT>(sizeof(levels) / sizeof(levels[0])), D3D11_SDK_VERSION, &desc,
        &swap_chain_, &device_, &chosen, &context_);
    if (FAILED(hr)) {
        error = "D3D11CreateDeviceAndSwapChain failed: 0x" + std::to_string(static_cast<unsigned long>(hr));
        return false;
    }
    if (!CreateRenderTarget()) {
        error = "render target creation failed";
        return false;
    }
    device_lost_ = false;
    return true;
}

bool Overlay::CreateRenderTarget() {
    if (swap_chain_ == nullptr || device_ == nullptr) {
        return false;
    }
    ID3D11Texture2D* back_buffer = nullptr;
    if (FAILED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&back_buffer))) || back_buffer == nullptr) {
        return false;
    }
    const HRESULT hr = device_->CreateRenderTargetView(back_buffer, nullptr, &render_target_);
    back_buffer->Release();
    return SUCCEEDED(hr) && render_target_ != nullptr;
}

void Overlay::DestroyRenderTarget() {
    if (render_target_ != nullptr) {
        render_target_->Release();
        render_target_ = nullptr;
    }
}

void Overlay::DestroyDevice() {
    DestroyRenderTarget();
    if (swap_chain_ != nullptr) {
        swap_chain_->Release();
        swap_chain_ = nullptr;
    }
    if (context_ != nullptr) {
        context_->Release();
        context_ = nullptr;
    }
    if (device_ != nullptr) {
        device_->Release();
        device_ = nullptr;
    }
}

void Overlay::Destroy() {
    if (dx11_backend_) {
        ImGui_ImplDX11_Shutdown();
        dx11_backend_ = false;
    }
    if (win32_backend_) {
        ImGui_ImplWin32_Shutdown();
        win32_backend_ = false;
    }
    if (imgui_ready_ || ImGui::GetCurrentContext() != nullptr) {
        ImGui::DestroyContext();
        imgui_ready_ = false;
    }
    DestroyDevice();
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (class_registered_) {
        UnregisterClassW(kClassName, instance_);
        class_registered_ = false;
    }
    if (g_overlay == this) {
        g_overlay = nullptr;
    }
}

bool Overlay::PumpMessages() {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (msg.message == WM_QUIT) {
            quit_ = true;
        }
    }
    return !quit_;
}

void Overlay::SetInteractive(bool interactive, HWND return_focus_to) {
    if (hwnd_ == nullptr || interactive == interactive_) {
        return;
    }
    interactive_ = interactive;
    LONG_PTR style = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    if (interactive) {
        style &= ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
        style &= ~static_cast<LONG_PTR>(WS_EX_NOACTIVATE);
        SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, style);
        SetForegroundWindow(hwnd_);
        SetActiveWindow(hwnd_);
    } else {
        style |= static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
        style |= static_cast<LONG_PTR>(WS_EX_NOACTIVATE);
        SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, style);
        if (return_focus_to != nullptr && IsWindow(return_focus_to)) {
            SetForegroundWindow(return_focus_to);
        }
    }
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

bool Overlay::BeginFrame() {
    if (device_ == nullptr || swap_chain_ == nullptr) {
        return false;
    }
    if (device_lost_) {
        DestroyDevice();
        std::string error;
        if (!CreateDevice(error)) {
            return false;
        }
        ImGui_ImplDX11_InvalidateDeviceObjects();
        ImGui_ImplDX11_CreateDeviceObjects();
    }
    if (pending_width_ != 0 && pending_height_ != 0) {
        DestroyRenderTarget();
        swap_chain_->ResizeBuffers(0, pending_width_, pending_height_, DXGI_FORMAT_UNKNOWN, 0);
        width_ = static_cast<int>(pending_width_);
        height_ = static_cast<int>(pending_height_);
        pending_width_ = 0;
        pending_height_ = 0;
        if (!CreateRenderTarget()) {
            return false;
        }
    }
    if (render_target_ == nullptr && !CreateRenderTarget()) {
        return false;
    }
    if (occluded_) {
        // Nothing is visible, so skip the frame but keep pumping messages.
        if (swap_chain_->Present(0, DXGI_PRESENT_TEST) == S_OK) {
            occluded_ = false;
        } else {
            Sleep(10);
            return false;
        }
    }
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    return true;
}

void Overlay::EndFrame() {
    ImGui::Render();
    const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    context_->OMSetRenderTargets(1, &render_target_, nullptr);
    context_->ClearRenderTargetView(render_target_, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    const HRESULT hr = swap_chain_->Present(1, 0);
    occluded_ = hr == static_cast<HRESULT>(DXGI_STATUS_OCCLUDED);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        device_lost_ = true;
    }
}

}  // namespace rr
