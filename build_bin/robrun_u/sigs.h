// kittyhook.vip Rob Run — IL2CPP scan sigs. Match on game binary only.
#pragma once
#include <cstdint>

namespace sig {

struct Pat { const char* pattern; int disp_off; int inst_len; const char* name; };

// Game::TypeInfo singleton — RIP-relative mov rcx, [rip+disp]
inline constexpr Pat Game_TypeInfo[] = {
  { "48 8B 0D ? ? ? ? 48 8B 5D 20 E8 ? ? ? ? 45 33 C9 4C 8B C3 48 8B D6 48 8B C8 48 8B F8 E8", 3, 7, "Game_TypeInfo_v1" },
  { "48 8B 0D ? ? ? ? 48 8B 5D 20 E8",                                                             3, 7, "Game_TypeInfo_v2" },
  { "48 8B 0D ? ? ? ? 48 8B 5D 20",                                                                3, 7, "Game_TypeInfo_v3" },
  { "48 8B 0D ? ? ? ? 48 8B 5D ? E8 ? ? ? ? 45 33 C9",                                             3, 7, "Game_TypeInfo_v4" },
  { "48 8B 0D ? ? ? ? 48 8B ? 20 E8 ? ? ? ? 45 33 C9 4C 8B C3",                                    3, 7, "Game_TypeInfo_v5" },
  { "48 8B 0D ? ? ? ? 45 33 C9 4C 8B C3 48 8B D6 48 8B C8 48 8B F8",                               3, 7, "Game_TypeInfo_v6" },
};

// BattleModel::TypeInfo singleton
inline constexpr const char* BattleModel_TypeInfo = "48 8B 0D ? ? ? ? 48 8B F8 49 8B 5D 10 E8 ? ? ? ? 48 8B 8D 68 02 00 00 4C 8B F8";

} // namespace sig
