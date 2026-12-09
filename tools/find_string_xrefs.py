#!/usr/bin/env python3
"""List code that references a string literal in an AArch64 ELF (ADRP + ADD pairs), with a guess of the function start.

usage: find_string_xrefs.py libminecraftpe.so "name_tag_depth_tested_with_backface" [more strings...]
Handy for 3D research: materials, shader names and debug strings point at the render functions that use them.
Function start = nearest preceding prologue-looking instruction (stp x29,x30,[sp,#-N]! / sub sp,sp,#N), so treat it as a hint.
"""
import re, subprocess, sys
import numpy as np

def load_segments(so):
    out = subprocess.run(["readelf", "-lW", so], capture_output=True, text=True).stdout
    segs = []
    for line in out.splitlines():
        m = re.match(r"\s*LOAD\s+(0x\w+)\s+(0x\w+)\s+\S+\s+(0x\w+)\s+(0x\w+)\s+(.*?)\s+0x\w+\s*$", line)
        if m: segs.append((int(m.group(1), 16), int(m.group(2), 16), int(m.group(3), 16), "E" in m.group(5).split()))
    return segs

def main():
    so, needles = sys.argv[1], [s.encode() for s in sys.argv[2:]]
    segs = load_segments(so)
    data = np.memmap(so, dtype=np.uint8, mode="r")
    raw = data  # numpy view; use bytes search on mmap
    import mmap
    with open(so, "rb") as f:
        mm = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        targets = {}
        for n in needles:
            pos = 0
            while True:
                i = mm.find(b"\0" + n + b"\0", pos)
                if i < 0: break
                off = i + 1
                for (foff, va, fsz, ex) in segs:
                    if foff <= off < foff + fsz: targets[va + (off - foff)] = n.decode()
                pos = i + 1
    if not targets: print("string not found"); return
    for va, s in targets.items(): print(f"string {s!r} at vaddr 0x{va:X}")
    code = [(foff, va, fsz) for (foff, va, fsz, ex) in segs if ex][0]
    foff, va0, fsz = code
    words = np.memmap(so, dtype="<u4", mode="r", offset=foff, shape=(fsz // 4,))
    w = words.astype(np.uint64)
    idx = np.flatnonzero((words & 0x9F000000) == 0x90000000)
    hits = {}
    tset = set(targets)
    for i in idx.tolist():
        word = int(words[i]); rd = word & 31
        imm = ((word >> 5) & 0x7FFFF) << 2 | ((word >> 29) & 3)
        if imm & (1 << 20): imm -= 1 << 21
        pc = va0 + i * 4
        page = (pc & ~0xFFF) + (imm << 12)
        for k in range(1, 8):
            if i + k >= len(words): break
            w2 = int(words[i + k])
            if (w2 & 0xFFC003E0) == (0x91000000 | (rd << 5)):       # ADD Xd, Xrd, #imm12
                tgt = page + ((w2 >> 10) & 0xFFF)
                if tgt in tset: hits.setdefault(tgt, []).append(pc)
                break
    def func_start(pc):
        j = (pc - va0) // 4
        for k in range(j, max(j - 1024, 0), -1):
            x = int(words[k])
            if (x & 0xFFC07FFF) == 0xA9807BFD or (x & 0xFF0003FF) == 0xD10003FF:
                while k > 0 and int(words[k - 1]) in (0xD503233F, 0xD503245F, 0xD50324DF): k -= 1   # paciasp / bti
                return va0 + k * 4
        return None
    for tgt, pcs in hits.items():
        print(f"\nxrefs to {targets[tgt]!r}:")
        for pc in pcs:
            fs = func_start(pc)
            print(f"  code 0x{pc:X}  function start ~ {('0x%X' % fs) if fs else '?'}")
    if not hits: print("no ADRP+ADD references found")
if __name__ == "__main__": main()
