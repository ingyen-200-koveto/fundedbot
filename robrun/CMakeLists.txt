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

add_executable(robrun_ext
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
  src/ui/overlay.cpp
  src/ui/menu.cpp
  src/main.cpp
)

target_include_directories(robrun_ext PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(robrun_ext PRIVATE imgui d3d11 dxgi dwmapi)
target_compile_definitions(robrun_ext PRIVATE
  NOMINMAX
  WIN32_LEAN_AND_MEAN
  _CRT_SECURE_NO_WARNINGS
)
target_compile_options(robrun_ext PRIVATE /W4 /permissive- /MP)
