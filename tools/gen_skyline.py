#!/usr/bin/env python3
"""寫入各主題的遠景剪影層（skyline）到 assets/config/game_config.json。

與 gen_sky_bands.py 的分工：
  - 本腳本負責**幾何**（輪廓、捲動速度、高度預算）與層序。
  - **顏色**一律由該關 sky_bot 派生（見 layer_color），所以重跑 gen_sky_bands.py
    改配色時，遠景會跟著一起調，不會出現天空改了、山還是舊色的漂移。

輪廓怎麼來：
  每層先在「高度函數」上用幾個圖元疊出來（方塊、屋頂、圓頂、山峰、台北 101 層塔…，
  同一欄取最高者），再轉成折線點並簡化（RDP，誤差 0.6px）。不手打幾百個點，
  要改形狀就改下面的 build_* 函式。亂數一律固定 seed，所以重跑結果逐位元相同。

高度函數的限制（renderer 逐欄填到地平線）：
  - 沒有懸挑與鏤空。椰子樹冠（冠下會被填實，試過窄柱、尖葉冠、傘狀冠，全都像砲塔或針葉林）、
    窗格點陣都畫不出來。所以 stage 1 的近層用圓形闊葉樹冠，椰林/校園感靠中景建築撐；
    真要畫椰子得擴充 renderer（例如每個點多一個 bottom，允許懸空的層）。

設計規則（docs/MISTRIA_STYLE_GUIDE.md）：
  - 每層單色平塗、無描邊（規則 2）。近層明度設下限 0.19：這是本專案的取捨——指南只量到 Mistria 背景的暗色（V<0.18）
    比例是 0%、並未規定剪影的最低明度，但近層壓到 V 0.12~0.14 時會糊成黑色色塊、與地面分不開。
  - 越遠越淡、越近越飽（規則 4）：深度主要靠「飽和度」拉開，遠層再往霾色相偏一點（偏藍，沙漠偏塵黃）。
  - 高度預算 far 0.14~0.22 / mid 0.26~0.32 / near 0.22~0.40（佔天空高度比例），
    色帶天空仍佔畫面上半部 60% 以上，遠景只做壓邊。
  - 每層 tile 寬 = 畫面寬；首尾 h 一律相等（接縫處不會有台階）。
  - 沙漠（visibility_fog 0.35）只留兩層：霧太濃，畫三層只會變髒。

用法（從專案根目錄）：
  python3 tools/gen_skyline.py            # 寫回設定檔
  python3 tools/gen_skyline.py --dry-run  # 只印出各層高度/點數/顏色（含 HSV）與檢查結果
"""
import argparse
import colorsys
import json
import math
import random
import sys
from pathlib import Path

CONFIG = Path(__file__).resolve().parent.parent / "assets" / "config" / "game_config.json"

VIEW_W, SKY_H = 1280.0, 215.0   # 對應 RoadGeometry：viewport 寬、horizonY（px）
GRID = 2560                     # 光柵欄數（每欄 0.5px）
SIMPLIFY_PX = 0.6               # RDP 容許誤差（螢幕像素）

# ───────────────────────────── 顏色 ─────────────────────────────
# 霾色相（度）：遠層往這個色相靠攏。夜景偏藍；沙漠偏塵黃（stageFogColor 也是橘黃霧）。
HAZE_HUE = {
    "palms": 220.0,
    "neon_city": 235.0,
    "mountain_forest": 200.0,
    "desert_storm": 34.0,
}

# 深度由兩個錨點內插：far（t=0）與 near（t=1），mid 取 t=0.5。
# 錨點 = (飽和乘數, 明度乘數, 往霾色相靠攏的比例)；乘數都是對 sky_bot 而言。
# 規則 4：越遠越淡（S 低、V 近天空）、越近越飽（S>1）。
# 近層 V 下限 0.19，避免變成黑色色塊（本專案取捨；指南只量到 Mistria 背景暗色比例 0%，沒有規定剪影最低明度）。用內插而不是各自乘數，
# 是因為暗色關卡（stage 2/3，sky_bot V≈0.35）的 near 被下限抬高後，各自乘出來的 mid 會落到 near 底下、與它糊成一片。
DEPTH_T = {"far": 0.0, "mid": 0.5, "near": 1.0}
DEPTH_FAR = (0.62, 0.80, 0.30)
DEPTH_NEAR = (1.22, 0.42, 0.00)
NEAR_V_FLOOR = 0.19


