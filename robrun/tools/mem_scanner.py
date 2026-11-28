#!/usr/bin/env python3
"""Minimal, scriptable process-memory scanner for Windows.

A text-driven substitute for Cheat Engine's value/pointer scan, built so it
can be run step by step and read back as plain text (no GUI needed). It is a
one-off development tool used to find RobRun's memory offsets; it ships
nowhere near the actual overlay/cheat binaries and end users never need it.

Pure standard library (ctypes), no pip install required -- only a Windows
Python 3 interpreter. State is kept between invocations in a small JSON file
(scan_state.json by default) so each command below is a separate, short-lived
process.

Usage:
  python mem_scanner.py modules --process RobRun.exe
  python mem_scanner.py scan    --process RobRun.exe --type int32 --value 100
  python mem_scanner.py rescan  --changed
  python mem_scanner.py rescan  --value 95
  python mem_scanner.py list    [--limit 20]
  python mem_scanner.py read    --addr 0x7ff6a1b2c340 --type float
  python mem_scanner.py write   --addr 0x7ff6a1b2c340 --type int32 --value 9999
  python mem_scanner.py ptrscan --addr 0x7ff6a1b2c340 --module RobRun.exe --max-offset 0x3000
  python mem_scanner.py reset

Run from an elevated (Administrator) prompt if the target runs elevated --
otherwise OpenProcess fails with access denied.
"""

import argparse
import ctypes
import json
import os
import struct
import sys

if os.name != "nt":
    sys.exit("mem_scanner.py only runs on Windows (it calls ReadProcessMemory).")

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

# ---- Win32 constants --------------------------------------------------------

TH32CS_SNAPPROCESS = 0x00000002
TH32CS_SNAPMODULE = 0x00000008
TH32CS_SNAPMODULE32 = 0x00000010

PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_VM_READ = 0x0010
PROCESS_VM_WRITE = 0x0020
PROCESS_VM_OPERATION = 0x0008
PROCESS_ACCESS = (PROCESS_QUERY_INFORMATION | PROCESS_VM_READ |
                   PROCESS_VM_WRITE | PROCESS_VM_OPERATION)

MEM_COMMIT = 0x1000
PAGE_NOACCESS = 0x01
PAGE_READWRITE = 0x04
PAGE_WRITECOPY = 0x08
PAGE_EXECUTE_READ = 0x20
PAGE_EXECUTE_READWRITE = 0x40
PAGE_EXECUTE_WRITECOPY = 0x80
PAGE_GUARD = 0x100

SCANNABLE_PROTECT = (PAGE_READWRITE | PAGE_WRITECOPY |
                      PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)
READABLE_PROTECT = (SCANNABLE_PROTECT | PAGE_EXECUTE_READ)

INVALID_HANDLE = 0xFFFFFFFFFFFFFFFF
USER_MAX_ADDRESS = 0x7FFFFFFF0000

TYPES = {
    "int8": ("b", 1), "uint8": ("B", 1),
    "int16": ("h", 2), "uint16": ("H", 2),
    "int32": ("i", 4), "uint32": ("I", 4),
    "int64": ("q", 8), "uint64": ("Q", 8),
    "float": ("f", 4), "double": ("d", 8),
}

# ---- structures --------------------------------------------------------------

class MEMORY_BASIC_INFORMATION(ctypes.Structure):
    _fields_ = [
        ("BaseAddress", ctypes.c_void_p),
        ("AllocationBase", ctypes.c_void_p),
        ("AllocationProtect", ctypes.c_ulong),
        ("RegionSize", ctypes.c_size_t),
        ("State", ctypes.c_ulong),
        ("Protect", ctypes.c_ulong),
        ("Type", ctypes.c_ulong),
    ]


class PROCESSENTRY32(ctypes.Structure):
    _fields_ = [
        ("dwSize", ctypes.c_ulong),
        ("cntUsage", ctypes.c_ulong),
        ("th32ProcessID", ctypes.c_ulong),
        ("th32DefaultHeapID", ctypes.c_void_p),
        ("th32ModuleID", ctypes.c_ulong),
        ("cntThreads", ctypes.c_ulong),
        ("th32ParentProcessID", ctypes.c_ulong),
        ("pcPriClassBase", ctypes.c_long),
        ("dwFlags", ctypes.c_ulong),
        ("szExeFile", ctypes.c_char * 260),
    ]


