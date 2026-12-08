#!/usr/bin/env python3
"""
Extract the 16 transparent comic panels (i1..i16) from stage00-intro-mock HTML
into lightweight, raylib-compatible RGBA PNGs scaled to the 1280x720 virtual
viewport (2/3 of 1920x1080) and palette-quantized (256 colors) to keep repo
size small without losing alpha or crisp ink lines.
"""
import base64
import os
import re
import sys
from io import BytesIO
from PIL import Image


def main() -> int:
    if len(sys.argv) < 3:
        print("Usage: extract_stage00_panels.py <stage00_html_path> <output_dir>")
        return 1

    html_path = sys.argv[1]
    out_dir = sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)

    with open(html_path, "r", encoding="utf-8") as f:
        html = f.read()

    raw_pairs = re.findall(
        r'["\']?(i\d+)["\']?\s*:\s*["\']data:image/\w+;base64,([^"\']+)["\']',
        html
    )
    b64_map = dict(raw_pairs)
    if len(b64_map) != 16:
        print(f"ERROR: Expected 16 embedded images, found {len(b64_map)}")
        return 2

    total_bytes = 0
    for idx in range(1, 17):
        key = f"i{idx}"
        page_num = (idx - 1) // 4 + 1
        panel_num = (idx - 1) % 4 + 1
        out_name = f"p{page_num}_{panel_num}.png"
        out_path = os.path.join(out_dir, out_name)

        im = Image.open(BytesIO(base64.b64decode(b64_map[key]))).convert("RGBA")
        # Scale from 1920x1080 authoring space to 1280x720 virtual viewport (2/3)
        tw = max(1, round(im.width * 2 / 3))
        th = max(1, round(im.height * 2 / 3))
        resized = im.resize((tw, th), Image.Resampling.LANCZOS)

        # Quantize to 256-color RGBA palette (FASTOCTREE preserves full alpha)
        quant = resized.quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.FLOYDSTEINBERG)
        quant.save(out_path, format="PNG", optimize=True)

        sz = os.path.getsize(out_path)
        total_bytes += sz
        print(f"  {key} -> {out_name}: {im.size} -> {(tw, th)}, {sz/1024:.1f} KB")

    print(f"Total 16 panels: {total_bytes/1024:.1f} KB ({total_bytes/1024/1024:.2f} MB)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