def hex_to_rgb(h: str):
    h = h.lstrip("#")
    return int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)


def rgb_to_hex(rgb) -> str:
    return "#{:02X}{:02X}{:02X}".format(*rgb)


def hex_to_hsv(hex_color: str):
    r, g, b = hex_to_rgb(hex_color)
    return colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)


def nudge_hue(h: float, target_deg: float, frac: float) -> float:
    """沿最短弧把色相 h（0..1）往 target 推 frac。"""
    d = (((target_deg / 360.0) - h + 0.5) % 1.0) - 0.5
    return (h + d * frac) % 1.0


def layer_color(theme: str, name: str, sky_bot: str) -> str:
    """遠景層顏色。gen_sky_bands.py 重新配色時也呼叫這個，兩支腳本只有這一套規則。"""
    t = DEPTH_T.get(name, 0.5)
    h, s, v = hex_to_hsv(sky_bot)
    far = (min(1.0, s * DEPTH_FAR[0]), v * DEPTH_FAR[1], DEPTH_FAR[2])
    near = (min(1.0, s * DEPTH_NEAR[0]), max(v * DEPTH_NEAR[1], NEAR_V_FLOOR), DEPTH_NEAR[2])
    # 先把 near 錨點抬到下限，再內插：mid 才會落在 far 與「實際的」near 之間
    s_o, v_o, haze = (a + (b - a) * t for a, b in zip(far, near))
    h_o = nudge_hue(h, HAZE_HUE.get(theme, 220.0), haze)
    return rgb_to_hex(tuple(round(c * 255) for c in colorsys.hsv_to_rgb(h_o, s_o, v_o)))


# ───────────────────────────── 高度函數 ─────────────────────────────
class Profile:
    """周期性高度函數：GRID 欄，各圖元以 max 疊加。x 為 tile 內正規化位置（0..1，超出會繞回），h 為相對高度。"""

    def __init__(self, n: int = GRID):
        self.n = n
        self.h = [0.0] * n

    def fill(self, x0: float, x1: float, fn):
        i0 = int(round(x0 * self.n))
        span = max(1, int(round(x1 * self.n)) - i0)
        for k in range(span):
            v = fn((k + 0.5) / span)          # t ∈ (0,1)：段內位置
            i = (i0 + k) % self.n
            if v > self.h[i]:
                self.h[i] = v
        return self

    def base(self, h):                         # 整條底層（林下灌木、街廓底）
        return self.box(0.0, 1.0, h)

    def box(self, x0, x1, h):
        return self.fill(x0, x1, lambda t: h)

    def roof(self, x0, x1, eave, ridge):       # 牆到 eave，上面再疊斜屋頂到 ridge
        return self.fill(x0, x1, lambda t: eave + (ridge - eave) * (1 - abs(2 * t - 1)))

    def dome(self, xc, r, base, top):          # 半橢圓圓頂
        return self.fill(xc - r, xc + r,
                         lambda t: base + (top - base) * math.sqrt(max(0.0, 1 - (2 * t - 1) ** 2)))

    def bump(self, xc, hw, top, p=1.0):        # 平滑山峰；p<1 渾圓寬頂（火山錐），p>1 尖
        return self.fill(xc - hw, xc + hw, lambda t: top * (0.5 - 0.5 * math.cos(2 * math.pi * t)) ** p)

    def tri(self, xc, hw, top, base=0.0):
        return self.fill(xc - hw, xc + hw, lambda t: base + (top - base) * (1 - abs(2 * t - 1)))

    def mesa(self, xc, hw_base, hw_top, top):  # 平頂孤丘：陡側 + 平頂
        s = (hw_base - hw_top) / (2.0 * hw_base)

        def fn(t):
            if t < s:
                return top * (t / s)
            if t > 1 - s:
                return top * ((1 - t) / s)
            return top
        return self.fill(xc - hw_base, xc + hw_base, fn)

    def dune(self, xc, wl, wr, top):           # 沙丘：迎風坡長而緩（下凹上升）、背風坡短而陡（近直線），脊線偏尖
        self.fill(xc - wl, xc, lambda t: top * t ** 1.5)
        return self.fill(xc, xc + wr, lambda t: top * (1 - t))

    def edge_points(self):
        """欄中心取樣 + 兩端。首尾 h 取周期上縫的平均，保證 tile 接縫連續。"""
        n = self.n
        seam = 0.5 * (self.h[0] + self.h[-1])
        pts = [(0.0, seam)]
        pts += [((i + 0.5) / n, self.h[i]) for i in range(n)]
        pts.append((1.0, seam))
        return pts