class MODULEENTRY32(ctypes.Structure):
    _fields_ = [
        ("dwSize", ctypes.c_ulong),
        ("th32ModuleID", ctypes.c_ulong),
        ("th32ProcessID", ctypes.c_ulong),
        ("GlblcntUsage", ctypes.c_ulong),
        ("ProccntUsage", ctypes.c_ulong),
        ("modBaseAddr", ctypes.c_void_p),
        ("modBaseSize", ctypes.c_ulong),
        ("hModule", ctypes.c_void_p),
        ("szModule", ctypes.c_char * 256),
        ("szExePath", ctypes.c_char * 260),
    ]


kernel32.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
kernel32.OpenProcess.restype = ctypes.c_void_p
kernel32.VirtualQueryEx.restype = ctypes.c_size_t
kernel32.VirtualQueryEx.argtypes = [
    ctypes.c_void_p, ctypes.c_void_p,
    ctypes.POINTER(MEMORY_BASIC_INFORMATION), ctypes.c_size_t,
]
kernel32.ReadProcessMemory.argtypes = [
    ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
    ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t),
]
kernel32.WriteProcessMemory.argtypes = [
    ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
    ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t),
]


def _handle_ok(h):
    return h not in (None, 0, INVALID_HANDLE)


# ---- process / module discovery ---------------------------------------------

def find_pid(process_name):
    snap = kernel32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    if not _handle_ok(snap):
        raise SystemExit("CreateToolhelp32Snapshot failed")
    try:
        entry = PROCESSENTRY32()
        entry.dwSize = ctypes.sizeof(PROCESSENTRY32)
        found = []
        if kernel32.Process32First(snap, ctypes.byref(entry)):
            while True:
                name = entry.szExeFile.decode("mbcs", "ignore")
                if name.lower() == process_name.lower():
                    found.append(entry.th32ProcessID)
                if not kernel32.Process32Next(snap, ctypes.byref(entry)):
                    break
        return found
    finally:
        kernel32.CloseHandle(snap)


def list_modules(pid):
    snap = kernel32.CreateToolhelp32Snapshot(
        TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid)
    if not _handle_ok(snap):
        raise SystemExit("CreateToolhelp32Snapshot(module) failed -- "
                          "try running this script as Administrator")
    mods = []
    try:
        entry = MODULEENTRY32()
        entry.dwSize = ctypes.sizeof(MODULEENTRY32)
        if kernel32.Module32First(snap, ctypes.byref(entry)):
            while True:
                mods.append({
                    "name": entry.szModule.decode("mbcs", "ignore"),
                    "base": entry.modBaseAddr or 0,
                    "size": entry.modBaseSize,
                })
                if not kernel32.Module32Next(snap, ctypes.byref(entry)):
                    break
    finally:
        kernel32.CloseHandle(snap)
    return mods


def open_process(pid):
    h = kernel32.OpenProcess(PROCESS_ACCESS, False, pid)
    if not _handle_ok(h):
        raise SystemExit(
            f"OpenProcess({pid}) failed (error {ctypes.get_last_error()}); "
            "if the game runs elevated, run this script as Administrator too")
    return h


def resolve_process(name):
    pids = find_pid(name)
    if not pids:
        raise SystemExit(f"no running process named '{name}'")
    if len(pids) > 1:
        print(f"[warn] multiple processes named '{name}', using pid {pids[0]}")
    return pids[0]


# ---- memory regions ----------------------------------------------------------

def enumerate_regions(h, protect_mask):
    address = 0
    mbi = MEMORY_BASIC_INFORMATION()
    while address < USER_MAX_ADDRESS:
        ret = kernel32.VirtualQueryEx(h, ctypes.c_void_p(address),
                                       ctypes.byref(mbi), ctypes.sizeof(mbi))
        if ret == 0:
            break
        base = mbi.BaseAddress or address
        size = mbi.RegionSize
        if size == 0:
            break
        if (mbi.State == MEM_COMMIT and (mbi.Protect & protect_mask) and
                not (mbi.Protect & PAGE_GUARD) and mbi.Protect != PAGE_NOACCESS):
            yield (base, size)
        address = base + size


def read_region(h, base, size):
    buf = ctypes.create_string_buffer(size)
    read = ctypes.c_size_t(0)
    ok = kernel32.ReadProcessMemory(h, ctypes.c_void_p(base), buf, size,
                                     ctypes.byref(read))
    if not ok:
        return b""
    return buf.raw[:read.value]


