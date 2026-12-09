#!/usr/bin/env python3
"""
Generate engine signatures for Minecraft 1.26.70 (ARM64).
Usage: python3 generate_signatures_1_26_70.py /path/to/libminecraftpe.so
Output: src/engine_signatures.hpp
"""

import sys
import struct
import mmap
import pathlib
import subprocess

# ============================================================================
# KNOWN RVAs FOR 1.26.70 - YOU MUST FILL THESE IN USING IDA/GHIDRA
# ============================================================================
# Open libminecraftpe.so in IDA/Ghidra, find each function, note its RVA
# (offset from library base). The base is typically 0x0 for shared objects.
# ============================================================================

ADDRESSES = {
    # Storage (DBStorage)
    "storageLoad": 0x0,      # DBStorage::load
    "storageSave": 0x0,      # DBStorage::save
    "storageDtor": 0x0,      # DBStorage::~DBStorage

    # ClientInstance
    "localPlayer": 0x0,      # ClientInstance::getLocalPlayer
    "clientRegion": 0x0,     # ClientInstance::getRegion
    "cameraActor": 0x0,      # ClientInstance::getCameraActor
    "fontHandle": 0x0,       # ClientInstance::getFontHandle
    "latestHit": 0x0,        # ClientInstance::getLatestHitResult

    # Actor/Player
    "actorStateVector": 0x0, # Actor::getStateVectorComponent
    "actorRotation": 0x0,    # Actor::getRotation

    # Rendering
    "renderLevel": 0x0,           # GameRenderer::renderLevel / RenderLevel
    "screenViewRender": 0x0,      # ScreenView::render

    # Font
    "drawCached": 0x0,            # Font::drawCached
    "fontWidth": 0x0,             # Font::getWidth
    "fontHandleDtor": 0x0,        # FontHandle::~FontHandle

    # Tessellator
    "tessBegin": 0x0,             # Tessellator::begin
    "tessVertex": 0x0,            # Tessellator::vertex
    "renderMesh": 0x0,            # renderMesh / Mesh::render

    # Materials/Shaders
    "materialCtor": 0x0,          # MaterialPtr constructor
    "shaderColorSet": 0x0,        # ShaderColor::set

    # Blocks
    "solidBlock": 0x0,            # BlockSource::isSolidBlock

    # Matrix
    "matrixPush": 0x0,            # MatrixStack::push
    "matrixPop": 0x0,             # MatrixStack::pop

    # UI
    "uiFill": 0x0,                # UI::fill / fillRect
    "uiDrawText": 0x0,            # UI::drawText
    "uiFlushText": 0x0,           # UI::flushText
    "uiFullClip": 0x0,            # UI::setFullClip

    # Touch
    "touchNative": 0x0,           # Java_com_mojang_minecraftpe_MainActivity_nativeTouch
}

# .text section bounds (from readelf -S or IDA)
TEXT_BASE = 0x0      # Base of .text section
TEXT_SIZE = 0x0      # Size of .text section

def extract_pattern(mmap_obj, rva, length=256):
    """Extract byte pattern with wildcard masking for PC-relative/branch instructions."""
    mmap_obj.seek(rva)
    data = mmap_obj.read(length)
    words = struct.unpack(f'<{length//4}I', data)
    pattern = []
    
    for w in words:
        # Mask PC-relative branches (B, BL, CBZ, CBNZ, TBZ, TBNZ)
        if w & 0xFC000000 == 0x14000000:  # B/BL
            pattern.extend([None, None, None, None])
        # Mask adrp/adrp + add (PC-relative addressing)
        elif w & 0x9F000000 in (0x10000000, 0x90000000):  # ADRP/ADR
            pattern.extend([None, None, None, None])
        # Mask conditional branches
        elif w & 0xFF000010 == 0x54000000:  # B.cond
            pattern.extend([None, None, None, None])
        # Mask TBZ/TBNZ
        elif w & 0x7E000000 in (0x34000000, 0x36000000):
            pattern.extend([None, None, None, None])
        # Mask LDR literal (PC-relative load)
        elif w & 0x3B000000 == 0x18000000:
            pattern.extend([None, None, None, None])
        else:
            b = list(struct.pack('<I', w))
            pattern.extend(b)
    return pattern

