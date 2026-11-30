#!/usr/bin/env python3
"""由每關的 sky_top / sky_bot 產生 9 段「階梯色帶」並寫回 sky_bands。

為什麼從 sky_top / sky_bot 出發：
  地面、路面、霧、UI 面板的顏色都寫死在 main.cpp，是對著各關「原本的」天空調的。
  色帶若偏離原本的色相家族（例如夜空改成晴空），地平線就會出現硬接縫、跟 UI 打架。
  所以這裡只借 Mistria 的「技法」（9 段階梯、段厚不均、色相基本固定），不換各關的配色。

用法（從專案根目錄）：
  python3 tools/gen_sky_bands.py            # 寫回 assets/config/game_config.json
  python3 tools/gen_sky_bands.py --dry-run  # 只印出各關色帶與地平線/地面對照，不寫檔

要換配色：改各關的 sky_top / sky_bot（或在 OVERRIDES 指定色帶兩端），再重跑本腳本。
"""
import argparse
import colorsys
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_skyline import SKYLINE_DEPTH, shade   # 遠景顏色與本腳本共用同一套派生規則

CONFIG = Path(__file__).resolve().parent.parent / "assets" / "config" / "game_config.json"

# 段頂 y 比例：頂厚 → 中段薄 → 60–82% 主色段最長 → 地平線再提亮（docs/MISTRIA_STYLE_GUIDE.md §2）
BAND_TOPS = [0.0, 0.28, 0.40, 0.48, 0.54, 0.60, 0.82, 0.86, 0.89]

# 想偏離 sky_top/sky_bot 時才填：{stage_id: (頂端 hex, 地平線 hex)}
OVERRIDES: dict[str, tuple[str, str]] = {}

# 與 src/main.cpp drawOutRunRoadLUT 的 groundCol 一致，僅供 --dry-run 對照接縫用
def ground_rgb(side_theme: str) -> tuple[int, int, int]:
    return (92, 64, 40) if side_theme == "desert_storm" else (28, 38, 46)


def hex_to_rgb(h: str) -> tuple[int, int, int]:
    h = h.lstrip("#")
    return int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)


def rgb_to_hex(rgb: tuple[int, int, int]) -> str:
    return "#{:02X}{:02X}{:02X}".format(*rgb)


def to_hsv(rgb):
    return colorsys.rgb_to_hsv(*(c / 255.0 for c in rgb))


def from_hsv(h, s, v):
    return tuple(round(c * 255) for c in colorsys.hsv_to_rgb(h % 1.0, s, v))


def lerp_hue(h0: float, h1: float, t: float) -> float:
    """沿最短弧內插色相（0..1 環）。"""
    d = ((h1 - h0 + 0.5) % 1.0) - 0.5
    return (h0 + d * t) % 1.0


def make_bands(top_hex: str, bot_hex: str, n: int) -> list[str]:
    h0, s0, v0 = to_hsv(hex_to_rgb(top_hex))
    h1, s1, v1 = to_hsv(hex_to_rgb(bot_hex))
    out = []
    for i in range(n):
        t = i / (n - 1)
        out.append(rgb_to_hex(from_hsv(lerp_hue(h0, h1, t),
                                       s0 + (s1 - s0) * t,
                                       v0 + (v1 - v0) * t)))
    return out


def describe(hexs: list[str]) -> str:
    cells = []
    for hx in hexs:
        h, s, v = to_hsv(hex_to_rgb(hx))
        cells.append(f"{hx}(H{h*360:3.0f} S{s*100:2.0f} V{v*100:2.0f})")
    return "\n      ".join(cells)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dry-run", action="store_true", help="只印出結果，不寫檔")
    args = ap.parse_args()

    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    for st in cfg["stages"]:
        sid = st["id"]
        top, bot = OVERRIDES.get(sid, (st["sky_top"], st["sky_bot"]))
        colors = make_bands(top, bot, len(BAND_TOPS))
        st["sky_bands"] = [{"y": y, "color": c} for y, c in zip(BAND_TOPS, colors)]
        g = ground_rgb(st.get("side_theme", ""))
        print(f"{sid}  {top} → {bot}   地面 {rgb_to_hex(g)}")
        print("      " + describe(colors))

        # 遠景剪影的顏色跟著 sky_bot 走（幾何由 gen_skyline.py 負責，這裡只改色）
        theme = st.get("side_theme", "")
        for L in cfg.get("skyline", {}).get(theme, []):
            s_mul, v_mul = SKYLINE_DEPTH.get(L.get("name", ""), (1.0, 0.5))
            L["color"] = shade(bot, s_mul, v_mul)

    if args.dry_run:
        print("\n(dry-run：未寫檔)")
        return 0
    CONFIG.write_text(json.dumps(cfg, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"\n已寫回 {CONFIG}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