def read_value(h, addr, type_name):
    fmt, size = TYPES[type_name]
    buf = ctypes.create_string_buffer(size)
    read = ctypes.c_size_t(0)
    ok = kernel32.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, size,
                                     ctypes.byref(read))
    if not ok or read.value < size:
        return None
    return struct.unpack("<" + fmt, buf.raw[:size])[0]


def write_value(h, addr, type_name, value):
    fmt, size = TYPES[type_name]
    data = struct.pack("<" + fmt, value)
    written = ctypes.c_size_t(0)
    ok = kernel32.WriteProcessMemory(h, ctypes.c_void_p(addr), data, size,
                                      ctypes.byref(written))
    return bool(ok) and written.value == size


# ---- scan state ---------------------------------------------------------------

def load_state(path):
    if not os.path.exists(path):
        return None
    with open(path, "r", encoding="utf-8") as f:
        data = json.load(f)
    data["results"] = [(int(a, 16), v) for a, v in data["results"]]
    return data


def save_state(path, process, type_name, results):
    data = {
        "process": process,
        "type": type_name,
        "results": [(hex(a), v) for a, v in results],
    }
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f)


# ---- commands -----------------------------------------------------------------

def cmd_modules(args):
    pid = resolve_process(args.process)
    for m in list_modules(pid):
        print(f"{m['name']:<32} base=0x{m['base']:X} size=0x{m['size']:X}")


def cmd_scan(args):
    pid = resolve_process(args.process)
    h = open_process(pid)
    fmt, size = TYPES[args.type]
    target = struct.pack("<" + fmt, args.value)
    align = size
    results = []
    try:
        for base, region_size in enumerate_regions(h, SCANNABLE_PROTECT):
            data = read_region(h, base, region_size)
            if not data:
                continue
            idx = data.find(target)
            while idx != -1:
                addr = base + idx
                if addr % align == 0:
                    results.append((addr, args.value))
                idx = data.find(target, idx + 1)
            if len(results) > args.max_results:
                print(f"[warn] hit --max-results ({args.max_results}); "
                      "pick a rarer value and scan again")
                break
    finally:
        kernel32.CloseHandle(h)
    save_state(args.state, args.process, args.type, results)
    print(f"first scan: {len(results)} match(es) for {args.type} == {args.value}")
    for addr, v in results[:args.limit]:
        print(f"  0x{addr:X}  {v}")


def cmd_rescan(args):
    state = load_state(args.state)
    if state is None:
        raise SystemExit("no scan state yet -- run 'scan' first")
    pid = resolve_process(state["process"])
    h = open_process(pid)
    type_name = state["type"]
    kept = []
    try:
        for addr, last in state["results"]:
            cur = read_value(h, addr, type_name)
            if cur is None:
                continue
            if args.value is not None:
                ok = cur == args.value
            elif args.changed:
                ok = cur != last
            elif args.unchanged:
                ok = cur == last
            elif args.increased:
                ok = cur > last
            elif args.decreased:
                ok = cur < last
            else:
                ok = True
            if ok:
                kept.append((addr, cur))
    finally:
        kernel32.CloseHandle(h)
    save_state(args.state, state["process"], type_name, kept)
    print(f"rescan: {len(kept)} match(es) remain")
    for addr, v in kept[:args.limit]:
        print(f"  0x{addr:X}  {v}")


def cmd_list(args):
    state = load_state(args.state)
    if state is None:
        raise SystemExit("no scan state yet -- run 'scan' first")
    pid = resolve_process(state["process"])
    h = open_process(pid)
    try:
        shown = 0
        for addr, _ in state["results"]:
            if shown >= args.limit:
                print(f"  ... ({len(state['results']) - shown} more)")
                break
            cur = read_value(h, addr, state["type"])
            print(f"  0x{addr:X}  {cur}")
            shown += 1
    finally:
        kernel32.CloseHandle(h)


def cmd_read(args):
    pid = resolve_process(args.process)
    h = open_process(pid)
    try:
        v = read_value(h, args.addr, args.type)
    finally:
        kernel32.CloseHandle(h)
    print(v)


def cmd_write(args):
    pid = resolve_process(args.process)
    h = open_process(pid)
    try:
        ok = write_value(h, args.addr, args.type, args.value)
    finally:
        kernel32.CloseHandle(h)
    print("ok" if ok else "failed")


