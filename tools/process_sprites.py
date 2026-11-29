#!/usr/bin/env python3
"""
Nano Banana / AI Raw Art -> Game-Ready 2x Transparent RGBA PNG Pipeline
Usage:
    python3 tools/process_sprites.py --raw-dir <dir> --out-dir assets/sprites
"""
import argparse
from pathlib import Path
import cv2
import numpy as np
from PIL import Image


def remove_white_bg_floodfill(img_rgba: np.ndarray, tol: int = 26) -> np.ndarray:
    """
    Flood-fill from image borders to remove pure/near-white background while
    strictly preserving interior whites (car roof, cat eyes, bus panels, badges).
    Includes 1px edge defringing to eliminate white halos around dark anime ink.
    """
    h, w, _ = img_rgba.shape
    rgb = img_rgba[:, :, :3].astype(np.int16)

    # Candidate background pixels: bright and low-saturation (near white)
    max_c = rgb.max(axis=2)
    min_c = rgb.min(axis=2)
    is_near_white = (min_c >= 255 - tol) & ((max_c - min_c) <= 22)

    # Connected components on is_near_white; keep only components touching image border
    num_labels, labels = cv2.connectedComponents(is_near_white.astype(np.uint8), connectivity=4)
    border_labels = set(np.unique(np.concatenate([
        labels[0, :], labels[h - 1, :], labels[:, 0], labels[:, w - 1]
    ])))
    border_labels.discard(0)

    bg_mask = np.isin(labels, list(border_labels))

    # Build alpha channel
    alpha = np.where(bg_mask, 0, 255).astype(np.uint8)

    # Soft defringe: pixels directly adjacent to bg_mask that are very bright get tapered alpha
    kernel = np.ones((3, 3), np.uint8)
    dilated_bg = cv2.dilate(bg_mask.astype(np.uint8), kernel, iterations=1).astype(bool)
    edge_band = dilated_bg & (~bg_mask)
    brightness = rgb.mean(axis=2)
    # Feather bright edge pixels smoothly to avoid jagged white fringes
    soft_edge = edge_band & (brightness > 210)
    alpha[soft_edge] = np.clip((255 - brightness[soft_edge]) * 5.0, 0, 255).astype(np.uint8)

    out = img_rgba.copy()
    out[:, :, 3] = alpha
    return out


def trim_and_place_bottom_center(rgba: np.ndarray, target_w: int, target_h: int, pad_bottom: int = 4, pad_side: int = 6) -> Image.Image:
    """Crop tight to non-transparent pixels, scale uniformly, and anchor at bottom-center."""
    alpha = rgba[:, :, 3]
    ys, xs = np.where(alpha > 12)
    if len(xs) == 0:
        return Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    crop = rgba[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    pil_crop = Image.fromarray(crop, mode="RGBA")

    avail_w = target_w - pad_side * 2
    avail_h = target_h - pad_bottom - pad_side
    scale = min(avail_w / pil_crop.width, avail_h / pil_crop.height)
    new_w = max(1, int(round(pil_crop.width * scale)))
    new_h = max(1, int(round(pil_crop.height * scale)))
    resized = pil_crop.resize((new_w, new_h), Image.Resampling.LANCZOS)

    canvas = Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    paste_x = (target_w - new_w) // 2
    paste_y = target_h - pad_bottom - new_h
    canvas.paste(resized, (paste_x, paste_y), resized)
    return canvas


def process_single(src_path: Path, dst_path: Path, target_w: int, target_h: int, pad_bottom: int = 4):
    pil = Image.open(src_path).convert("RGBA")
    rgba = remove_white_bg_floodfill(np.array(pil))
    out = trim_and_place_bottom_center(rgba, target_w, target_h, pad_bottom=pad_bottom)
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    out.save(dst_path)
    print(f"[SPRITE] {src_path.name} -> {dst_path.name} ({target_w}x{target_h} RGBA)")


def process_horizontal_sheet(src_path: Path, dst_path: Path, frames: int, fw: int, fh: int):
    pil = Image.open(src_path).convert("RGBA")
    rgba = remove_white_bg_floodfill(np.array(pil))
    h, w, _ = rgba.shape
    slice_w = w // frames
    sheet = Image.new("RGBA", (fw * frames, fh), (0, 0, 0, 0))
    for i in range(frames):
        x0 = i * slice_w
        x1 = w if i == frames - 1 else (i + 1) * slice_w
        cell = trim_and_place_bottom_center(rgba[:, x0:x1], fw, fh, pad_bottom=4, pad_side=6)
        sheet.paste(cell, (i * fw, 0), cell)
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(dst_path)
    print(f"[SHEET]  {src_path.name} -> {dst_path.name} ({fw*frames}x{fh}, {frames} frames RGBA)")


def main():
    parser = argparse.ArgumentParser(description="Convert raw Nano Banana art into 2x game-ready RGBA sprites.")
    parser.add_argument("--car", type=Path)
    parser.add_argument("--bus", type=Path)
    parser.add_argument("--cat-sheet", type=Path)
    parser.add_argument("--palm", type=Path)
    parser.add_argument("--portrait", type=Path)
    parser.add_argument("--out-dir", type=Path, required=True)
    parser.add_argument("--preview-out", type=Path, default=None)
    args = parser.parse_args()

    if args.car:
        process_single(args.car, args.out_dir / "car_player_idle.png", 320, 240, pad_bottom=4)
    if args.bus:
        process_single(args.bus, args.out_dir / "obs_bus.png", 360, 320, pad_bottom=4)
    if args.cat_sheet:
        process_horizontal_sheet(args.cat_sheet, args.out_dir / "cat_sheet.png", 3, 128, 128)
    if args.palm:
        process_single(args.palm, args.out_dir / "prop_palm.png", 180, 320, pad_bottom=4)
    if args.portrait:
        process_single(args.portrait, args.out_dir / "portrait_uncle_shuiyuan.png", 480, 540, pad_bottom=0)

    if args.preview_out:
        # Build dark checkerboard contact sheet to verify clean alpha transparency
        W, H = 1280, 560
        bg = Image.new("RGBA", (W, H), (22, 30, 46, 255))
        arr = np.array(bg)
        for y in range(0, H, 16):
            for x in range(0, W, 16):
                if ((x // 16) + (y // 16)) % 2 == 0:
                    arr[y:y+16, x:x+16] = (32, 42, 62, 255)
        canvas = Image.fromarray(arr, mode="RGBA")
        items = [
            ("car_player_idle.png", 20, 20),
            ("obs_bus.png", 360, 20),
            ("cat_sheet.png", 20, 360),
            ("prop_palm.png", 740, 20),
            ("portrait_uncle_shuiyuan.png", 930, 10),
        ]
        for fname, px, py in items:
            p = args.out_dir / fname
            if p.exists():
                im = Image.open(p).convert("RGBA")
                if fname == "portrait_uncle_shuiyuan.png":
                    im = im.resize((330, 371), Image.Resampling.LANCZOS)
                canvas.paste(im, (px, py), im)
        args.preview_out.parent.mkdir(parents=True, exist_ok=True)
        canvas.save(args.preview_out)
        print(f"[PREVIEW] Saved alpha verification sheet to {args.preview_out}")


if __name__ == "__main__":
    main()
