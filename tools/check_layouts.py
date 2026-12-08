#!/usr/bin/env python3
"""check_layouts.py -- is the data set complete for the layout the engine asks for?

    python3 tools/check_layouts.py [data root]

The engine renders at 854x480, so it reads the 854-wide menu layouts
(`hud_854.swf`, `mainmenu_854.swf`). The 960-wide pair is the other family it
can pick, and `data/menus/flash/` holds the alternates. This reports which of
them the data set has, their sizes, the stage size inside each SWF, and whether
`data/Res.array` still names them.
"""
import os
import sys
import zlib

ROOT = sys.argv[1] if len(sys.argv) > 1 else "gameloft/games/GloftR6HP"

WANTED = [
    ("854 family (the engine asks for this one)", "data/android/menu/hud_854.swf", "hud_854_swf"),
    ("854 family", "data/android/menu/mainmenu_854.swf", "mainmenu_854_swf"),
    ("960 family", "data/android/menu/HUD960.swf", "hud960_swf"),
    ("960 family", "data/android/menu/mainmenu960.swf", "mainmenu960_swf"),
    ("alternate", "data/menus/flash/HUD.swf", None),
    ("alternate", "data/menus/flash/mainmenu.swf", None),
]


def swf_stage(path):
    raw = open(path, "rb").read()
    sig = raw[:3].decode("latin1")
    body = zlib.decompress(raw[8:]) if sig == "CWS" else raw[8:]
    bits = "".join(format(b, "08b") for b in body[:16])
    n = int(bits[:5], 2)
    vals, p = [], 5
    for _ in range(4):
        v = int(bits[p:p + n], 2)
        if v & (1 << (n - 1)):
            v -= 1 << n
        vals.append(v)
        p += n
    return (vals[1] - vals[0]) / 20.0, (vals[3] - vals[2]) / 20.0


def main():
    res = os.path.join(ROOT, "data/Res.array")
    table = open(res, "rb").read() if os.path.exists(res) else b""
    print("data root: %s" % os.path.abspath(ROOT))
    print("%-42s %-12s %-11s %-9s %s" % ("file", "size", "stage", "in Res.array", "family"))
    ok = True
    for family, rel, key in WANTED:
        p = os.path.join(ROOT, rel)
        if not os.path.exists(p):
            print("%-42s %-12s %-11s %-9s %s" % (rel, "-", "-", "-", family + "  MISSING"))
            if key:
                ok = False
            continue
        try:
            w, h = swf_stage(p)
            stage = "%gx%g" % (w, h)
        except Exception as e:
            stage = "unreadable"
        named = "yes" if key and key.encode() in table else ("(n/a)" if not key else "NO")
        print("%-42s %-12d %-11s %-9s %s" % (rel, os.path.getsize(p), stage, named, family))
        if key and key.encode() not in table:
            ok = False
    print()
    print("the engine renders at 854x480, so the 854 family is the one it needs:", "PRESENT" if ok else "INCOMPLETE")


if __name__ == "__main__":
    main()