def rdp(pts, eps):
    """Ramer–Douglas–Peucker（非遞迴）。pts 為 (x, y) 像素座標。"""
    n = len(pts)
    if n < 3:
        return list(pts)
    keep = [False] * n
    keep[0] = keep[-1] = True
    stack = [(0, n - 1)]
    while stack:
        a, b = stack.pop()
        ax, ay = pts[a]
        bx, by = pts[b]
        dx, dy = bx - ax, by - ay
        length = math.hypot(dx, dy)
        dmax, idx = -1.0, -1
        for i in range(a + 1, b):
            px, py = pts[i]
            d = abs(dy * (px - ax) - dx * (py - ay)) / length if length > 0 else math.hypot(px - ax, py - ay)
            if d > dmax:
                dmax, idx = d, i
        if dmax > eps:
            keep[idx] = True
            stack.append((a, idx))
            stack.append((idx, b))
    return [p for p, k in zip(pts, keep) if k]


# 深度 → 層內垂直重映射區間（佔該層 height 預算的比例）。
# 剪影資料只負責「形狀」，垂直位置由這裡統一控：地板壓低，近層的「谷」才會露出後面的層，
# 深度才讀得出來（地板太高會變成懸空厚板、近層把遠層整片吞掉）。
DEPTH_RANGE = {
    "far":  (0.15, 0.80),
    "mid":  (0.12, 0.90),
    "near": (0.10, 1.00),
}


def to_layer_points(prof: Profile, name: str, height: float):
    """高度函數 → 最終 JSON 點列：重映射到 DEPTH_RANGE、RDP 簡化、四捨五入。"""
    floor, ceil = DEPTH_RANGE.get(name, (0.10, 1.00))
    raw = prof.edge_points()
    lo = min(h for _, h in raw)
    hi = max(h for _, h in raw)
    span = hi - lo
    budget = height * SKY_H
    scaled = []
    for x, h in raw:
        t = 0.5 if span <= 0 else (h - lo) / span
        hh = floor + t * (ceil - floor)
        scaled.append((x * VIEW_W, hh * budget))       # 像素空間做簡化，誤差才有物理意義
    simp = rdp(scaled, SIMPLIFY_PX)
    out, seen = [], None
    for xp, yp in simp:
        pt = [round(xp / VIEW_W, 4), round(yp / budget, 4)]
        if pt != seen:
            out.append(pt)
            seen = pt
    return out


# ───────────────────────────── 各主題 ─────────────────────────────
def city_blocks(rng, p, hmin, hmax, wmin, wmax, gap_p, roof_p, sign_p, sign_up=(0.10, 0.18),
                x0=0.004, x1=0.975):
    """隨機街廓：方塊樓 + 屋頂加蓋/水塔 + 直式招牌（台灣街景的典型突出物）。"""
    x = x0 + rng.uniform(0.0, 0.008)
    while x < x1:
        if rng.random() < gap_p:
            x += rng.uniform(0.005, 0.012)
            continue
        w = min(rng.uniform(wmin, wmax), x1 + 0.015 - x)
        if w < wmin * 0.5:
            break
        h = rng.uniform(hmin, hmax)
        p.box(x, x + w, h)
        if rng.random() < roof_p:
            rw = w * rng.uniform(0.25, 0.45)
            rx = x + rng.uniform(0.05, 0.55) * (w - rw)
            p.box(rx, rx + rw, h + rng.uniform(0.04, 0.07))
        if rng.random() < sign_p:
            sw = 0.0065
            sx = x + (w - sw if rng.random() < 0.5 else 0.0)
            p.box(sx, sx + sw, h + rng.uniform(*sign_up))
        x += w + rng.uniform(0.0, 0.004)
    return p


