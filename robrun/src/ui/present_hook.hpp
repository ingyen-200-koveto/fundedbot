#pragma once

#include <windows.h>
#include <d3d11.h>

#include <string>

namespace rr {

// Called once per presented frame, on the game's own render thread, between
// ImGui::NewFrame and ImGui::Render. Everything the overlay draws goes here.
using FrameCallback = void (*)(HWND hwnd, int width, int height);

// Vtable hook on IDXGISwapChain. Every DXGI swapchain in a process shares the
// COM vtable that lives in dxgi.dll, so the entries read off a throwaway
// swapchain are the same entries the game calls: no pattern scan, no signature
// and not one build-dependent offset is needed to get the menu on screen.
//
// Slot 8 is Present, slot 13 is ResizeBuffers, counted from IUnknown through
// IDXGIObject and IDXGIDeviceSubObject. Those two indices are fixed by the COM
// interface definition, not by the game build.
bool InstallPresentHook(FrameCallback on_frame, std::string& error);

// Asks the hook to take itself apart on the next presented frame.
void RequestHookUnload();

// True once the teardown has run: vtable entries restored, window procedure
// restored, ImGui and the render target released.
bool HookTeardownComplete();

// True when no thread is inside the hook body any more. Both this and
// HookTeardownComplete must hold before the module may be unmapped.
bool HookQuiescent();

void SetMenuOpen(bool open);
bool MenuOpen();

}  // namespace rr