def find_unique_match(text_bytes, pattern, text_size):
    """Find unique match of pattern in text section."""
    # Find first non-None byte
    first_idx = next((i for i, x in enumerate(pattern) if x is not None), None)
    if first_idx is None:
        return []
    
    first_byte = pattern[first_idx]
    # Find all positions of first byte
    hits = [i for i, b in enumerate(text_bytes) if b == first_byte]
    
    # Filter by full pattern
    for i, x in enumerate(pattern):
        if x is not None:
            hits = [h for h in hits if h + i < text_size and text_bytes[h + i] == x]
            if len(hits) <= 1:
                break
    
    return hits

def main():
    if len(sys.argv) < 2:
        print("Usage: python3 generate_signatures_1_26_70.py /path/to/libminecraftpe.so")
        sys.exit(1)
    
    lib_path = sys.argv[1] if len(sys.argv) > 1 else "libminecraftpe.so"
    ROOT = pathlib.Path(__file__).resolve().parents[1]
    
    print(f"Analyzing: {lib_path}")
    
    with open(lib_path, 'rb') as f:
        m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        
        # Try to find .text section automatically
        global TEXT_BASE, TEXT_SIZE
        if TEXT_BASE == 0 or TEXT_SIZE == 0:
            # Parse ELF to find .text section
            import elftools.elf.elffile as elffile
            f.seek(0)
            ef = elffile.ELFFile(f)
            for section in ef.iter_sections():
                if section.name == '.text':
                    TEXT_BASE = section['sh_addr']
                    TEXT_SIZE = section['sh_size']
                    print(f"Found .text: base=0x{TEXT_BASE:X}, size=0x{TEXT_SIZE:X}")
                    break
        
        text_bytes = m[TEXT_BASE:TEXT_BASE + TEXT_SIZE]
        
        out = [
            '#pragma once',
            '#include <cstdint>',
            '#include <string_view>',
            'namespace sl::engine {',
            'struct Signature {const char* name; uintptr_t rva; std::string_view pattern;};',
            'inline constexpr Signature signatures[]={'
        ]
        
        report = []
        
        for name, rva in ADDRESSES.items():
            if rva == 0:
                out.append(f'  {{"{name}", 0x0, ""}},')
                report.append(f'{name:18s} RVA=UNKNOWN - NOT SET')
                continue
            
            # Adjust RVA relative to .text base if needed
            adjusted_rva = rva - TEXT_BASE if rva >= TEXT_BASE else rva
            
            pattern = extract_pattern(m, rva)
            hits = find_unique_match(text_bytes, pattern, TEXT_SIZE)
            
            # Try to restore some masked bytes if unique
            for i, x in enumerate(pattern):
                if len(hits) == 1:
                    break
                if x is None:
                    pattern[i] = m[rva + i]
                    hits = find_unique_match(text_bytes, pattern, TEXT_SIZE)
            
            if len(hits) != 1:
                print(f"WARNING: {name} has {len(hits)} matches at RVA 0x{rva:X}")
                # Still include it
            
            pat_str = ' '.join('??' if x is None else f'{x:02X}' for x in pattern)
            out.append(f'  {{"{name}", 0x{rva:X}, "{pat_str}"}},')
            
            fixed = sum(1 for x in pattern if x is not None)
            report.append(f'{name:18s} RVA=0x{rva:X} matches={len(hits)} fixed={fixed}/256')
        
        out += ['};', '}']
        
        output_path = ROOT / 'src' / 'engine_signatures.hpp'
        output_path.write_text('\n'.join(out) + '\n')
        (ROOT / 'tools' / 'engine-signatures.txt').write_text('\n'.join(report) + '\n')
        
        print('\n'.join(report))
        print(f"\nWritten to {output_path}")

if __name__ == '__main__':
    main()