def build_palms():
    """臺大校園（椰林大道）：盆地遠山 → 總圖式中央山牆 + 鐘樓 → 圓形闊葉樹冠帶。"""
    # far：台北盆地邊緣的遠山（從校園往北看得到陽明山系），平緩渾圓，露在樹冠與校舍之上
    far = Profile()
    for xc, hw, top in [(0.08, 0.18, 0.70), (0.30, 0.16, 0.45), (0.55, 0.20, 0.85), (0.80, 0.18, 1.00), (0.97, 0.14, 0.60)]:
        far.bump(xc, hw, top, p=0.9)

    # mid：校園地標。總圖式中央山牆（寬主體 + 三角山牆）、兩翼斜屋頂、右側鐘樓。
    # 高度要明顯高過近層樹冠（約 0.45），否則整組被擋住
    mid = Profile()
    mid.box(0.28, 0.64, 0.62)                      # 主體
    mid.roof(0.40, 0.52, 0.62, 0.88)               # 中央山牆
    mid.roof(0.15, 0.28, 0.50, 0.64)               # 左翼
    mid.roof(0.64, 0.77, 0.50, 0.64)               # 右翼
    mid.box(0.835, 0.875, 0.80)                    # 鐘樓身
    mid.roof(0.826, 0.884, 0.80, 1.00)             # 鐘樓錐頂

    # near：闊葉樹冠帶（榕樹/樟樹：圓頂、半徑不一、互相重疊），與 stage 3 的針葉尖頂區隔
    near = Profile()
    near.base(0.06)
    rng = random.Random(1303)
    xc = 0.0
    while xc < 1.02:
        near.dome(xc, rng.uniform(0.020, 0.038), 0.0, rng.uniform(0.28, 0.50))
        xc += rng.uniform(0.030, 0.055)
    for xc, r, top in [(0.095, 0.030, 0.68), (0.585, 0.034, 0.74), (0.93, 0.030, 0.66)]:   # 幾株特別大的老樹
        near.dome(xc, r, 0.0, top)
    return [("far", 0.30, 0.20, 0.26, far), ("mid", 0.70, 0.40, 0.34, mid), ("near", 1.40, 0.65, 0.22, near)]


def zone_blocks(seed, p, zones, **kw):
    """依區段給不同高度範圍的街廓。zones = [(x0, x1, hmin, hmax)]；其餘參數（寬度、屋頂、招牌機率）共用。"""
    for k, (x0, x1, hmin, hmax) in enumerate(zones):
        city_blocks(random.Random(seed + k), p, hmin, hmax, x0=x0, x1=x1, **kw)
    return p


