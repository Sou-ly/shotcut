#!/usr/bin/env bash
# Package a built app into a self-contained, signed Oneshot.app and a .dmg:
#
#   oneshot/package-macos.sh [ENV]        # ENV = prod (default) | staging; build it first
#
# Copies QML and data, MLT's modules and data, and frei0r into the bundle, then lets
# macdeployqt copy Qt and every Homebrew library they need and rewrite the links. The app
# points MLT at its bundled copy at startup (Oneshot::useBundledMlt).
#
# Signing: with MACOS_SIGN_IDENTITY ("Developer ID Application: …") it signs with the
# hardened runtime; with APPLE_ID, APPLE_TEAM_ID and APPLE_APP_PASSWORD it also notarizes and
# staples. Without them the app is ad-hoc signed (runs on this Mac; others must right-click →
# Open). CI passes these from repository secrets (.github/workflows/oneshot-release.yml).
set -euo pipefail
cd "$(dirname "$0")/.."
ENV_NAME=${1:-prod}
BUILD="build/oneshot-$ENV_NAME"
VERSION=$(cat "$BUILD/oneshot-version.txt" 2>/dev/null || cat oneshot/VERSION)
BREW=${HOMEBREW_PREFIX:-$(brew --prefix)}
OUT=dist
APP="$OUT/Oneshot.app"
SUFFIX=$([ "$ENV_NAME" = prod ] && echo "" || echo "-$ENV_NAME")
DMG="$OUT/Oneshot-$VERSION$SUFFIX-macos-$(uname -m).dmg"

[ -x "$BUILD/src/Shotcut.app/Contents/MacOS/Shotcut" ] || { echo "Build first: oneshot/dev-macos.sh build $ENV_NAME" >&2; exit 1; }
echo "== Oneshot $VERSION ($ENV_NAME) → $APP"
# RESUME=1: keep an already deployed bundle and redo only the checks, Info.plist, signing and
# disk image (macdeployqt takes a long while with ~190 plugins).
if [ "${RESUME:-0}" != 1 ] || [ ! -d "$APP/Contents/Frameworks" ]; then
rm -rf "$APP" && mkdir -p "$OUT"
cp -R "$BUILD/src/Shotcut.app" "$APP"

# The build tree links QML and data from the source tree; a package needs real copies.
R="$APP/Contents/Resources/shotcut"
rm -rf "$R" && mkdir -p "$R"
for d in qml filter-sets voices elements; do
  src=$([ "$d" = qml ] && echo src/qml || echo "$d")
  [ -d "$src" ] && cp -R "$src" "$R/$d"
done

echo "== MLT and frei0r"
MLT_LIB=$(pkg-config --variable=libdir mlt-framework-7)
MLT_SHARE=$(pkg-config --variable=datadir mlt-framework-7 2>/dev/null || echo "$BREW/share")
mkdir -p "$APP/Contents/PlugIns" "$APP/Contents/Resources"
# -L: Homebrew's folders are symlinks into its Cellar; copy what they point at.
cp -RL "$MLT_LIB/mlt" "$APP/Contents/PlugIns/mlt"
cp -RL "$MLT_SHARE/mlt" "$APP/Contents/Resources/mlt"
[ -d "$BREW/lib/frei0r-1" ] && cp -RL "$BREW/lib/frei0r-1" "$APP/Contents/PlugIns/frei0r-1"
# Export and probing run these from the app's own folder (jobs/meltjob.cpp, ffmpegjob.cpp).
for exe in melt ffmpeg ffprobe; do cp -L "$BREW/bin/$exe" "$APP/Contents/MacOS/$exe"; done
# Modules Shotcut never loads (MLT_REPOSITORY_DENY) and would only drag in more libraries.
rm -f "$APP/Contents/PlugIns/mlt/"libmltqt.* "$APP/Contents/PlugIns/mlt/"libmltglaxnimate.*
chmod -R u+w "$APP"

PLUGIN_ARGS=()
while IFS= read -r f; do PLUGIN_ARGS+=("-executable=$f"); done < <(find "$APP/Contents/PlugIns/mlt" "$APP/Contents/PlugIns/frei0r-1" -type f \( -name '*.so' -o -name '*.dylib' \) 2>/dev/null)
for exe in melt ffmpeg ffprobe; do PLUGIN_ARGS+=("-executable=$APP/Contents/MacOS/$exe"); done

