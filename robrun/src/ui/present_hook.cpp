#include "ui/present_hook.hpp"

#include <atomic>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wparam,
                                                             LPARAM lparam);

namespace rr {
namespace {

using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using ResizeBuffersFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT,
                                                    DXGI_FORMAT, UINT);

constexpr std::size_t kPresentSlot = 8;
constexpr std::size_t kResizeBuffersSlot = 13;
constexpr wchar_t kProbeClassName[] = L"rr_probe_window";

FrameCallback g_on_frame = nullptr;

void** g_vtable = nullptr;
PresentFn g_original_present = nullptr;
ResizeBuffersFn g_original_resize = nullptr;
WNDPROC g_original_wndproc = nullptr;

ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;
ID3D11RenderTargetView* g_render_target = nullptr;
HWND g_window = nullptr;

bool g_imgui_ready = false;
bool g_backends_ready = false;
bool g_frame_failed = false;

std::atomic<bool> g_menu_open{true};
std::atomic<bool> g_unload_requested{false};
std::atomic<bool> g_teardown_done{false};
std::atomic<int> g_in_hook{0};

bool PatchSlot(std::size_t slot, void* replacement, void** previous) {
    if (g_vtable == nullptr) {
        return false;
    }
    void** entry = &g_vtable[slot];
    DWORD old_protect = 0;
    if (VirtualProtect(entry, sizeof(void*), PAGE_READWRITE, &old_protect) == 0) {
        return false;
    }
    if (previous != nullptr) {
        *previous = *entry;
    }
    *entry = replacement;
    DWORD ignored = 0;
    VirtualProtect(entry, sizeof(void*), old_protect, &ignored);
    return true;
}

bool MenuSwallows(UINT msg) {
    switch (msg) {
        case WM_MOUSEMOVE:
        case WM_NCMOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
        case WM_MBUTTONDBLCLK:
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
        case WM_KEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYDOWN:
        case WM_SYSKEYUP:
        case WM_CHAR:
        case WM_SETCURSOR:
        case WM_INPUT:
            return true;
        default:
            return false;
    }
}

LRESULT CALLBACK HookedWndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (g_imgui_ready && g_menu_open.load(std::memory_order_acquire)) {
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam);
        if (MenuSwallows(msg)) {
            return msg == WM_SETCURSOR ? TRUE : 0;
        }
    }
    if (g_original_wndproc != nullptr) {
        return CallWindowProcW(g_original_wndproc, hwnd, msg, wparam, lparam);
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

void ReleaseRenderTarget() {
    if (g_render_target != nullptr) {
        g_render_target->Release();
        g_render_target = nullptr;
    }
}

bool CreateRenderTarget(IDXGISwapChain* swap_chain) {
    ReleaseRenderTarget();
    if (swap_chain == nullptr || g_device == nullptr) {
        return false;
    }
    ID3D11Texture2D* back_buffer = nullptr;
    if (FAILED(swap_chain->GetBuffer(0, IID_PPV_ARGS(&back_buffer))) || back_buffer == nullptr) {
        return false;
    }
    const HRESULT hr = g_device->CreateRenderTargetView(back_buffer, nullptr, &g_render_target);
    back_buffer->Release();
    return SUCCEEDED(hr) && g_render_target != nullptr;
}

bool InitialiseFromSwapChain(IDXGISwapChain* swap_chain) {
    if (g_backends_ready) {
        return true;
    }
    if (FAILED(swap_chain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_device))) ||
        g_device == nullptr) {
        return false;
    }
    g_device->GetImmediateContext(&g_context);
    if (g_context == nullptr) {
        return false;
    }

    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(swap_chain->GetDesc(&desc)) || desc.OutputWindow == nullptr) {
        return false;
    }
    g_window = desc.OutputWindow;

    if (!CreateRenderTarget(swap_chain)) {
        return false;
    }

    if (!g_imgui_ready) {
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
        g_imgui_ready = true;
    }

    if (!ImGui_ImplWin32_Init(g_window)) {
        return false;
    }
    if (!ImGui_ImplDX11_Init(g_device, g_context)) {
        ImGui_ImplWin32_Shutdown();
        return false;
    }

    g_original_wndproc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&HookedWndProc)));

    g_backends_ready = true;
    return true;
}