def build_neon_city():
    """繁華都市（公館 / 羅斯福路）：遠方信義區高樓群 → 帶台北 101 的中景 → 粗大近景樓 + 直式招牌。

    兩簇遠方高樓群（x≈0.06~0.17 與 0.80~0.90）與 101（x=0.62）前面，中景/近景刻意壓低成「街廓視野走廊」，
    否則 far 與 101 會被近層整片擋住。"""
    # far：低矮街廓底 + 兩簇高樓群（最高的一層，這是 far 可見的來源）
    far = city_blocks(random.Random(2101), Profile(), 0.20, 0.42, 0.022, 0.045, 0.08, 0.35, 0.0)
    for xc, w, top in [(0.060, 0.016, 0.78), (0.095, 0.020, 1.00), (0.132, 0.015, 0.72), (0.165, 0.018, 0.88),
                       (0.795, 0.017, 0.76), (0.830, 0.021, 0.96), (0.868, 0.016, 0.82), (0.900, 0.014, 0.68)]:
        far.box(xc - w / 2, xc + w / 2, top)
        far.box(xc - w / 6, xc + w / 6, min(1.0, top + 0.07))      # 屋頂天線/機房

    # mid：街廓 + 101。高樓群與 101 前壓低
    mid = Profile()
    kw = dict(wmin=0.040, wmax=0.075, gap_p=0.06, roof_p=0.40, sign_p=0.10)
    zone_blocks(2200, mid, [(0.004, 0.045, 0.28, 0.56), (0.045, 0.19, 0.14, 0.26), (0.19, 0.585, 0.28, 0.56),
                            (0.655, 0.775, 0.28, 0.56), (0.775, 0.92, 0.14, 0.26), (0.92, 0.975, 0.28, 0.56)], **kw)
    # 台北 101：細長八節層塔（高寬比約 4:1，整體向上微收）+ 頂冠 + 塔尖
    mid.box(0.598, 0.642, 0.16)                    # 裙樓
    for k in range(8):
        hw = 0.0135 - 0.0013 * k
        mid.box(0.62 - hw, 0.62 + hw, 0.22 + 0.085 * (k + 1))
    mid.box(0.62 - 0.0040, 0.62 + 0.0040, 0.93)    # 頂冠
    mid.box(0.62 - 0.0016, 0.62 + 0.0016, 1.00)    # 塔尖

    # near：粗大樓 + 直式招牌（台灣街景的典型突出物）；高樓群與 101 前同樣壓低
    near = Profile()
    kw = dict(wmin=0.055, wmax=0.105, gap_p=0.04, roof_p=0.30)
    zone_blocks(2300, near, [(0.004, 0.045, 0.30, 0.78)], sign_p=0.45, sign_up=(0.12, 0.22), **kw)
    zone_blocks(2310, near, [(0.045, 0.19, 0.10, 0.20)], sign_p=0.0, **kw)
    zone_blocks(2320, near, [(0.19, 0.50, 0.30, 0.78)], sign_p=0.45, sign_up=(0.12, 0.22), **kw)
    zone_blocks(2330, near, [(0.50, 0.745, 0.10, 0.20)], sign_p=0.0, **kw)
    zone_blocks(2340, near, [(0.745, 0.78, 0.30, 0.78)], sign_p=0.45, sign_up=(0.12, 0.22), **kw)
    zone_blocks(2350, near, [(0.78, 0.92, 0.10, 0.20)], sign_p=0.0, **kw)
    zone_blocks(2360, near, [(0.92, 0.975, 0.30, 0.78)], sign_p=0.45, sign_up=(0.12, 0.22), **kw)
    return [("far", 0.30, 0.20, 0.34, far), ("mid", 0.70, 0.40, 0.40, mid), ("near", 1.40, 0.65, 0.40, near)]


def forest(rng, p, hmin, hmax, wmin, wmax, step_min, step_max):
    """針葉林線：寬度、間距、高度全部隨機（高度偏矮、偶有挺出的高杉），避免規律鋸齒。
    從縫外開始，繞回後首尾自然相接。"""
    x = -0.02
    while x < 1.02:
        p.tri(x, rng.uniform(wmin, wmax), hmin + (hmax - hmin) * rng.random() ** 1.7)
        x += rng.uniform(step_min, step_max)
    return p


def build_mountain_forest():
    """蜿蜒山林（北宜 / 陽明山）：渾圓火山錐 → 起伏稜線 → 針葉林線。"""
    far = Profile()
    for xc, hw, top in [(0.10, 0.20, 0.55), (0.33, 0.22, 1.00), (0.58, 0.18, 0.68), (0.80, 0.24, 0.86)]:
        far.bump(xc, hw, top, p=0.8)

    mid = Profile()
    rng = random.Random(3202)
    xc = 0.02
    while xc < 1.02:
        mid.bump(xc, rng.uniform(0.09, 0.17), rng.uniform(0.40, 1.00), p=1.0)
        xc += rng.uniform(0.11, 0.19)

    near = Profile()
    near.base(0.22)
    forest(random.Random(3303), near, 0.30, 1.00, 0.008, 0.020, 0.007, 0.020)
    return [("far", 0.30, 0.20, 0.30, far), ("mid", 0.70, 0.40, 0.25, mid), ("near", 1.40, 0.65, 0.34, near)]


