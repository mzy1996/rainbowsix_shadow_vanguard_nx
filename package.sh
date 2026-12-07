#!/bin/sh
# package.sh -- build both artifacts, verify them, and make the release zip.
#
#   ./package.sh          -> dist/rainbowsix_shadow_vanguard_nx_sd_v<version>.zip
#
# The zip carries the launcher NRO and the 32-bit program; the game's APK and
# its data are the player's and are not in it.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"

./build.sh
./launcher/build.sh

VERSION=${VERSION:-1.0.0}
mkdir -p dist
ZIP="dist/rainbowsix_shadow_vanguard_nx_sd_v$VERSION.zip"
rm -f "$ZIP"

# Keep the SD layout: /switch/rainbowsix_shadow_vanguard_nx/ holds the NRO, the APK and the data.
STAGE=$(mktemp -d)
mkdir -p "$STAGE/rainbowsix_shadow_vanguard_nx"
cp launcher/rainbowsix_shadow_vanguard_nx.nro "$STAGE/rainbowsix_shadow_vanguard_nx/"
cp dist/README.txt "$STAGE/rainbowsix_shadow_vanguard_nx/README.txt" 2>/dev/null || true
# The logo, when it has been built from the player's own video (tools/make_intro.py).
if [ -f LOGO.mjpeg ]; then
  cp LOGO.mjpeg "$STAGE/rainbowsix_shadow_vanguard_nx/LOGO.mjpeg"
fi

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
rm -rf "$STAGE"
ls -l "$ZIP"