void Teardown() {
    // Runs on the render thread, where every object below was created.
    if (g_window != nullptr && g_original_wndproc != nullptr) {
        SetWindowLongPtrW(g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_original_wndproc));
        g_original_wndproc = nullptr;
    }
    if (g_vtable != nullptr) {
        if (g_original_present != nullptr) {
            PatchSlot(kPresentSlot, reinterpret_cast<void*>(g_original_present), nullptr);
        }
        if (g_original_resize != nullptr) {
            PatchSlot(kResizeBuffersSlot, reinterpret_cast<void*>(g_original_resize), nullptr);
        }
    }
    if (g_backends_ready) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        g_backends_ready = false;
    }
    if (g_imgui_ready) {
        ImGui::DestroyContext();
        g_imgui_ready = false;
    }
    ReleaseRenderTarget();
    if (g_context != nullptr) {
        g_context->Release();
        g_context = nullptr;
    }
    if (g_device != nullptr) {
        g_device->Release();
        g_device = nullptr;
    }
    g_window = nullptr;
    g_teardown_done.store(true, std::memory_order_release);
}

HRESULT STDMETHODCALLTYPE HookedResizeBuffers(IDXGISwapChain* swap_chain, UINT buffer_count,
                                              UINT width, UINT height, DXGI_FORMAT format,
                                              UINT flags) {
    g_in_hook.fetch_add(1, std::memory_order_acq_rel);
    ReleaseRenderTarget();
    const HRESULT hr = g_original_resize(swap_chain, buffer_count, width, height, format, flags);
    if (SUCCEEDED(hr) && g_backends_ready) {
        CreateRenderTarget(swap_chain);
    }
    g_in_hook.fetch_sub(1, std::memory_order_acq_rel);
    return hr;
}