def build_desert_storm():
    """狂野沙漠（末日沙塵暴）：遠處平頂孤丘（比沙丘高，才露得出來）→ 迎風緩坡、背風陡坡的沙丘。霧濃，只留兩層。"""
    far = Profile()
    far.base(0.08)
    for xc, hb, ht, top in [(0.10, 0.055, 0.030, 0.62), (0.27, 0.040, 0.016, 0.90), (0.45, 0.070, 0.042, 0.50),
                            (0.64, 0.050, 0.026, 1.00), (0.83, 0.060, 0.034, 0.70)]:
        far.mesa(xc, hb, ht, top)
        far.mesa(xc, hb * 1.5, ht * 1.9, top * 0.46)   # 階地：側坡中段的緩台

    near = Profile()
    for xc, wl, wr, top in [(0.15, 0.17, 0.045, 0.66), (0.34, 0.19, 0.05, 1.00), (0.53, 0.15, 0.04, 0.58),
                            (0.70, 0.17, 0.05, 0.86), (0.89, 0.16, 0.04, 0.72)]:
        near.dune(xc, wl, wr, top)
    return [("far", 0.30, 0.20, 0.30, far), ("near", 1.40, 0.65, 0.17, near)]


THEMES = {
    "palms": build_palms,
    "neon_city": build_neon_city,
    "mountain_forest": build_mountain_forest,
    "desert_storm": build_desert_storm,
}


# ───────────────────────────── 檢查 ─────────────────────────────
def check_layer(theme: str, L) -> list:
    """對應 ConfigLoader（≥2 點、非空顏色）與 skylineTopEdge/skylineFillTriangles 的假設。"""
    bad, tag = [], f"{theme}/{L['name']}"
    pts = L["points"]
    if len(pts) < 2:
        bad.append(f"{tag}: 少於 2 點")
        return bad
    xs, hs = [p[0] for p in pts], [p[1] for p in pts]
    if xs[0] != 0.0 or xs[-1] != 1.0:
        bad.append(f"{tag}: x 沒有涵蓋 0..1（{xs[0]}..{xs[-1]}），tile 會漏縫")
    if any(b < a for a, b in zip(xs, xs[1:])):
        bad.append(f"{tag}: x 非遞增")
    if any(not (0.0 <= h <= 1.0) for h in hs):
        bad.append(f"{tag}: h 超出 0..1")
    if abs(hs[0] - hs[-1]) > 1e-6:
        bad.append(f"{tag}: 起點 h={hs[0]} 終點 h={hs[-1]} 不相等（接縫台階）")
    if len(pts) > 600:
        bad.append(f"{tag}: {len(pts)} 點過多（調高 SIMPLIFY_PX 或減少隨機細節）")
    if not L["color"]:
        bad.append(f"{tag}: 沒有顏色")
    return bad


def check_depth(theme: str, layers) -> list:
    """遠 → 近，明度要遞減（至少差 0.03），近層 V ≥ 0.18（本專案取捨，見 NEAR_V_FLOOR）。"""
    bad = []
    vs = [(L["name"], hex_to_hsv(L["color"])[2]) for L in layers]
    for (n0, v0), (n1, v1) in zip(vs, vs[1:]):
        if v0 - v1 < 0.03:
            bad.append(f"{theme}: {n0}(V{v0:.2f}) → {n1}(V{v1:.2f}) 明度差不足 0.03，深度讀不出來")
    if vs and vs[-1][1] < 0.18:
        bad.append(f"{theme}: 近層 V{vs[-1][1]:.2f} < 0.18，會變黑色塊")
    return bad


