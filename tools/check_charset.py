"""檢查 src/ 字串裡的非 ASCII 字元，是否真的能在遊戲中顯示。

兩道關卡都要過才算「能顯示」：
  1. 字集：字有出現在 game_config.json / leaderboard.json / ui_charset.txt（遊戲啟動時只把這些字交給 raylib 點陣化）
  2. 字型檔：字形真的存在於 assets/fonts/NotoSansTC-Bold.otf。這個檔是子集字型（約三千字），
     不是完整的 Noto Sans TC，所以字集有列、字型卻沒有時，畫面上那個字會直接消失。

用法（專案根目錄）：uv run python -I tools/check_charset.py .
結束碼 0 = 兩關都過；1 = 有缺字。字型檢查需要 fontTools，找不到時只做字集檢查並印出警告。
"""
import re, sys, pathlib

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")
FONT = root / "assets/fonts/NotoSansTC-Bold.otf"


def non_ascii(s):
    return {c for c in s if ord(c) > 0x7F}


have = set()
for p in ["assets/config/game_config.json", "assets/config/leaderboard.json", "assets/fonts/ui_charset.txt"]:
    f = root / p
    if f.exists():
        have |= non_ascii(f.read_text(encoding="utf-8"))

need = set()
for f in list(root.glob("src/**/*.cpp")) + list(root.glob("src/**/*.hpp")):
    for line in f.read_text(encoding="utf-8").splitlines():
        cut = line.index("//") if "//" in line else len(line)
        for m in re.finditer(r'"([^"\n]*)"', line[:cut]):
            need |= non_ascii(m.group(1))

missing_charset = sorted(need - have)

cmap = None
try:
    from fontTools.ttLib import TTFont
    cmap = TTFont(FONT, lazy=True).getBestCmap()
except Exception as e:  # fontTools 未安裝或字型檔讀不到
    print("警告：略過字型檔字形檢查（%s）" % e)
missing_font = sorted(c for c in need if cmap is not None and ord(c) not in cmap)

print("字集 have", len(have), "need", len(need), "缺", len(missing_charset), "".join(missing_charset))
if cmap is not None:
    print("字型 cmap", len(cmap), "缺", len(missing_font), "".join(missing_font))
sys.exit(1 if (missing_charset or missing_font) else 0)