HRESULT STDMETHODCALLTYPE HookedPresent(IDXGISwapChain* swap_chain, UINT sync_interval,
                                        UINT flags) {
    g_in_hook.fetch_add(1, std::memory_order_acq_rel);

    if (g_unload_requested.load(std::memory_order_acquire) &&
        !g_teardown_done.load(std::memory_order_acquire)) {
        PresentFn original = g_original_present;
        Teardown();
        const HRESULT hr = original(swap_chain, sync_interval, flags);
        g_in_hook.fetch_sub(1, std::memory_order_acq_rel);
        return hr;
    }

    if (!g_frame_failed && !g_teardown_done.load(std::memory_order_acquire)) {
        if (!InitialiseFromSwapChain(swap_chain)) {
            g_frame_failed = true;  // one failed init disables drawing, not the game
        } else if (g_render_target == nullptr) {
            CreateRenderTarget(swap_chain);
        }
    }

    if (!g_frame_failed && g_backends_ready && g_render_target != nullptr) {
        DXGI_SWAP_CHAIN_DESC desc{};
        int width = 0;
        int height = 0;
        if (SUCCEEDED(swap_chain->GetDesc(&desc))) {
            width = static_cast<int>(desc.BufferDesc.Width);
            height = static_cast<int>(desc.BufferDesc.Height);
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ImGui::GetIO().MouseDrawCursor = g_menu_open.load(std::memory_order_acquire);

        if (g_on_frame != nullptr) {
            g_on_frame(g_window, width, height);
        }

        ImGui::Render();

        // The game owns the pipeline: take its render targets, draw, put them back.
        ID3D11RenderTargetView* previous_rtv = nullptr;
        ID3D11DepthStencilView* previous_dsv = nullptr;
        g_context->OMGetRenderTargets(1, &previous_rtv, &previous_dsv);
        g_context->OMSetRenderTargets(1, &g_render_target, nullptr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_context->OMSetRenderTargets(1, &previous_rtv, previous_dsv);
        if (previous_rtv != nullptr) {
            previous_rtv->Release();
        }
        if (previous_dsv != nullptr) {
            previous_dsv->Release();
        }
    }

    const HRESULT hr = g_original_present(swap_chain, sync_interval, flags);
    g_in_hook.fetch_sub(1, std::memory_order_acq_rel);
    return hr;
}

// Builds a throwaway device and swapchain purely to read the shared vtable.
bool CaptureVTable(void**& out_vtable, std::string& error) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kProbeClassName;
    const bool registered = RegisterClassExW(&wc) != 0;
    if (!registered && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = "probe RegisterClassExW failed: " + std::to_string(GetLastError());
        return false;
    }

    HWND probe = CreateWindowExW(0, kProbeClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 2, 2, nullptr,
                                 nullptr, wc.hInstance, nullptr);
    if (probe == nullptr) {
        error = "probe CreateWindowExW failed: " + std::to_string(GetLastError());
        UnregisterClassW(kProbeClassName, wc.hInstance);
        return false;
    }

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 1;
    desc.BufferDesc.Width = 2;
    desc.BufferDesc.Height = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferDesc.RefreshRate.Numerator = 60;
    desc.BufferDesc.RefreshRate.Denominator = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = probe;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    IDXGISwapChain* swap_chain = nullptr;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
    const HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels,
        static_cast<UINT>(sizeof(levels) / sizeof(levels[0])), D3D11_SDK_VERSION, &desc,
        &swap_chain, &device, &chosen, &context);

    bool ok = false;
    if (SUCCEEDED(hr) && swap_chain != nullptr) {
        out_vtable = *reinterpret_cast<void***>(swap_chain);
        ok = out_vtable != nullptr;
        if (!ok) {
            error = "probe swapchain had no vtable pointer";
        }
    } else {
        error = "probe D3D11CreateDeviceAndSwapChain failed: 0x" +
                std::to_string(static_cast<unsigned long>(hr));
    }

    if (swap_chain != nullptr) {
        swap_chain->Release();
    }
    if (context != nullptr) {
        context->Release();
    }
    if (device != nullptr) {
        device->Release();
    }
    DestroyWindow(probe);
    UnregisterClassW(kProbeClassName, wc.hInstance);
    return ok;
}

}  // namespace

bool InstallPresentHook(FrameCallback on_frame, std::string& error) {
    if (g_vtable != nullptr) {
        error = "present hook is already installed";
        return false;
    }
    void** vtable = nullptr;
    if (!CaptureVTable(vtable, error)) {
        return false;
    }

    g_on_frame = on_frame;
    g_vtable = vtable;

    // Originals saved first; the hook is only published once both slots took.
    void* previous_present = nullptr;
    if (!PatchSlot(kPresentSlot, reinterpret_cast<void*>(&HookedPresent), &previous_present)) {
        error = "VirtualProtect on the Present slot failed: " + std::to_string(GetLastError());
        g_vtable = nullptr;
        g_on_frame = nullptr;
        return false;
    }
    void* previous_resize = nullptr;
    if (!PatchSlot(kResizeBuffersSlot, reinterpret_cast<void*>(&HookedResizeBuffers),
                   &previous_resize)) {
        PatchSlot(kPresentSlot, previous_present, nullptr);  // roll back the first slot
        error = "VirtualProtect on the ResizeBuffers slot failed: " +
                std::to_string(GetLastError());
        g_vtable = nullptr;
        g_on_frame = nullptr;
        return false;
    }

    g_original_present = reinterpret_cast<PresentFn>(previous_present);
    g_original_resize = reinterpret_cast<ResizeBuffersFn>(previous_resize);
    return true;
}

void RequestHookUnload() { g_unload_requested.store(true, std::memory_order_release); }

bool HookTeardownComplete() { return g_teardown_done.load(std::memory_order_acquire); }

bool HookQuiescent() { return g_in_hook.load(std::memory_order_acquire) == 0; }

void SetMenuOpen(bool open) { g_menu_open.store(open, std::memory_order_release); }

bool MenuOpen() { return g_menu_open.load(std::memory_order_acquire); }

}  // namespace rr
