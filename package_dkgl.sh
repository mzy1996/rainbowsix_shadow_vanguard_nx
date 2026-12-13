#!/bin/sh
# package_dkgl.sh -- the same port on deko3d (dkgl32) instead of Mesa.
#
#   ./package_dkgl.sh    -> dist/rainbowsix_shadow_vanguard_nx_sd_v<version>_dkgl.zip
#
# Experimental. dkgl32 serves OpenGL ES 3.x; the engine's 2D/menu path also
# calls 38 GLES 1 fixed-function entry points (tools/check_dkgl.py lists them),
# which the runtime resolves at load time rather than at link time, so the build
# succeeds and those calls land on the runtime's stand-ins. What that does to
# the menus is the thing to test on hardware.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"

[ -f dkgl32/lib/libdkgl.a ] || {
  echo "dkgl32/lib/libdkgl.a is missing: unzip a dkgl32 release into ./dkgl32"
  exit 1
}

make clean >/dev/null 2>&1 || true
PORT_GL=dkgl ./build.sh
./launcher/build.sh

VERSION=${VERSION:-1.0.1}
mkdir -p dist
ZIP="dist/rainbowsix_shadow_vanguard_nx_sd_v${VERSION}_dkgl.zip"
rm -f "$ZIP"

STAGE=$(mktemp -d)
mkdir -p "$STAGE/rainbowsix_shadow_vanguard_nx"
cp launcher/rainbowsix_shadow_vanguard_nx.nro "$STAGE/rainbowsix_shadow_vanguard_nx/"
cp dist/README.txt "$STAGE/rainbowsix_shadow_vanguard_nx/README.txt" 2>/dev/null || true
[ -f LOGO.mjpeg ] && cp LOGO.mjpeg "$STAGE/rainbowsix_shadow_vanguard_nx/LOGO.mjpeg"

PY=python3
command -v "$PY" >/dev/null 2>&1 || PY=python
"$PY" - "$STAGE" "$ZIP" <<'EOF'
import os, sys, zipfile
stage, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for root, _, files in os.walk(stage):
        for f in files:
            p = os.path.join(root, f)
            z.write(p, os.path.relpath(p, stage))
print('wrote', out)
EOF
