import re, sys, pathlib

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")

def cjk(s):
    return {c for c in s if ord(c) > 0x7F}

have = set()
for p in ["assets/config/game_config.json", "assets/config/leaderboard.json", "assets/fonts/ui_charset.txt"]:
    f = root / p
    if f.exists():
        have |= cjk(f.read_text(encoding="utf-8"))

need = set()
for f in list(root.glob("src/**/*.cpp")) + list(root.glob("src/**/*.hpp")):
    for line in f.read_text(encoding="utf-8").splitlines():
        cut = line.index("//") if "//" in line else len(line)
        for m in re.finditer(r'"([^"\n]*)"', line[:cut]):
            need |= cjk(m.group(1))

miss = sorted(need - have)
print("have", len(have), "need", len(need), "missing", len(miss))
print("".join(miss))
sys.exit(1 if miss else 0)