echo "== Qt and libraries (macdeployqt, ${#PLUGIN_ARGS[@]} plugins)"
"$BREW/opt/qt/bin/macdeployqt" "$APP" -qmldir=src/qml -always-overwrite "${PLUGIN_ARGS[@]}" 2>&1 | grep -v "^Log: " | grep -iv "warning.*rpath\|no such file or directory.*libmltqt" || true
fi

# macdeployqt rewrites links but keeps rpaths. A Homebrew rpath makes @rpath/… load Homebrew's
# copy (e.g. libmlt++ → libmlt), so the app ends up with two of everything. Point them inside.
echo "== rpaths"
FIXED=0
while IFS= read -r -d '' f; do
  rpaths=$(otool -l "$f" 2>/dev/null | awk '/LC_RPATH/{getline; getline; print $2}')
  echo "$rpaths" | grep -q "^$BREW/" || continue
  for r in $(echo "$rpaths" | grep "^$BREW/"); do install_name_tool -delete_rpath "$r" "$f" 2>/dev/null; done
  case "$f" in
    */Contents/Frameworks/*) inside=@loader_path ;;
    *) inside=@executable_path/../Frameworks ;;
  esac
  echo "$rpaths" | grep -qxF "$inside" || install_name_tool -add_rpath "$inside" "$f" 2>/dev/null
  FIXED=$((FIXED + 1))
done < <(find "$APP" -type f \( -perm -u+x -o -name '*.dylib' -o -name '*.so' \) -print0)
echo "   $FIXED file(s) pointed at the bundle"

# Anything still loading from Homebrew would break on a Mac without it. (A library's own
# install name, `otool -D`, may still say Homebrew; that is never used to load anything.)
LEFT=$(find "$APP" -type f \( -perm -u+x -o -name '*.dylib' -o -name '*.so' \) -print0 | while IFS= read -r -d '' f; do
  id=$(otool -D "$f" 2>/dev/null | sed -n 2p)
  otool -L "$f" 2>/dev/null | tail -n +2 | awk '{print $1}' | grep "^$BREW/" | grep -vxF "$id" | sed "s|^|$f -> |" || true
  otool -l "$f" 2>/dev/null | awk '/LC_RPATH/{getline; getline; print $2}' | grep "^$BREW/" | sed "s|^|$f rpath |" || true
done)
if [ -n "$LEFT" ]; then echo "$LEFT" | head -20; echo "Libraries still load from $BREW (above)." >&2; exit 1; fi
echo "   self-contained: nothing loads from $BREW"

echo "== Bundle info"
PLIST="$APP/Contents/Info.plist"
/usr/libexec/PlistBuddy -c "Set :CFBundleName Oneshot" "$PLIST" 2>/dev/null || /usr/libexec/PlistBuddy -c "Add :CFBundleName string Oneshot" "$PLIST"
/usr/libexec/PlistBuddy -c "Set :CFBundleDisplayName Oneshot" "$PLIST" 2>/dev/null || /usr/libexec/PlistBuddy -c "Add :CFBundleDisplayName string Oneshot" "$PLIST"
/usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier com.oneshot.app$SUFFIX" "$PLIST"
/usr/libexec/PlistBuddy -c "Set :CFBundleShortVersionString ${VERSION%%[-+]*}" "$PLIST"
/usr/libexec/PlistBuddy -c "Set :CFBundleVersion $VERSION" "$PLIST" 2>/dev/null || true

echo "== Sign"
if [ -n "${MACOS_SIGN_IDENTITY:-}" ]; then
  codesign --force --deep --options runtime --timestamp --sign "$MACOS_SIGN_IDENTITY" "$APP"
else
  codesign --force --deep --sign - "$APP"
  echo "   ad-hoc (set MACOS_SIGN_IDENTITY for a Developer ID signature)"
fi
codesign --verify --deep --strict "$APP" && echo "   signature ok"

echo "== Disk image"
rm -f "$DMG"
hdiutil create -volname "Oneshot" -srcfolder "$APP" -ov -format UDZO "$DMG" >/dev/null
if [ -n "${MACOS_SIGN_IDENTITY:-}" ] && [ -n "${APPLE_ID:-}" ]; then
  codesign --sign "$MACOS_SIGN_IDENTITY" --timestamp "$DMG"
  xcrun notarytool submit "$DMG" --apple-id "$APPLE_ID" --team-id "$APPLE_TEAM_ID" --password "$APPLE_APP_PASSWORD" --wait
  xcrun stapler staple "$DMG"
fi
echo "$DMG"
