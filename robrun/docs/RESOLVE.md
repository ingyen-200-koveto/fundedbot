# Resolving the offset table for RobRun

No dump was supplied, so every entry in `src/core/offsets.hpp` ships as
`Tier::Unknown` and each feature that needs it is gated off at runtime. The
module runs, draws, and reports exactly which entries are missing. Fill
`offsets.json` and the gates open one by one; nothing needs recompiling.

Get a fillable file first: run the binary, press `INSERT`, CONFIG tab,
**save offsets template**. That writes every key with `0x0`, its expected
kind, its tier, and a one-line note.

## JSON format

Every entry is six keys plus a note:

```json
{
  "build": "1.0.0-steam",
  "entity_list": "0x1A2B3C0",
  "entity_list.kind": "rva",
  "entity_list.tier": "confirmed",
  "entity_list.build": "1.0.0-steam",
  "entity_list.source": "dump 2026-11-28, Dumper-7",
  "entity_list.verified": true
}
```

`kind` is one of `rva`, `va`, `file`, `size`, `value`. `rva` is added to the
runtime image base; `va` is used as an absolute address; `file` is a
displacement from an object base. `tier` is `confirmed`, `derived` or
`unknown`. A value with no explicit `tier` loads as `derived`, which means
hypothesis, and the CONFIG table marks anything with `verified: false` as not
verified live. Promote nothing by hand that you have not watched work.

## Step 1 — identify the module

`src.misc.process` defaults to `RobRun.exe`, which is an assumption from the
title name, not a confirmed image name. Confirm it in System Informer: the
process list gives the real image name, the main module base and the image
size. If the process is 32-bit, this build refuses to attach and says so.

## Step 2 — the engine

Before hunting fields, decide which chain applies. Each of these is a
hypothesis until the module, the pattern and one struct read all agree.

| What you see in the module list or strings | Chain to try |
|---|---|
| `UE4SS`, `GameAssembly` absent, `*-Win64-Shipping.exe`, `FNamePool` | Unreal: engine version first, then GWorld -> OwningGameInstance -> LocalPlayers[0] -> PlayerController -> AcknowledgedPawn; actors via PersistentLevel -> Actors; camera via PlayerCameraManager -> CameraCachePrivate.POV |
| `GameAssembly.dll` plus `global-metadata.dat` | Unity IL2CPP: check metadata version and encryption, then Il2CppDumper or Cpp2IL; statics for singletons; `Camera.worldToCameraMatrix` and `projectionMatrix` |
| `mono-2.0-bdwgc.dll`, `Assembly-CSharp.dll` | Unity Mono: dnSpy on Assembly-CSharp.dll for names and logic |
| `client.dll` plus `engine2.dll`, `CreateInterface` | Source 2: schema system for field offsets, never hardcoded; entity system for the list |
| none of the above | generic path below |

Unreal sets `up_axis` to Z and usually row-major matrices. Unity sets
`up_axis` to Y. Both are switches in the CONFIG tab, so a wrong first guess
costs one click, not a rebuild.

## Step 3 — generic path, one field at a time

Order matters: each step gives you the anchor for the next.

1. **An entity base.** Cheat Engine, scan on your own health as a float, take
   damage, narrow. The address you land on sits inside your pawn. Pointer-scan
   from it to get a static path; the last static node is a candidate for
   `local_player` as an `rva` once you subtract the module base.
2. **`ent_position`.** Open the pawn in ReClass.NET at the base the pointer
   scan gave you. Walk until you find three contiguous floats that change as
   you move and stop as you stop. That displacement is `ent_position`, kind
   `file`.
3. **`entity_list` and `entity_stride`.** Repeat step 1 on a second actor's
   health. Two actor bases with the same class layout, held in memory a fixed
   distance apart, are an array; the difference between the two slots is
   `entity_stride`. If the slots hold pointers rather than objects, leave
   `layout.list_is_array_of_pointers` true and the stride is the pointer
   size. Pointer-scan to the array itself for `entity_list`.
