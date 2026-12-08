#!/usr/bin/env python3
"""check_data.py -- is the data set complete, and which layouts does it hold?

    python3 tools/check_data.py [data root]

`data/Res.array` is the engine's resource table: pairs of path and key. Some of
those paths are loose files; the rest live inside the archives (`data/2d.zip`,
`data/3d.zip`, `data/3d_tga.zip`, `data/texts.zip`, `data/audio.zip`), whose
entries are named relative to the folder the zip stands for, or just by their
basename. This walks the table, resolves each path either way, and reports what
is really missing -- the question worth answering before a base APK is swapped.
"""
import os
import struct
import sys
import zipfile

ROOT = sys.argv[1] if len(sys.argv) > 1 else "gameloft/games/GloftR6HP"


def entries(path):
    d = open(path, "rb").read()
    i, out = 0, []
    while i + 4 <= len(d):
        ln = struct.unpack_from("<I", d, i)[0]
        if 1 <= ln <= 300 and i + 4 + ln <= len(d):
            s = d[i + 4:i + 4 + ln]
            if all(32 <= c < 127 for c in s):
                out.append(s.decode())
                i += 4 + ln
                continue
        i += 1
    return out


def main():
    ents = entries(os.path.join(ROOT, "data/Res.array"))
    paths = [e for i, e in enumerate(ents) if i % 2 == 0]
    print("data root: %s" % os.path.abspath(ROOT))
    print("resource table: %d pairs" % (len(ents) // 2))

    zips = {}
    for name in os.listdir(os.path.join(ROOT, "data")):
        if name.endswith(".zip"):
            z = zipfile.ZipFile(os.path.join(ROOT, "data", name))
            ns = [n.lower() for n in z.namelist()]
            zips["data/" + name[:-4]] = (z, set(ns), {n.rsplit("/", 1)[-1] for n in ns})
    print("archives: %s" % ", ".join(sorted(k + ".zip" for k in zips)))

    loose = archived = missing = 0
    missing_list = []
    for p in paths:
        if os.path.exists(os.path.join(ROOT, p)):
            loose += 1
            continue
        found = False
        for prefix, (z, names, bases) in zips.items():
            if p.startswith(prefix + "/"):
                rel = p[len(prefix) + 1:].lower()
                if rel in names or rel.rsplit("/", 1)[-1] in bases:
                    found = True
                    break
        if not found:
            # a texture's virtual path and the archive that holds it do not
            # always share a prefix: data/3d/**.tga lives in 3d_tga.zip, so the
            # basename is the reliable key
            base = p.rsplit("/", 1)[-1].lower()
            for _prefix, (_z, _names, bases) in zips.items():
                if base in bases:
                    found = True
                    break
        if found:
            archived += 1
        else:
            missing += 1
            missing_list.append(p)

    print("loose: %d   in the archives: %d   MISSING: %d" % (loose, archived, missing))
    for p in missing_list[:20]:
        print("  MISSING", p)
    if len(missing_list) > 20:
        print("  ... and %d more" % (len(missing_list) - 20))

    print()
    print("layout files in the table:")
    for p in paths:
        if p.lower().endswith(".swf"):
            ok = os.path.exists(os.path.join(ROOT, p))
            print("  %-42s %s" % (p, "present" if ok else "MISSING"))


if __name__ == "__main__":
    main()
