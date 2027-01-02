#!/usr/bin/env bash
set -euo pipefail

PROJ="$(cd "$(dirname "$0")/.." && pwd)"
WINE_BIN="${WINE_BIN:-/home/user/wine-stable/bin/wine64}"
export WINEPREFIX="${WINEPREFIX:-/home/user/.wine_sb8}"
export WINEDEBUG="${WINEDEBUG:--all}"
DEVKIT_UNIX="${W64DEVKIT:-/home/user/Doubao/chats/38462433489851138/.build/tools/w64tmp/w64devkit}"

to_win() { printf 'Z:%s' "${1//\//\\}"; }
WIN_PROJ="$(to_win "$PROJ")"
WIN_DEVKIT="$(to_win "$DEVKIT_UNIX")"
GXX="$WIN_DEVKIT\\bin\\g++.exe"
WINDRES="$WIN_DEVKIT\\bin\\windres.exe"

mkdir -p "$PROJ/build/obj" "$PROJ/dist"
if [ ! -f "$PROJ/build/app.res" ] || [ "$PROJ/assets/app.rc" -nt "$PROJ/build/app.res" ] || [ "$PROJ/assets/zero_wallpaper.ico" -nt "$PROJ/build/app.res" ]; then
  echo "[res] app.rc"
  "$WINE_BIN" "$WINDRES" -I "$WIN_PROJ\\src" -i "$WIN_PROJ\\assets\\app.rc" -o "$WIN_PROJ\\build\\app.res" -O coff 2>&1 | grep -v 'winemenubuilder.exe' || true
fi

FILES=(util http settings sources wallpaper updater ui_common update_dialog app main)
OBJS=()
for name in "${FILES[@]}"; do
  src="$PROJ/src/$name.cpp"
  obj="$PROJ/build/obj/$name.o"
  need=0
  if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then need=1; fi
  if [ -f "$obj" ] && [ -n "$(find "$PROJ/src" -maxdepth 1 -name '*.h' -newer "$obj" -print -quit)" ]; then need=1; fi
  if [ "$need" = 1 ]; then
    echo "[cc] $name.cpp"
    "$WINE_BIN" "$GXX" -std=c++17 -O1 -DUNICODE -D_UNICODE \
      -finput-charset=UTF-8 -fexec-charset=UTF-8 -fwide-exec-charset=UTF-16LE \
      -I"$WIN_PROJ\\src" -c "$WIN_PROJ\\src\\$name.cpp" -o "$WIN_PROJ\\build\\obj\\$name.o" \
      2>&1 | grep -v 'winemenubuilder.exe' || true
  fi
  OBJS+=("$WIN_PROJ\\build\\obj\\$name.o")
done

echo "[link] zero wallpaper.exe"
"$WINE_BIN" "$GXX" -std=c++17 -O1 -municode -mwindows -static -static-libgcc -static-libstdc++ \
  "${OBJS[@]}" "$WIN_PROJ\\build\\app.res" \
  -o "$WIN_PROJ\\dist\\zero wallpaper.exe" \
  -lwinhttp -lshlwapi -lgdiplus -lole32 -loleaut32 -luuid -lshell32 -luser32 -lgdi32 -ladvapi32 -lcomctl32 -ldwmapi -lbcrypt -lversion -lwinpthread \
  2>&1 | grep -v 'winemenubuilder.exe' || true

ls -lh "$PROJ/dist/zero wallpaper.exe"
file "$PROJ/dist/zero wallpaper.exe"
