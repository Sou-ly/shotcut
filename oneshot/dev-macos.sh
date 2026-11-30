#!/usr/bin/env bash
# Build and run the Oneshot desktop prototype on macOS against a local Oneshot server.
#
#   oneshot/dev-macos.sh deps     # once: Homebrew packages
#   oneshot/dev-macos.sh build    # configure + build into build/mac
#   oneshot/dev-macos.sh run      # run (start `npm run dev` in oneshot-cloud first)
#
# Environment, all optional:
#   ONESHOT_API_URL   server (default http://localhost:8080/v1)
#   ONESHOT_TOKEN     skip sign-in, e.g. dev:me:studio against the local server
#   ONESHOT_AUTORUN   send this prompt once at startup (scripted demos and tests)
set -euo pipefail
cd "$(dirname "$0")/.."
BUILD=build/mac
APP="$BUILD/src/Shotcut.app"

case "${1:-build}" in
deps)
  brew install qt mlt fftw ffmpeg frei0r ninja pkgconf cmake
  ;;
build)
  cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" -DSHOTCUT_ENABLE_LLAMA_SERVER=OFF \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DQT_NO_PRIVATE_MODULE_WARNING=ON
  cmake --build "$BUILD" -j "$(sysctl -n hw.ncpu)"
  # A build-tree bundle has no QML or data. Link them from the source tree, so QML edits
  # take effect on the next run without reinstalling.
  R="$APP/Contents/Resources/shotcut"
  mkdir -p "$R"
  [ -e "$R/qml" ] || ln -s "$PWD/src/qml" "$R/qml"
  for d in filter-sets voices elements; do [ -e "$R/$d" ] || ln -s "$PWD/$d" "$R/$d"; done
  ln -sf "$BUILD/compile_commands.json" compile_commands.json
  echo "Built $APP"
  ;;
run)
  if ! curl -fsS "${ONESHOT_API_URL:-http://localhost:8080/v1}/health" >/dev/null 2>&1; then
    echo "No Oneshot server at ${ONESHOT_API_URL:-http://localhost:8080/v1}."
    echo "Start one: (cd ../oneshot-cloud && npm run dev). The editor still runs without it."
  fi
  exec "$APP/Contents/MacOS/Shotcut"
  ;;
*)
  echo "usage: $0 deps|build|run" >&2
  exit 2
  ;;
esac