def visibility(layers, cols: int = 1280):
    """各層「在該欄是最高輪廓」的欄位比例，以及整體最高輪廓（佔天空高度比例）。
    far 的比例 ≈ 0 代表整層被後面的層吞掉、白畫一層（第一版的缺陷）。"""
    def top_at(L, x):
        pts = L["points"]
        for (x0, h0), (x1, h1) in zip(pts, pts[1:]):
            if x0 <= x <= x1 and x1 > x0:
                return (h0 + (h1 - h0) * (x - x0) / (x1 - x0)) * L["height"]
        return pts[-1][1] * L["height"]
    share = {L["name"]: 0 for L in layers}
    peak = 0.0
    for i in range(cols):
        x = (i + 0.5) / cols
        t, name = max((top_at(L, x), L["name"]) for L in layers)
        share[name] += 1
        peak = max(peak, t)
    return {k: v / cols for k, v in share.items()}, peak


MIN_LAYER_SHARE = 0.08        # 每層至少要有 8% 的欄位是最高輪廓
MAX_SKYLINE_HEIGHT = 0.40     # 最高輪廓不超過天空高度 40%（色帶天空仍佔 60% 以上）


def check_visibility(theme: str, layers) -> list:
    bad = []
    share, peak = visibility(layers)
    for name, v in share.items():
        if v < MIN_LAYER_SHARE:
            bad.append(f"{theme}/{name}: 可見度 {v*100:.1f}% < {MIN_LAYER_SHARE*100:.0f}%，這層幾乎被擋住")
    if peak > MAX_SKYLINE_HEIGHT + 1e-6:
        bad.append(f"{theme}: 最高輪廓 {peak*100:.0f}% > {MAX_SKYLINE_HEIGHT*100:.0f}% 天空高度")
    return bad


def build_theme_layers(theme: str, sky_bot: str) -> list:
    out = []
    for name, scroll, curve, height, prof in THEMES[theme]():
        out.append({
            "name": name,
            "scroll_px_per_m": scroll,
            "curve_gain": curve,
            "height": height,
            "color": layer_color(theme, name, sky_bot),
            "points": to_layer_points(prof, name, height),
        })
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dry-run", action="store_true", help="只印出結果，不寫檔")
    args = ap.parse_args()

    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    skylines, problems = {}, []
    for st in cfg["stages"]:
        theme = st.get("side_theme", "")
        if theme not in THEMES:
            problems.append(f"{st['id']}: side_theme={theme!r} 沒有對應的遠景資料")
            continue
        layers = build_theme_layers(theme, st["sky_bot"])
        for L in layers:
            problems += check_layer(theme, L)
        problems += check_depth(theme, layers)
        problems += check_visibility(theme, layers)
        skylines[theme] = layers
        print(f"{st['id']}  {theme}  sky_bot={st['sky_bot']}  "
              f"(H{hex_to_hsv(st['sky_bot'])[0]*360:3.0f} S{hex_to_hsv(st['sky_bot'])[1]*100:2.0f} V{hex_to_hsv(st['sky_bot'])[2]*100:2.0f})")
        share, _ = visibility(layers)
        for L in layers:
            h, s, v = hex_to_hsv(L["color"])
            top_px = max(p[1] for p in L["points"]) * L["height"] * SKY_H
            print(f"    {L['name']:<5} {L['color']}  H{h*360:3.0f} S{s*100:3.0f} V{v*100:3.0f}   "
                  f"{len(L['points']):3d} 點  最高 {top_px:4.0f}px  可見 {share[L['name']]*100:4.1f}%")

    if problems:
        print("\n⚠ 問題：")
        for p in problems:
            print("  -", p)
    if args.dry_run:
        print("\n(dry-run：未寫檔)")
        return 1 if problems else 0
    if problems:
        print("\n有問題，未寫檔。")
        return 1
    cfg["skyline"] = skylines
    CONFIG.write_text(json.dumps(cfg, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"\n已寫回 {CONFIG}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
