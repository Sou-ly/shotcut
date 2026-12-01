#!/usr/bin/env bash
# Package a Windows build into a self-contained folder and .zip. Run in an MSYS2 UCRT64 shell:
#
#   oneshot/package-windows.sh [ENV]      # ENV = prod (default) | staging; build it first
#
# Layout (what Shotcut and MLT expect on Windows): Oneshot.exe and every DLL it needs side by
# side, lib/mlt (modules), share/mlt (data), lib/frei0r-1, lib/qt6 (Qt plugins), share/shotcut
# (QML and data), plus melt.exe, ffmpeg.exe and ffprobe.exe for export.
# Signing (Authenticode) is a later step; see oneshot/README.md, "Releases".
set -euo pipefail
cd "$(dirname "$0")/.."
ENV_NAME=${1:-prod}
BUILD="build/oneshot-$ENV_NAME"
VERSION=$(cat "$BUILD/oneshot-version.txt" 2>/dev/null || cat oneshot/VERSION)
PREFIX=${MINGW_PREFIX:-/ucrt64}
SUFFIX=$([ "$ENV_NAME" = prod ] && echo "" || echo "-$ENV_NAME")
OUT=dist/Oneshot
ZIP="dist/Oneshot-$VERSION$SUFFIX-windows-x64.zip"

[ -f "$BUILD/src/shotcut.exe" ] || { echo "Build first: cmake --preset oneshot-$ENV_NAME && cmake --build --preset oneshot-$ENV_NAME" >&2; exit 1; }
echo "== Oneshot $VERSION ($ENV_NAME) → $OUT"
rm -rf "$OUT" && mkdir -p "$OUT/lib" "$OUT/share/shotcut"
cp "$BUILD/src/shotcut.exe" "$OUT/Oneshot.exe"
for exe in melt ffmpeg ffprobe; do cp "$PREFIX/bin/$exe.exe" "$OUT/"; done
cp -r "$PREFIX/lib/mlt" "$OUT/lib/mlt"
cp -r "$PREFIX/share/mlt" "$OUT/share/mlt"
[ -d "$PREFIX/lib/frei0r-1" ] && cp -r "$PREFIX/lib/frei0r-1" "$OUT/lib/frei0r-1"
rm -f "$OUT/lib/mlt/"libmltqt.dll "$OUT/lib/mlt/"libmltglaxnimate*.dll
cp -r src/qml "$OUT/share/shotcut/qml"
for d in filter-sets voices elements; do [ -d "$d" ] && cp -r "$d" "$OUT/share/shotcut/$d"; done

echo "== Qt"
windeployqt6 --qmldir src/qml --dir "$OUT" --plugindir "$OUT/lib/qt6" --no-translations --no-compiler-runtime "$OUT/Oneshot.exe"

echo "== DLLs from $PREFIX"
# Every DLL that any executable, MLT module or plugin loads from the MSYS2 prefix, side by side.
copy_deps() {
  ldd "$1" 2>/dev/null | awk '{print $3}' | grep -i "^$PREFIX/bin/" || true
}
for round in 1 2 3; do
  find "$OUT" -iname '*.exe' -o -iname '*.dll' | while read -r f; do copy_deps "$f"; done | sort -u | while read -r dll; do
    [ -f "$OUT/$(basename "$dll")" ] || cp "$dll" "$OUT/"
  done
done
echo "   $(ls "$OUT"/*.dll | wc -l) DLLs"

echo "== Zip"
rm -f "$ZIP"
(cd dist && zip -qr "$(basename "$ZIP")" Oneshot)
echo "$ZIP"
