#!/usr/bin/env python3
"""
Package the mod into a .levipack file.
Usage: python3 package.py /path/to/libskylyrics.so /path/to/output_dir
"""

import sys
import zipfile
import shutil
import json
import pathlib

def main():
    if len(sys.argv) < 3:
        print("Usage: python3 package.py <library.so> <output_dir>")
        sys.exit(1)
    
    lib_path = pathlib.Path(sys.argv[1])
    out_dir = pathlib.Path(sys.argv[2])
    root = pathlib.Path(__file__).resolve().parents[1]
    
    # Create package directory
    package_dir = out_dir / "skylyrics"
    if package_dir.exists():
        shutil.rmtree(package_dir)
    package_dir.mkdir(parents=True)
    
    config_dir = package_dir / "config"
    config_dir.mkdir()
    
    # Copy library
    shutil.copy2(lib_path, package_dir / "libskylyrics.so")
    
    # Copy manifest
    shutil.copy2(root / "manifest.json", package_dir / "manifest.json")
    
    # Generate default config.json
    config_json = {
        "version": 1,
        "enabled": True,
        "layout": 0,  # Arc
        "sky": 1,     # AuroraNebula
        "animation": 5,  # WordByWord
        "showOverlay": True,
        "showBar": True,
        "showRecordCard": True,
        "seeThroughBlocks": True,
        "showUnderground": False,
        "lazyFollow": True,
        "viewLock": False,
        "elytraMode": False,
        "wordGlow": True,
        "glowPulse": True,
        "softEdges": False,
        "twoTone": False,
        "rainbow": False,
        "followTimeOfDay": False,
        "constellationStars": False,
        "shootingStars": False,
        "twinklingStars": False,
        "letterStyle": 0,
        "opacity": 80,
        "scale": 1.0,
        "distance": 10.0,
        "skySpeed": 1.0,
        "primaryColor": "#B380FF",
        "secondaryColor": "#FFB34D",
        "glowColor": "#FFFFFF",
        "backgroundColor": "#80000000",
        "lockedPosition": {"x": 0, "y": 0, "z": 0},
        "hasLockedPosition": False
    }
    
    (config_dir / "config.json").write_text(json.dumps(config_json, indent=2))
    
    # Generate config.schema.json
    schema_json = {
        "$schema": "http://json-schema.org/draft-07/schema#",
        "title": "SkyLyrics Configuration",
        "description": "Synced lyrics glowing in the Minecraft sky",
        "type": "object",
        "properties": {
            "version": {"type": "integer", "description": "Config schema version"},
            "enabled": {"type": "boolean", "description": "Enable the mod"},
            "layout": {"type": "integer", "enum": [0, 1, 2], "description": "0=Arc, 1=Lines, 2=World"},
            "sky": {"type": "integer", "enum": [0, 1, 2, 3, 4, 5, 6, 7, 8, 9], "description": "Sky effect type"},
            "animation": {"type": "integer", "enum": [0, 1, 2, 3, 4, 5], "description": "Animation type"},
            "showOverlay": {"type": "boolean"},
            "showBar": {"type": "boolean"},
            "showRecordCard": {"type": "boolean"},
            "seeThroughBlocks": {"type": "boolean"},
            "showUnderground": {"type": "boolean"},
            "lazyFollow": {"type": "boolean"},
            "viewLock": {"type": "boolean"},
            "elytraMode": {"type": "boolean"},
            "wordGlow": {"type": "boolean"},
            "glowPulse": {"type": "boolean"},
            "softEdges": {"type": "boolean"},
            "twoTone": {"type": "boolean"},
            "rainbow": {"type": "boolean"},
            "followTimeOfDay": {"type": "boolean"},
            "constellationStars": {"type": "boolean"},
            "shootingStars": {"type": "boolean"},
            "twinklingStars": {"type": "boolean"},
            "letterStyle": {"type": "integer", "enum": [0, 1, 2, 3, 4]},
            "opacity": {"type": "integer", "minimum": 0, "maximum": 100},
            "scale": {"type": "number", "minimum": 0.5, "maximum": 2.0},
            "distance": {"type": "number", "minimum": 2.0, "maximum": 50.0},
            "skySpeed": {"type": "number", "minimum": 0.1, "maximum": 5.0},
            "primaryColor": {"type": "string", "pattern": "^#[0-9A-Fa-f]{6,8}$"},
            "secondaryColor": {"type": "string", "pattern": "^#[0-9A-Fa-f]{6,8}$"},
            "glowColor": {"type": "string", "pattern": "^#[0-9A-Fa-f]{6,8}$"},
            "backgroundColor": {"type": "string", "pattern": "^#[0-9A-Fa-f]{6,8}$"},
            "lockedPosition": {
                "type": "object",
                "properties": {
                    "x": {"type": "number"},
                    "y": {"type": "number"},
                    "z": {"type": "number"}
                }
            },
            "hasLockedPosition": {"type": "boolean"}
        },
        "required": ["version", "enabled", "layout", "sky", "animation"]
    }
    
    (config_dir / "config.schema.json").write_text(json.dumps(schema_json, indent=2))
    
    # Create .levipack (zip file)
    levipack_path = out_dir / "skylyrics.levipack"
    if levipack_path.exists():
        levipack_path.unlink()
    
    with zipfile.ZipFile(levipack_path, 'w', zipfile.ZIP_DEFLATED) as zf:
        for file_path in package_dir.rglob('*'):
            if file_path.is_file():
                arcname = file_path.relative_to(package_dir)
                zf.write(file_path, arcname)
    
    print(f"Created package: {levipack_path}")
    print("Contents:")
    with zipfile.ZipFile(levipack_path, 'r') as zf:
        for info in zf.infolist():
            print(f"  {info.filename} ({info.file_size} bytes)")

if __name__ == '__main__':
    main()