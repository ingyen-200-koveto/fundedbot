#!/usr/bin/env bash
# Cross-builds the three Windows x64 binaries on Linux with mingw-w64.
# On Windows with Visual Studio use CMakeLists.txt instead; both produce the
# same three targets from the same sources.
#
#   ./build_mingw.sh [path-to-imgui]
#
# Needs: mingw-w64 (x86_64-w64-mingw32-g++) and a Dear ImGui checkout at
# v1.90.4. With no argument the script clones ImGui into ./third_party.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
IMGUI="${1:-$ROOT/third_party/imgui}"
OUT="$ROOT/build-mingw"
OBJ="$OUT/obj"
CXX=x86_64-w64-mingw32-g++

if [ ! -f "$IMGUI/imgui.cpp" ]; then
  echo "cloning Dear ImGui v1.90.4 into $IMGUI"
  mkdir -p "$(dirname "$IMGUI")"
  git clone --depth 1 --branch v1.90.4 https://github.com/ocornut/imgui.git "$IMGUI"
fi

mkdir -p "$OBJ"

FLAGS=(
  -std=c++20 -O2 -DNDEBUG
  -D_WIN32_WINNT=0x0A00 -DWIN32_LEAN_AND_MEAN -DNOMINMAX
  -DUNICODE -D_UNICODE -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS
  -I"$ROOT/src" -I"$IMGUI" -I"$IMGUI/backends"
)
WARN=(-Wall -Wextra)
LINK=(-static -static-libgcc -static-libstdc++)
LIBS=(-ld3d11 -ldxgi -ld3dcompiler -ldwmapi -lgdi32 -luser32 -lole32 -loleaut32 -luuid -lws2_32)

IMGUI_UNITS=(imgui imgui_draw imgui_tables imgui_widgets)
IMGUI_BACKENDS=(imgui_impl_win32 imgui_impl_dx11)
SHARED=(core/json_lite core/offsets core/settings math/math platform/process platform/input
        game/world features/esp features/aimbot features/movement features/loot
        features/freecam features/sky ui/menu ui/style ui/radar ui/mobile)

for unit in "${IMGUI_UNITS[@]}"; do
  echo "cc $unit"
  "$CXX" "${FLAGS[@]}" -c "$IMGUI/$unit.cpp" -o "$OBJ/$unit.o"
done
for unit in "${IMGUI_BACKENDS[@]}"; do
  echo "cc $unit"
  "$CXX" "${FLAGS[@]}" -c "$IMGUI/backends/$unit.cpp" -o "$OBJ/$unit.o"
done
for unit in "${SHARED[@]}" ui/overlay main ui/present_hook internal_main inject_main; do
  echo "cc $unit"
  "$CXX" "${FLAGS[@]}" "${WARN[@]}" -c "$ROOT/src/$unit.cpp" -o "$OBJ/$(basename "$unit").o"
done

IMGUI_OBJ=()
for unit in "${IMGUI_UNITS[@]}" "${IMGUI_BACKENDS[@]}"; do
  IMGUI_OBJ+=("$OBJ/$unit.o")
done
SHARED_OBJ=()
for unit in "${SHARED[@]}"; do
  SHARED_OBJ+=("$OBJ/$(basename "$unit").o")
done

echo "link robrun_ext.exe"
"$CXX" -o "$OUT/robrun_ext.exe" "${SHARED_OBJ[@]}" "$OBJ/overlay.o" "$OBJ/main.o" \
  "${IMGUI_OBJ[@]}" "${LINK[@]}" "${LIBS[@]}"

echo "link robrun_int.dll"
"$CXX" -shared -o "$OUT/robrun_int.dll" "${SHARED_OBJ[@]}" "$OBJ/present_hook.o" \
  "$OBJ/internal_main.o" "${IMGUI_OBJ[@]}" "${LINK[@]}" "${LIBS[@]}" \
  -Wl,--out-implib,"$OUT/librobrun_int.a"

echo "link UpdateAgent.exe"
"$CXX" -o "$OUT/UpdateAgent.exe" "$OBJ/inject_main.o" "${LINK[@]}" -luser32

ls -la "$OUT"/*.exe "$OUT"/*.dll