4. **`entity_count`.** An `int32` sitting within a few hundred bytes of the
   array that tracks spawns. Optional: without it the walk uses
   `misc.max_entities` and stops after 64 consecutive bad reads.
5. **`view_matrix`.** x64dbg, breakpoint on the constant-buffer upload before
   the first draw of a frame, or scan for 16 floats where `m[3][3]` is near
   1.0 and the block changes only when the camera moves. Set
   `misc.matrix_layout` to whichever of the two settings puts boxes on the
   right players; one of them will be obviously correct.
6. **`local_view_angles`.** Two or three floats that change only when you turn
   and never when you move. Note the pitch sign: look up, see whether the
   value rises or falls, and set `aim.invert_pitch` to match.
7. **`ent_team`.** A small integer that differs between you and an opponent
   and matches a squadmate. Until it is known, every entity is treated as a
   target and team checks have no effect.
8. **`ent_name`.** An inline `char` array or a `char*`. Set
   `layout.name_is_pointer` for whichever it is; a wrong setting shows no
   names rather than garbage, because `ReadString` rejects non-printable
   payloads.
9. **`local_move_mode` and `noclip_mode_on`.** Watch the enum while walking,
   falling and swimming. The value it takes while swimming or flying is
   `noclip_mode_on`, kind `value`. The module saves whatever the field held
   when you enabled noclip and restores exactly that, so no "off" value is
   needed.
10. **`ent_is_loot` or `loot_class_id`.** If pickups carry a flag byte, that is
    `ent_is_loot`. Otherwise read `ent_class_id` on a pickup and put the
    observed number in `loot_class_id`, kind `value`.
11. **`ent_loot_timer`.** Hold an interact on a pickup and scan for a float
    that counts while the bar fills. That field is the whole of instant loot.
12. **`local_interact_range`.** Stand at the edge of where the prompt appears
    and scan for a float that stops matching one step further back.

## What is gated on what

| Feature | Needs |
|---|---|
| player ESP | `entity_list`, `ent_position`, `view_matrix` |
| derived head box | the above plus `misc.model_height`, or `ent_head_position` |
| health bar | `ent_health` and `ent_max_health` |
| team colours and team checks | `ent_team` and `local_player` |
| names | `ent_name` plus `layout.name_is_pointer` |
| aimbot, screen FOV | `entity_list`, `ent_position`, `view_matrix` |
| aimbot, angular FOV | `entity_list`, `ent_position`, `local_player`, `local_view_angles` |
| noclip, move-mode path | `local_player`, `local_move_mode`, `noclip_mode_on`, writable handle |
| noclip, position-fly path | `local_player`, `local_position` or `ent_position`, writable handle |
| zero gravity | `local_gravity_scale`, writable handle |
| loot ESP | `ent_is_loot` or `ent_class_id` + `loot_class_id`, plus `view_matrix` |
| instant loot | `ent_loot_timer`, writable handle |
| interact range override | `local_interact_range`, writable handle |

## Calibrating the two aim scales

Both are marked uncalibrated in the UI because they depend on the build's
sensitivity handling, not on anything derivable from a dump.

- **`pixels_per_count`** (screen FOV mode): set `smoothing` to 1, aim at a
  static target, note how far the view overshoots or undershoots, and divide.
  One pass usually lands it.
- **`counts_per_degree`** (angular mode): read `local_view_angles`, send a
  known number of counts with the mouse, read the angles again, divide the
  degree change by the counts. Redo it whenever in-game sensitivity changes.

`aim.max_counts_per_frame` exists so a wrong scale cannot whip the view across
the map while you are finding the right one. Leave it low until calibrated.

## Staleness

A dump taken against an older build is a hypothesis, whatever it says.
Entries with `verified: false` are listed as not verified live in the CONFIG
table. Every read is bounded: pointers outside user space, non-finite floats
and coordinates beyond `misc.coord_limit` are treated as failed reads, so a
stale table degrades to empty ESP rather than to garbage on screen.
