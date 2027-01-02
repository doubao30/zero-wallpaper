#!/usr/bin/env bash
set -euo pipefail
PROJ="$(cd "$(dirname "$0")/.." && pwd)"
NSIS_ROOT="${NSIS_ROOT:-/home/user/Doubao/chats/38462244055229954/.build/nsis/root}"
export NSISDIR="${NSISDIR:-$NSIS_ROOT/usr/share/nsis}"
mkdir -p "$PROJ/dist/app"
cp "$PROJ/dist/zero wallpaper.exe" "$PROJ/dist/app/zero wallpaper.exe"
cd "$PROJ/packaging"
"$NSIS_ROOT/usr/bin/makensis" -V2 installer.nsi
ls -lh "$PROJ/dist/ZeroWallpaper_v1.1.0_Setup.exe"
