#!/usr/bin/env python3
"""離線預覽各關的「色帶天空 + 遠景剪影」，不用開遊戲就能調輪廓。

用 PIL 重現 main.cpp 的繪製順序（色帶 → far → mid → near → 地面），
幾何直接呼叫 src/render/BackgroundLayout.hpp 裡那兩個純函式的**同式實作**，
所以這裡看到的形狀與遊戲內一致（捲動用固定偏移模擬）。

用法（從專案根目錄）：
  python3 tools/preview_skyline.py                 # 輸出 /tmp/skyline_preview.png
  python3 tools/preview_skyline.py --out preview.png
  python3 tools/preview_skyline.py --scroll 400    # 用 400px 偏移檢查 tile 接縫
"""
import argparse
import json
import math
from pathlib import Path

from PIL import Image, ImageDraw

CONFIG = Path(__file__).resolve().parent.parent / "assets" / "config" / "game_config.json"
HORIZON_RATIO = 0.30   # 天空高度佔畫面比例（對應 RoadGeometry.horizonY / viewportH）


# --- 與 BackgroundLayout.hpp 同式的純函式 ---
def skyline_top_edge(xs, hs, tile_w, horizon_y, height_budget, x_offset):
    if len(xs) != len(hs) or len(xs) < 2 or tile_w <= 0 or height_budget <= 0:
        return []
    out = []
    for x, h in zip(xs, hs):
        h = min(max(h, 0.0), 1.0)
        out.append((x_offset + min(max(x, 0.0), 1.0) * tile_w, horizon_y - h * height_budget))
    return out


def skyline_tile_offsets(scroll_px, tile_w, view_w):
    if tile_w <= 0 or view_w <= 0:
        return []
    off = math.fmod(scroll_px, tile_w)
    if off < 0:
        off += tile_w
    return [-off + k * tile_w for k in range(int(view_w // tile_w) + 2)]


def hex_rgb(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def render_stage(st, layers, w, h, scroll):
    horizon = int(h * HORIZON_RATIO)
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)

    # 色帶天空（與 drawSkyBands 同邏輯：段頂比例 → 像素區間，最後一段到地平線）
    tops = [b["y"] for b in st["sky_bands"]]
    for i, b in enumerate(st["sky_bands"]):
        y0 = min(max(b["y"], 0.0), 1.0) * horizon
        nt = tops[i + 1] if i + 1 < len(tops) else 1.0
        y1 = min(max(nt, 0.0), 1.0) * horizon
        d.rectangle([0, y0, w, max(y1, y0)], fill=hex_rgb(b["color"]))

    # 遠景：far → near，每層單色平塗，底邊補在地平線上
    for L in layers:
        xs = [p[0] for p in L["points"]]
        hs = [p[1] for p in L["points"]]
        budget = L["height"] * horizon
        for x_off in skyline_tile_offsets(scroll, float(w), float(w)):
            top = skyline_top_edge(xs, hs, float(w), float(horizon), budget, x_off)
            if len(top) < 2:
                continue
            d.polygon([(top[0][0], horizon)] + top + [(top[-1][0], horizon)],
                      fill=hex_rgb(L["color"]))

    # 地面（與 stageGroundColor 同色）
    ground = (92, 64, 40) if st["side_theme"] == "desert_storm" else (28, 38, 46)
    d.rectangle([0, horizon, w, h], fill=ground)
    return img, horizon


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default="/tmp/skyline_preview.png")
    ap.add_argument("--scroll", type=float, default=0.0, help="模擬捲動偏移（px），用來檢查接縫")
    ap.add_argument("--size", default="640x180", help="每關區塊尺寸 WxH")
    args = ap.parse_args()

    w, h = (int(v) for v in args.size.lower().split("x"))
    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    tiles, labels = [], []
    for st in cfg["stages"]:
        layers = cfg.get("skyline", {}).get(st["side_theme"], [])
        img, horizon = render_stage(st, layers, w, h, args.scroll)
        tiles.append(img)
        names = " ".join(f'{L["name"]}:{L["height"]:.2f}' for L in layers)
        labels.append(f'{st["id"]}  {st["side_theme"]}  ({names})')

    out = Image.new("RGB", (w, h * len(tiles) + 22 * len(tiles)), (0, 0, 0))
    y = 0
    for img, label in zip(tiles, labels):
        out.paste(img, (0, y + 22))
        ImageDraw.Draw(out).text((4, y + 5), label, fill=(255, 255, 255))
        y += h + 22
    out.save(args.out)
    print(f"已輸出 {args.out}  ({out.size[0]}x{out.size[1]})  scroll={args.scroll}px")


if __name__ == "__main__":
    main()
