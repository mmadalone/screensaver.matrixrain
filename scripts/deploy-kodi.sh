#!/usr/bin/env bash
# Deploy the Matrix Rain Kodi binary screensaver addon.
# Local-only on madteevee — no SMB roundtrip per PLAN §0/2.
#
# Run from anywhere; resolves paths relative to its own location.
# SPDX-License-Identifier: GPL-2.0-or-later

set -euo pipefail

# Resolve to the matrix_screensaver/ project root.
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
ADDONS_SRC="$PROJECT_ROOT/kodi-addons"
BUILD_DIR="$ADDONS_SRC/screensaver.matrixrain/build"

KODI_ADDONS="$HOME/.kodi/addons"
SS_DEST="$KODI_ADDONS/screensaver.matrixrain"

mkdir -p "$KODI_ADDONS"

# ---------- screensaver.matrixrain (binary) ----------
if [[ ! -f "$BUILD_DIR/addon.xml" ]] || ! ls "$BUILD_DIR/screensaver.matrixrain.so"* &> /dev/null; then
    echo "ERROR: build artifacts missing. Run:" >&2
    echo "  cmake -B '$BUILD_DIR' -G Ninja '$ADDONS_SRC/screensaver.matrixrain'" >&2
    echo "  cmake --build '$BUILD_DIR'" >&2
    exit 1
fi

mkdir -p "$SS_DEST"
# Resources from source tree (settings.xml, language, fonts, icon, fanart).
rsync -a --delete-excluded \
      --exclude='build/' --exclude='*.in' --exclude='src/' --exclude='tools/' --exclude='CMakeLists.txt' \
      "$ADDONS_SRC/screensaver.matrixrain/" "$SS_DEST/"
# addon.xml + the .so it names (library_linux) from the CMake build dir. Only that one: the build dir can still hold
# the library of an older version, and rsync above has removed the old one from the destination.
LIBRARY="$(sed -n 's/.*library_linux="\([^"]*\)".*/\1/p' "$BUILD_DIR/addon.xml")"
if [[ -z "$LIBRARY" || ! -f "$BUILD_DIR/$LIBRARY" ]]; then
    echo "ERROR: $BUILD_DIR/addon.xml names no built library (got '$LIBRARY'). Rebuild." >&2
    exit 1
fi
cp "$BUILD_DIR/addon.xml" "$SS_DEST/addon.xml"
cp "$BUILD_DIR/$LIBRARY" "$SS_DEST/"

# ---------- nudge Kodi ----------
# kodi-send is not packaged on Debian trixie; fall back to suggesting a
# restart. Binary .so changes always require restart anyway (PLAN §12) — Kodi's
# dlopen cache won't pick up a new .so at the same path during a live session.
echo "Deployed:"
echo "  $SS_DEST"
echo ""
if command -v kodi-send &> /dev/null; then
    kodi-send -a 'UpdateLocalAddons'
    echo "Sent: UpdateLocalAddons"
    echo "Note: binary .so changes still need a full Kodi restart."
else
    echo "kodi-send not found. To pick up changes (Kodi runs as the system service 'kodi' on madteevee):"
    echo "  sudo systemctl restart kodi"
fi
