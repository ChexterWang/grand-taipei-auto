#!/usr/bin/env python3
"""離線預覽各關的「色帶天空 + 遠景剪影 + 霧」，不用開遊戲就能調輪廓。

用 PIL 重現 main.cpp 的繪製順序（色帶 → far → mid → near → 地面 → 全畫面霧），
幾何與 src/render/BackgroundLayout.hpp 的純函式同式，所以形狀與遊戲內一致（捲動用固定偏移模擬）。

每關輸出兩塊：
  左：遊戲畫面（1280×720，地平線 215px），只裁上方 地平線+40px
  右：選關卡片 thumb（250×140，地平線 54%，tile 寬 = 250）——比 ~0.01 tile（2.5px）窄的細節會在這裡消失

用法（從專案根目錄）：
  python3 tools/preview_skyline.py                       # 輸出 /tmp/skyline_preview.png
  python3 tools/preview_skyline.py --out preview.png
  python3 tools/preview_skyline.py --scroll 400          # 用 400px 偏移檢查 tile 接縫
  python3 tools/preview_skyline.py --config old.json     # 預覽別份設定（前後對照用）
  python3 tools/preview_skyline.py --no-fog              # 不疊霧
"""
import argparse
import json
import math
from pathlib import Path

from PIL import Image, ImageDraw

CONFIG = Path(__file__).resolve().parent.parent / "assets" / "config" / "game_config.json"
GAME_W, GAME_H, GAME_HORIZON = 1280, 720, 215     # RoadGeometry 預設
THUMB_W, THUMB_H = 250, 140
THUMB_HORIZON = 0.54                               # kCardThumbHorizon
THUMB_ROAD_HALF = 0.38                             # kCardThumbRoadHalfBase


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


def ground_color(st):          # stageGroundColor
    return (92, 64, 40) if st["side_theme"] == "desert_storm" else (28, 38, 46)


def fog_rgba(st):              # stageFogColor（alpha 已含 visibility_fog）
    f = st.get("visibility_fog", 0.0)
    if st["side_theme"] == "desert_storm":
        return (180, 110, 45, int(f * 255))
    return (200, 220, 235, int(f * 180))


def draw_scene(st, layers, w, h, horizon, scroll, fog):
    """一個場景：色帶天空 → 遠景 → 地面（→ 全畫面霧）。回傳 RGB 影像。"""
    img = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(img)

    tops = [b["y"] for b in st["sky_bands"]]
    for i, b in enumerate(st["sky_bands"]):
        y0 = min(max(b["y"], 0.0), 1.0) * horizon
        nt = tops[i + 1] if i + 1 < len(tops) else 1.0
        y1 = min(max(nt, 0.0), 1.0) * horizon
        d.rectangle([0, y0, w, max(y1, y0)], fill=hex_rgb(b["color"]))

    for L in layers:
        xs = [p[0] for p in L["points"]]
        hs = [p[1] for p in L["points"]]
        budget = L["height"] * horizon
        sc = scroll * L["scroll_px_per_m"] / 0.30 if scroll else 0.0   # 讓各層以各自速度位移
        for x_off in skyline_tile_offsets(sc, float(w), float(w)):
            top = skyline_top_edge(xs, hs, float(w), float(horizon), budget, x_off)
            if len(top) < 2:
                continue
            d.polygon([(top[0][0], horizon)] + top + [(top[-1][0], horizon)], fill=hex_rgb(L["color"]))

    d.rectangle([0, horizon, w, h], fill=ground_color(st))
    return img, d


def render_game(st, layers, scroll, fog):
    img, _ = draw_scene(st, layers, GAME_W, GAME_H, GAME_HORIZON, scroll, fog)
    if fog:
        img = Image.alpha_composite(img, Image.new("RGBA", img.size, fog_rgba(st)))
    return img.crop((0, 0, GAME_W, GAME_HORIZON + 40)).convert("RGB")


def render_thumb(st, layers, scroll, fog):
    horizon = int(THUMB_H * THUMB_HORIZON)
    img, d = draw_scene(st, layers, THUMB_W, THUMB_H, horizon, scroll, fog)
    apex = (THUMB_W / 2, horizon)
    half = THUMB_W * THUMB_ROAD_HALF
    d.polygon([apex, (apex[0] - half, THUMB_H), (apex[0] + half, THUMB_H)], fill=hex_rgb(st["road_color"]))
    if fog:
        img = Image.alpha_composite(img, Image.new("RGBA", img.size, fog_rgba(st)))
    return img.convert("RGB")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default="/tmp/skyline_preview.png")
    ap.add_argument("--config", default=str(CONFIG), help="設定檔路徑（預設為專案的 game_config.json）")
    ap.add_argument("--scroll", type=float, default=0.0, help="模擬捲動偏移（px），用來檢查接縫")
    ap.add_argument("--no-fog", action="store_true", help="不疊 visibility_fog 的全畫面霧")
    args = ap.parse_args()

    cfg = json.loads(Path(args.config).read_text(encoding="utf-8"))
    rows = []
    for st in cfg["stages"]:
        layers = cfg.get("skyline", {}).get(st["side_theme"], [])
        names = " ".join(f'{L["name"]}:{L["height"]:.2f}' for L in layers)
        rows.append((f'{st["id"]}  {st["side_theme"]}  fog={st.get("visibility_fog", 0):.2f}  ({names})',
                     render_game(st, layers, args.scroll, not args.no_fog),
                     render_thumb(st, layers, args.scroll, not args.no_fog)))

    gap, label_h = 12, 20
    row_h = max(rows[0][1].height, THUMB_H) + label_h + gap
    out = Image.new("RGB", (GAME_W + gap + THUMB_W, row_h * len(rows)), (0, 0, 0))
    y = 0
    for label, game, thumb in rows:
        ImageDraw.Draw(out).text((4, y + 4), label, fill=(255, 255, 255))
        out.paste(game, (0, y + label_h))
        out.paste(thumb, (GAME_W + gap, y + label_h))
        y += row_h
    out.save(args.out)
    print(f"已輸出 {args.out}  ({out.size[0]}x{out.size[1]})  scroll={args.scroll}px  fog={'off' if args.no_fog else 'on'}")


if __name__ == "__main__":
    main()