def cmd_ptrscan(args):
    pid = resolve_process(args.process)
    h = open_process(pid)
    try:
        if args.module:
            mods = [m for m in list_modules(pid)
                     if m["name"].lower() == args.module.lower()]
            if not mods:
                raise SystemExit(f"module '{args.module}' not found")
            regions = [(mods[0]["base"], mods[0]["size"])]
            mod_base = mods[0]["base"]
        else:
            regions = list(enumerate_regions(h, READABLE_PROTECT))
            mod_base = None

        lo = args.addr - args.max_offset
        hi = args.addr
        hits = []
        for base, size in regions:
            data = read_region(h, base, size)
            if not data:
                continue
            for off in range(0, len(data) - 8, 8):
                val = struct.unpack_from("<Q", data, off)[0]
                if lo <= val <= hi:
                    ptr_addr = base + off
                    hits.append((ptr_addr, val, args.addr - val))
    finally:
        kernel32.CloseHandle(h)

    print(f"ptrscan: {len(hits)} candidate pointer(s) to within "
          f"0x{args.max_offset:X} bytes below 0x{args.addr:X}")
    for ptr_addr, val, delta in hits[:args.limit]:
        if mod_base is not None:
            print(f"  0x{ptr_addr:X} (module+0x{ptr_addr - mod_base:X}) "
                  f"-> 0x{val:X} + 0x{delta:X} = target")
        else:
            print(f"  0x{ptr_addr:X} -> 0x{val:X} + 0x{delta:X} = target")


def cmd_reset(args):
    if os.path.exists(args.state):
        os.remove(args.state)
    print("state cleared")


def auto_int(s):
    return int(s, 16) if s.lower().startswith("0x") else int(s)


def build_parser():
    p = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--state", default="scan_state.json",
                   help="state file shared between scan/rescan/list (default: scan_state.json)")
    sub = p.add_subparsers(dest="cmd", required=True)

    sp = sub.add_parser("modules", help="list a process's loaded modules and base addresses")
    sp.add_argument("--process", required=True)
    sp.set_defaults(func=cmd_modules)

    sp = sub.add_parser("scan", help="first scan: find all addresses holding an exact value")
    sp.add_argument("--process", required=True)
    sp.add_argument("--type", required=True, choices=TYPES.keys())
    sp.add_argument("--value", required=True, type=float)
    sp.add_argument("--limit", type=int, default=30)
    sp.add_argument("--max-results", type=int, default=200000)
    sp.set_defaults(func=cmd_scan)

    sp = sub.add_parser("rescan", help="filter the previous scan's results")
    g = sp.add_mutually_exclusive_group()
    g.add_argument("--value", type=float)
    g.add_argument("--changed", action="store_true")
    g.add_argument("--unchanged", action="store_true")
    g.add_argument("--increased", action="store_true")
    g.add_argument("--decreased", action="store_true")
    sp.add_argument("--limit", type=int, default=30)
    sp.set_defaults(func=cmd_rescan)

    sp = sub.add_parser("list", help="show current candidates with live values")
    sp.add_argument("--limit", type=int, default=30)
    sp.set_defaults(func=cmd_list)

    sp = sub.add_parser("read", help="read one value at an address")
    sp.add_argument("--process", required=True)
    sp.add_argument("--addr", required=True, type=auto_int)
    sp.add_argument("--type", required=True, choices=TYPES.keys())
    sp.set_defaults(func=cmd_read)

    sp = sub.add_parser("write", help="write one value at an address (to confirm a hit)")
    sp.add_argument("--process", required=True)
    sp.add_argument("--addr", required=True, type=auto_int)
    sp.add_argument("--type", required=True, choices=TYPES.keys())
    sp.add_argument("--value", required=True, type=float)
    sp.set_defaults(func=cmd_write)

    sp = sub.add_parser("ptrscan",
                         help="find static pointers that lead to a found address")
    sp.add_argument("--process", required=True)
    sp.add_argument("--addr", required=True, type=auto_int)
    sp.add_argument("--module", help="restrict the scan to one module (fast, recommended)")
    sp.add_argument("--max-offset", type=auto_int, default=0x3000)
    sp.add_argument("--limit", type=int, default=30)
    sp.set_defaults(func=cmd_ptrscan)

    sp = sub.add_parser("reset", help="clear the scan state file")
    sp.set_defaults(func=cmd_reset)

    return p


def main():
    parser = build_parser()
    args = parser.parse_args()
    if args.cmd in ("scan", "write"):
        fmt, _size = TYPES[args.type]
        if fmt not in ("f", "d"):
            args.value = int(args.value)
    args.func(args)


if __name__ == "__main__":
    main()
