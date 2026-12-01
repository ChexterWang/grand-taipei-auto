"""產生後視鏡用的校警警車「正面」簡化素材：assets/sprites/obs_police_front.png（184x136，RGBA，透明底）。

形狀照 task_stage1-v2-html-mocks 裡的 POLICE_FRONT SVG（viewBox 100x76）逐一畫出：
藍色車身、白色車頂與深色擋風玻璃、紅與藍的警示燈、兩顆大燈、車牌（散熱格）、白色保險桿、兩顆輪子。
184x136 約是畫面上最大顯示尺寸（87x65）的 2 倍，縮小時不會糊；長寬比與舊素材 obs_police_pursuit.png 的 92x68 相同。

這是程式畫的簡化版；之後有手繪素材，直接用同一個檔名覆蓋即可，不用改程式。
用法（從專案根目錄）：
    uv run python -I tools/make_police_front.py
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parent.parent / "assets" / "sprites" / "obs_police_front.png"
W, H = 184, 136
SS = 4  # 超取樣倍率：先放大畫、再縮小，邊緣才會平滑
VB_W, VB_H = 100.0, 76.0


def main() -> int:
    img = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    sx, sy = W * SS / VB_W, H * SS / VB_H

    def box(x, y, w, h):
        return [x * sx, y * sy, (x + w) * sx - 1, (y + h) * sy - 1]

    def poly(points):
        return [(x * sx, y * sy) for x, y in points]

    # 車身
    d.rounded_rectangle(box(10, 30, 80, 34), radius=8 * sx, fill="#1d4ed8")
    # 車頂與擋風玻璃
    d.polygon(poly([(24, 30), (32, 12), (68, 12), (76, 30)]), fill="#e2e8f0")
    d.polygon(poly([(30, 29), (36, 15), (64, 15), (70, 29)]), fill="#0f172a")
    # 警示燈（左紅右藍）
    d.rectangle(box(34, 5, 16, 7), fill="#ef4444")
    d.rectangle(box(50, 5, 16, 7), fill="#38bdf8")
    # 大燈
    for cx in (24, 76):
        r = 6.5
        d.ellipse([(cx - r) * sx, (47 - r) * sy, (cx + r) * sx, (47 + r) * sy], fill="#fef9c3")
    # 散熱格（車牌位置）與保險桿
    d.rounded_rectangle(box(36, 44, 28, 11), radius=2 * sx, fill="#0f172a")
    d.rounded_rectangle(box(14, 58, 72, 6), radius=3 * sx, fill="#e2e8f0")
    # 輪子
    d.rounded_rectangle(box(12, 63, 12, 9), radius=2 * sx, fill="#111827")
    d.rounded_rectangle(box(76, 63, 12, 9), radius=2 * sx, fill="#111827")

    img = img.resize((W, H), Image.LANCZOS)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    img.save(OUT)
    print(f"saved {OUT} {img.size} mode={img.mode}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
