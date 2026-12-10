#!/usr/bin/env python3
"""Find vtables that contain given functions, using the ELF's R_AARCH64_RELATIVE relocations.

Bedrock is built without RTTI, so pl::memory::resolveVtableFunction("<mangled type name>") cannot find most classes.
Instead: every vtable slot is a RELATIVE relocation whose addend is the function RVA. A vtable is a run of consecutive
8-byte slots whose addends all point into code. Given a function RVA we report the run and the function's slot index.

usage: find_vtables.py libminecraftpe.so 0x9240dcc 0xacc85d8 ...   (or: --sigs src/research/sigs_1_26_70.hpp for the whole table)
       find_vtables.py libminecraftpe.so --dump 0x13BE4468 [count]      list the function RVA of each slot of a vtable
"""
import re, struct, subprocess, sys
import numpy as np

def sections(so):
    out = subprocess.run(["readelf", "-SW", so], capture_output=True, text=True).stdout
    d = {}
    for l in out.splitlines():
        m = re.match(r"\s*\[\s*\d+\]\s+(\S+)\s+\S+\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)", l)
        if m: d[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16), int(m.group(4), 16))
    return d

def code_end(so):
    out = subprocess.run(["readelf", "-lW", so], capture_output=True, text=True).stdout
    for l in out.splitlines():
        m = re.match(r"\s*LOAD\s+(0x\w+)\s+(0x\w+)\s+\S+\s+(0x\w+)\s+(0x\w+)\s+(.*?)\s+0x\w+\s*$", l)
        if m and "E" in m.group(5).split() and int(m.group(1), 16) == int(m.group(2), 16): return int(m.group(2), 16) + int(m.group(3), 16)

def main():
    args = sys.argv[1:]; so = args[0]; targets = {}
    if args[1] == "--dump":
        sec = sections(so); off, _, size = sec[".rela.dyn"]; cend = code_end(so)
        raw = np.fromfile(so, dtype=np.uint64, count=size // 8, offset=off).reshape(-1, 3)
        rel = raw[(raw[:, 1] & 0xFFFFFFFF) == 1027]; m = {int(o): int(a) for o, a in zip(rel[:, 0], rel[:, 2])}
        base = int(args[2], 16); n = int(args[3]) if len(args) > 3 else 48
        for i in range(n):
            v = m.get(base + 8 * i); print(f"slot {i:3d}: " + (f"0x{v:X}" if v is not None else "-"))
        return
    if args[1] == "--sigs":
        for n, rva in re.findall(r'\{"(\w+)",\s*0x([0-9A-Fa-f]+)', open(args[2]).read()): targets[int(rva, 16)] = n
    else:
        for a in args[1:]: targets[int(a, 16)] = a
    sec = sections(so); off, _, size = sec[".rela.dyn"]; cend = code_end(so)
    raw = np.fromfile(so, dtype=np.uint64, count=size // 8, offset=off).reshape(-1, 3)
    rel = raw[(raw[:, 1] & 0xFFFFFFFF) == 1027]               # R_AARCH64_RELATIVE
    order = np.argsort(rel[:, 0]); slots = rel[order, 0].astype(np.int64); addend = rel[order, 2].astype(np.int64)
    incode = (addend >= 0) & (addend < cend)
    for rva, name in sorted(targets.items()):
        idxs = np.flatnonzero(addend == rva)
        if len(idxs) == 0: print(f"{name:18s} 0x{rva:X}: not in any vtable (plain function)"); continue
        for i in idxs.tolist():
            a = i
            while a > 0 and slots[a - 1] == slots[a] - 8 and incode[a - 1]: a -= 1
            b = i
            while b + 1 < len(slots) and slots[b + 1] == slots[b] + 8 and incode[b + 1]: b += 1
            print(f"{name:18s} 0x{rva:X}: vtable@0x{slots[a]:X} slot {i - a} of {b - a + 1}")

if __name__ == "__main__": main()
