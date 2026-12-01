#!/usr/bin/env bash
# Build, test and package the Matrix Rain Kodi add-on.
#
#   scripts/package-addon.sh
#
# 1. Builds the engine with its tests and the add-on (Release), runs both test suites.
# 2. Stages the installable add-on in dist/stage/screensaver.matrixrain/: addon.xml (from the build), the library it
#    names, resources/ and LICENSE.txt. This folder is the one definition of what the add-on consists of:
#    deploy-kodi.sh installs it, and the zip below is made from it.
# 3. Zips it to dist/screensaver.matrixrain-<version>.zip (the add-on folder at the zip root, as Kodi repositories
#    expect) and prints its sha256, which the PseudoTV repo's release.py pins.
#
# Must run on the target platform (64-bit ARM Linux, Kodi 21 dev-kit headers at KODI_INCLUDE_DIR).
# SPDX-License-Identifier: GPL-2.0-or-later

set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ADDON_ID="screensaver.matrixrain"
ADDON_SRC="$PROJECT_ROOT/kodi-addons/$ADDON_ID"
ADDON_BUILD="$ADDON_SRC/build"
CORE_BUILD="$PROJECT_ROOT/matrixrain_core/build"
DIST="$PROJECT_ROOT/dist"
STAGE="$DIST/stage/$ADDON_ID"

echo "== engine: build + tests"
cmake -S "$PROJECT_ROOT/matrixrain_core" -B "$CORE_BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -Dmatrixrain_core_BUILD_TESTS=ON > /dev/null
cmake --build "$CORE_BUILD"
ctest --test-dir "$CORE_BUILD" --output-on-failure

echo "== add-on: build + settings check"
cmake -S "$ADDON_SRC" -B "$ADDON_BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build "$ADDON_BUILD"
ctest --test-dir "$ADDON_BUILD" --output-on-failure

addon_attr() {  # addon_attr <addon.xml> <attribute of <addon>> | <attribute of the screensaver extension>
    python3 -I -c 'import sys, xml.etree.ElementTree as E
r = E.parse(sys.argv[1]).getroot()
v = r.get(sys.argv[2])
if v is None:
    ext = r.find("extension[@point=\"xbmc.ui.screensaver\"]")
    v = ext.get(sys.argv[2]) if ext is not None else None
print(v or "")' "$1" "$2"
}
VERSION="$(addon_attr "$ADDON_BUILD/addon.xml" version)"
LIBRARY="$(addon_attr "$ADDON_BUILD/addon.xml" library_linux)"
if [[ -z "$VERSION" || -z "$LIBRARY" || ! -f "$ADDON_BUILD/$LIBRARY" ]]; then
    echo "ERROR: $ADDON_BUILD/addon.xml: version '$VERSION', library '$LIBRARY' not found" >&2
    exit 1
fi

echo "== stage $ADDON_ID $VERSION"
rm -rf "$DIST/stage"
mkdir -p "$STAGE"
cp "$ADDON_BUILD/addon.xml" "$STAGE/addon.xml"
cp "$ADDON_BUILD/$LIBRARY" "$STAGE/"
chmod 0644 "$STAGE/$LIBRARY"  # Kodi dlopen()s it; no executable bit needed (addon-checker flags it)
cp "$ADDON_SRC/LICENSE.txt" "$STAGE/"
cp -r "$ADDON_SRC/resources" "$STAGE/"

ZIP="$DIST/$ADDON_ID-$VERSION.zip"
rm -f "$ZIP"
(cd "$DIST/stage" && python3 -I -c '
import sys, zipfile, pathlib
root = pathlib.Path(sys.argv[2])
with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED) as z:
    for p in sorted(root.rglob("*")):
        if p.is_file():
            z.write(p, p.as_posix())
' "$ZIP" "$ADDON_ID")

echo "== $ZIP"
echo "   size   $(stat -c %s "$ZIP") bytes"
echo "   sha256 $(sha256sum "$ZIP" | cut -d' ' -f1)"
