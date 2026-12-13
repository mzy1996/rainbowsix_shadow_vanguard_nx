#!/usr/bin/env python3
"""check_dkgl.py -- can this port's engine run on deko3d (dkgl32)?

    python3 tools/check_dkgl.py [dkgl32 dir]

The engine imports a set of `gl*` names (tools/imports_needed.txt). Mesa serves
all of them. dkgl32 serves OpenGL ES 3.x, so the GLES 1 fixed-function entry
points the engine's 2D path uses are the ones to count: what dkgl has is fine,
what it lacks is either a trivial OES alias or a fixed-function call that needs
a layer on top of ES 2.
"""
import os
import re
import subprocess
import sys

DKGL = sys.argv[1] if len(sys.argv) > 1 else "dkgl32"


def _nm():
    import shutil
    cands = []
    if os.environ.get("DEVKITARM"):
        cands.append(os.path.join(os.environ["DEVKITARM"], "bin", "arm-none-eabi-nm.exe"))
    cands.append(r"C:\devkitPro\devkitARM\bin\arm-none-eabi-nm.exe")
    cands.append(shutil.which("arm-none-eabi-nm") or "")
    for c in cands:
        if c and os.path.exists(c):
            return c
    sys.exit("arm-none-eabi-nm not found: set DEVKITARM")


NM = _nm()

# the OES names are plain aliases of the core ES 2/3 ones
ALIASES = {
    "glBindFramebufferOES": "glBindFramebuffer",
    "glBindRenderbufferOES": "glBindRenderbuffer",
    "glBlendEquationOES": "glBlendEquation",
    "glCheckFramebufferStatusOES": "glCheckFramebufferStatus",
    "glDeleteFramebuffersOES": "glDeleteFramebuffers",
    "glDeleteRenderbuffersOES": "glDeleteRenderbuffers",
    "glFramebufferRenderbufferOES": "glFramebufferRenderbuffer",
    "glFramebufferTexture2DOES": "glFramebufferTexture2D",
    "glGenFramebuffersOES": "glGenFramebuffers",
    "glGenRenderbuffersOES": "glGenRenderbuffers",
    "glGenerateMipmapOES": "glGenerateMipmap",
    "glRenderbufferStorageOES": "glRenderbufferStorage",
}


def engine_gl():
    out = []
    for line in open("tools/imports_needed.txt", encoding="utf-8"):
        name = line.split()[0]
        if name.startswith("gl") and name not in out:
            out.append(name)
    return out


def dkgl_symbols():
    lib = os.path.join(DKGL, "lib", "libdkgl.a")
    if not os.path.exists(lib):
        sys.exit("%s is missing: unzip a dkgl32 release into %s" % (lib, DKGL))
    txt = subprocess.check_output([NM, "-g", "--defined-only", lib], text=True, errors="replace")
    syms = set()
    for line in txt.splitlines():
        p = line.split()
        if len(p) >= 3 and p[1] in ("T", "W"):
            syms.add(p[2])
    return syms


def main():
    want = engine_gl()
    have = dkgl_symbols()
    missing = [n for n in want if n not in have]
    alias = [n for n in missing if n in ALIASES and ALIASES[n] in have]
    fixed = [n for n in missing if n not in alias]
    print("dkgl32: %s (%d gl* symbols)" % (DKGL, len([h for h in have if h.startswith("gl")])))
    print("the engine imports %d gl* names; dkgl has %d of them" % (len(want), len(want) - len(missing)))
    print("served by an OES alias: %d  -> %s" % (len(alias), ", ".join(sorted(alias)) or "-"))
    print("GLES 1 fixed-function calls dkgl has no answer for: %d" % len(fixed))
    for n in sorted(fixed):
        print("   ", n)
    print()
    if fixed:
        print("verdict: a GLES 1 -> ES 2 layer would have to provide those before the port can")
        print("         draw its 2D/menu path on deko3d. Mesa serves them today.")
    else:
        print("verdict: dkgl covers everything; PORT_GL=dkgl should link.")


if __name__ == "__main__":
    main()
