"""檢查 src/ 字串裡的非 ASCII 字元，是否真的能在遊戲中顯示。

兩道關卡都要過才算「能顯示」：
  1. 字集：字有出現在 game_config.json / leaderboard.json / ui_charset.txt
     （遊戲啟動時只把這些字交給 raylib 點陣化，所以新字串一定要進其中一個）
  2. 字型檔：字形真的存在於 game_config.json 的 font.primary_ttf（預設 assets/fonts/NotoSansTC-Bold.ttf）。
     這個字型是約 7000 字的子集（Big5 常用字加符號），不是完整的 Noto Sans TC；
     字集有列、字型卻沒有時，畫面上那個字會直接消失。字型怎麼產生見 tools/build_font_subset.py。

用法（專案根目錄）：
    uv run python -I tools/check_charset.py .          只檢查
    uv run python -I tools/check_charset.py . --fix    字型有、只是沒進字集的字，自動補進 ui_charset.txt
結束碼 0 = 兩關都過；1 = 還有缺字。字型檢查需要 fontTools，找不到時只做字集檢查並印出警告。
"""
import json, re, sys, pathlib

args = [a for a in sys.argv[1:] if not a.startswith("--")]
fix = "--fix" in sys.argv[1:]
root = pathlib.Path(args[0] if args else ".")


def non_ascii(s):
    return {c for c in s if ord(c) > 0x7F}


def font_path():
    try:
        cfg = json.loads((root / "assets/config/game_config.json").read_text(encoding="utf-8"))
        return root / cfg["font"]["primary_ttf"]
    except Exception:
        return root / "assets/fonts/NotoSansTC-Bold.ttf"


CHARSET_FILE = root / "assets/fonts/ui_charset.txt"


def load_have():
    have = set()
    for p in ["assets/config/game_config.json", "assets/config/leaderboard.json", "assets/fonts/ui_charset.txt"]:
        f = root / p
        if f.exists():
            have |= non_ascii(f.read_text(encoding="utf-8"))
    return have


need = set()
for f in list(root.glob("src/**/*.cpp")) + list(root.glob("src/**/*.hpp")):
    for line in f.read_text(encoding="utf-8").splitlines():
        cut = line.index("//") if "//" in line else len(line)
        for m in re.finditer(r'"([^"\n]*)"', line[:cut]):
            need |= non_ascii(m.group(1))

cmap = None
try:
    from fontTools.ttLib import TTFont
    cmap = TTFont(font_path(), lazy=True).getBestCmap()
except Exception as e:  # fontTools 未安裝或字型檔讀不到
    print("警告：略過字型檔字形檢查（%s）" % e)

have = load_have()
missing_charset = sorted(need - have)

if fix and missing_charset:
    addable = [c for c in missing_charset if cmap is None or ord(c) in cmap]
    if addable:
        with CHARSET_FILE.open("a", encoding="utf-8", newline="") as fh:
            fh.write("".join(addable))
        print("已補進 ui_charset.txt：", "".join(addable))
        have = load_have()
        missing_charset = sorted(need - have)

missing_font = sorted(c for c in need if cmap is not None and ord(c) not in cmap)

print("字集 have", len(have), "need", len(need), "缺", len(missing_charset), "".join(missing_charset))
if cmap is not None:
    print("字型 cmap", len(cmap), "缺", len(missing_font), "".join(missing_font))
sys.exit(1 if (missing_charset or missing_font) else 0)
