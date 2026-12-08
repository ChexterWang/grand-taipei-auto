#!/usr/bin/env python3
"""Generate pure-black RGBA silhouette PNGs for stage bosses from existing sprites.
Preserves exact alpha channel while zeroing RGB to pure black (0, 0, 0).
Re-run whenever official boss artwork is updated.
"""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = ROOT / "assets" / "sprites" / "bosses"
OUT_DIR.mkdir(parents=True, exist_ok=True)

# Current mapping using existing repo RGBA assets (swap source paths when final boss art lands)
BOSS_SOURCES = {
    "boss_stage1_silhouette.png": ROOT / "assets" / "sprites" / "ped_phone.png",
    "boss_stage2_silhouette.png": ROOT / "assets" / "sprites" / "obs_truck_door.png",
    "boss_stage3_silhouette.png": ROOT / "assets" / "sprites" / "animal_blue_magpie.png",
    "boss_stage4_silhouette.png": ROOT / "assets" / "sprites" / "obs_bus.png",
}

for out_name, src_path in BOSS_SOURCES.items():
    im = Image.open(src_path).convert("RGBA")
    _, _, _, alpha = im.split()
    black = Image.new("L", im.size, 0)
    sil = Image.merge("RGBA", (black, black, black, alpha))
    dst = OUT_DIR / out_name
    sil.save(dst, "PNG")
    print(f"Generated {dst.relative_to(ROOT)} ({im.size[0]}x{im.size[1]}) from {src_path.name}")
