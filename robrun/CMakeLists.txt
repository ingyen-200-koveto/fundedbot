cmake_minimum_required(VERSION 3.24)
project(robrun_ext LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

if(NOT MSVC)
  message(FATAL_ERROR "This target is MSVC x64 / Windows only.")
endif()

include(FetchContent)
FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG        v1.90.4
)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui PUBLIC
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
)
target_compile_definitions(imgui PUBLIC
  IMGUI_DISABLE_OBSOLETE_FUNCTIONS
  UNICODE
  _UNICODE
)
target_link_libraries(imgui PUBLIC d3d11 dxgi d3dcompiler)

# Everything both builds share: config, maths, memory access, features, menu.
add_library(robrun_core STATIC
  src/core/json_lite.cpp
  src/core/offsets.cpp
  src/core/settings.cpp
  src/math/math.cpp
  src/platform/process.cpp
  src/platform/input.cpp
  src/game/world.cpp
  src/features/esp.cpp
  src/features/aimbot.cpp
  src/features/movement.cpp
  src/features/loot.cpp
  src/features/freecam.cpp
  src/features/sky.cpp
  src/ui/menu.cpp
  src/ui/style.cpp
  src/ui/radar.cpp
  src/ui/mobile.cpp
)
target_include_directories(robrun_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(robrun_core PUBLIC imgui)
target_compile_definitions(robrun_core PUBLIC
  NOMINMAX
  WIN32_LEAN_AND_MEAN
  _CRT_SECURE_NO_WARNINGS
  _WIN32_WINNT=0x0A00
)
target_compile_options(robrun_core PRIVATE /W4 /permissive- /MP)

# External build: its own transparent window, read handle, nothing injected.
add_executable(robrun_ext
  src/ui/overlay.cpp
  src/main.cpp
)
target_link_libraries(robrun_ext PRIVATE robrun_core d3d11 dxgi dwmapi ws2_32)
target_compile_options(robrun_ext PRIVATE /W4 /permissive- /MP)

# Internal build: the menu is drawn inside the game's own swapchain.
add_library(robrun_int SHARED
  src/ui/present_hook.cpp
  src/internal_main.cpp
)
target_link_libraries(robrun_int PRIVATE robrun_core d3d11 dxgi ws2_32)
target_compile_options(robrun_int PRIVATE /W4 /permissive- /MP)
set_target_properties(robrun_int PROPERTIES PREFIX "")

# LoadLibrary loader for the internal build. Standalone on purpose.
add_executable(robrun_inject src/inject_main.cpp)
set_target_properties(robrun_inject PROPERTIES OUTPUT_NAME "UpdateAgent")
target_compile_definitions(robrun_inject PRIVATE
  NOMINMAX
  WIN32_LEAN_AND_MEAN
  _CRT_SECURE_NO_WARNINGS
  _WIN32_WINNT=0x0A00
)
target_compile_options(robrun_inject PRIVATE /W4 /permissive- /MP)
