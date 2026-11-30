"""從完整的 Noto Sans TC 可變字型，產生專案用的 Bold 子集字型。

用法（專案根目錄）：
    uv run python -I tools/build_font_subset.py <來源VF.ttf> <輸出.ttf> [舊字型.otf]

字元範圍（聯集）：
  - ASCII 可列印字元
  - Big5 第一級常用字（0xA440-0xC67E，共 5401 字）
  - Big5 標點與符號區（0xA140-0xA3BF：全形標點、箭頭、數學、方塊等）
  - 舊字型（若有提供）已有的所有字，確保改版後不會有字消失
流程：先對可變字型做子集（保留變化資料），再固定在 wght=700（Bold）。
Windows 內建來源：C:/Windows/Fonts/NotoSansTC-VF.ttf（SIL OFL 1.1）。
"""
import sys

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer


def big5_chars():
    out = set()
    # 常用字區 + 符號區；只收 Python big5 codec 能解的合法碼位
    ranges = [(0xA1, 0xA3), (0xA4, 0xC6)]
    for lead in range(ranges[0][0], ranges[1][1] + 1):
        for trail in list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF)):
            code = (lead << 8) | trail
            if 0xA3C0 <= code < 0xA440:  # 符號區與常用字區之間的保留碼位
                continue
            if code > 0xC67E:            # 常用字區到 0xC67E 為止
                continue
            try:
                out.add(bytes([lead, trail]).decode("big5"))
            except UnicodeDecodeError:
                pass
    return out


def main():
    src, dst = sys.argv[1], sys.argv[2]
    old = sys.argv[3] if len(sys.argv) > 3 else None

    chars = {chr(c) for c in range(0x20, 0x7F)} | big5_chars()
    if old:
        chars |= {chr(cp) for cp in TTFont(old, lazy=True).getBestCmap()}
    # 來源字型本來就沒有的字（舊字型裡的簡體字、罕用字，以及少數 Big5 符號）無法產生，直接略過並回報
    src_cmap = TTFont(src, lazy=True).getBestCmap()
    unavailable = {c for c in chars if ord(c) not in src_cmap}
    chars -= unavailable
    print("目標字數:", len(chars), "；來源字型沒有而略過:", len(unavailable))

    options = subset.Options()
    options.layout_features = []      # stb_truetype 不用 GSUB/GPOS，不需要
    options.hinting = False
    options.notdef_outline = True
    options.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]  # 保留版權與 OFL 授權說明
    options.drop_tables += ["BASE", "STAT", "vhea", "vmtx", "GDEF", "GPOS", "GSUB"]

    font = TTFont(src)
    subsetter = subset.Subsetter(options)
    subsetter.populate(unicodes=[ord(c) for c in chars])
    subsetter.subset(font)
    print("子集後 glyph 數:", font["maxp"].numGlyphs)

    bold = instancer.instantiateVariableFont(font, {"wght": 700}, inplace=False)

    # raylib（stb_truetype）用 hhea 的 ascent - descent 決定字級縮放。Windows 的 Noto Sans TC 是 1000/-200，
    # 專案原本的 Noto Sans CJK TC Bold 是 1160/-288，不對齊的話全畫面文字會放大約 20%、版面溢出。
    # 這裡固定成原本的數值，字形不變，畫面上的字級與垂直位置維持和改版前一致。
    bold["hhea"].ascent = 1160
    bold["hhea"].descent = -288
    bold["hhea"].lineGap = 0
    bold.save(dst)

    check = TTFont(dst, lazy=True).getBestCmap()
    missing = [c for c in chars if ord(c) not in check]
    print("輸出 cmap:", len(check), "目標字中字型沒有的:", len(missing), "".join(sorted(missing))[:60])


if __name__ == "__main__":
    main()
