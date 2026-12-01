#!/usr/bin/env bash
# Install the Matrix Rain Kodi binary screensaver addon on this machine (madteevee).
#
#   scripts/deploy-kodi.sh            # installs what scripts/package-addon.sh staged
#
# Copies dist/stage/screensaver.matrixrain/ (built, tested and staged by package-addon.sh: addon.xml, the library it
# names, resources/, LICENSE.txt) to ~/.kodi/addons/screensaver.matrixrain/. Nothing else is installed, and files the
# stage does not have are removed from the destination. A new library only loads after a Kodi restart, which this
# script does not do.
# SPDX-License-Identifier: GPL-2.0-or-later

set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
STAGE="$PROJECT_ROOT/dist/stage/screensaver.matrixrain"
SS_DEST="$HOME/.kodi/addons/screensaver.matrixrain"

if [[ ! -f "$STAGE/addon.xml" ]]; then
    echo "ERROR: nothing staged at $STAGE. Run: scripts/package-addon.sh" >&2
    exit 1
fi

mkdir -p "$SS_DEST"
# --delete: the destination becomes the stage exactly. The library Kodi has loaded is unlinked, not overwritten in
# place (rsync writes a temporary file and renames it), so a running Kodi keeps its mapping.
rsync -a --delete "$STAGE/" "$SS_DEST/"

VERSION="$(python3 -I -c 'import sys, xml.etree.ElementTree as E; print(E.parse(sys.argv[1]).getroot().get("version"))' "$STAGE/addon.xml")"
echo "Deployed $VERSION to:"
echo "  $SS_DEST"
echo ""
echo "A new library only loads after a Kodi restart (Kodi runs as the system service 'kodi' on madteevee):"
echo "  sudo systemctl restart kodi"
