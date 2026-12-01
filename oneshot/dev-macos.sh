#!/usr/bin/env bash
# Build and run the Oneshot desktop app on macOS.
#
#   oneshot/dev-macos.sh deps                 # once: Homebrew packages
#   oneshot/dev-macos.sh build [ENV]          # ENV = local (default) | staging | prod
#   oneshot/dev-macos.sh run [ENV]            # run that build
#   oneshot/dev-macos.sh local                # start the local server too, then run the local build
#
# ENV picks the server the app talks to (oneshot/oneshot.cmake): local = `npm run dev` in
# ../oneshot-cloud, staging = the staging API, prod = production. Same as
# `cmake --preset oneshot-ENV && cmake --build --preset oneshot-ENV` on any OS.
#
# Environment for local and staging builds (developer tools; ignored by prod builds):
#   ONESHOT_API_URL   another server
#   ONESHOT_TOKEN     skip sign-in, e.g. dev:me:studio against the local server
#   ONESHOT_AUTORUN   send this prompt once at startup (scripted demos and tests)
set -euo pipefail
cd "$(dirname "$0")/.."
CMD=${1:-build}
ENV_NAME=${2:-local}
case "$ENV_NAME" in local|staging|prod) ;; *) echo "ENV must be local, staging or prod" >&2; exit 2;; esac
BUILD="build/oneshot-$ENV_NAME"
APP="$BUILD/src/Shotcut.app"
SERVER="$(cd .. && pwd)/oneshot-cloud"

build() {
  export HOMEBREW_PREFIX=${HOMEBREW_PREFIX:-$(brew --prefix)}
  cmake --preset "oneshot-$ENV_NAME"
  cmake --build --preset "oneshot-$ENV_NAME" -j "$(sysctl -n hw.ncpu)"
  # A build-tree bundle has no QML or data. Link them from the source tree, so QML edits
  # take effect on the next run without reinstalling. (Release bundles copy them instead.)
  R="$APP/Contents/Resources/shotcut"
  mkdir -p "$R"
  [ -e "$R/qml" ] || ln -s "$PWD/src/qml" "$R/qml"
  for d in filter-sets voices elements; do [ -e "$R/$d" ] || ln -s "$PWD/$d" "$R/$d"; done
  ln -sf "$BUILD/compile_commands.json" compile_commands.json
  echo "Built $APP ($ENV_NAME)"
}

case "$CMD" in
deps)
  brew install qt mlt fftw ffmpeg frei0r ninja pkgconf cmake
  ;;
build)
  build
  ;;
run)
  [ -x "$APP/Contents/MacOS/Shotcut" ] || build
  exec "$APP/Contents/MacOS/Shotcut"
  ;;
local)
  # Everything on this Mac: the local server (fake providers, no cloud) and the local build.
  ENV_NAME=local BUILD=build/oneshot-local APP=build/oneshot-local/src/Shotcut.app
  [ -x "$APP/Contents/MacOS/Shotcut" ] || build
  if ! curl -fsS http://localhost:8080/v1/health >/dev/null 2>&1; then
    [ -d "$SERVER/node_modules" ] || (cd "$SERVER" && npm install)
    (cd "$SERVER" && npm run dev > /tmp/oneshot-server.log 2>&1 &)
    for _ in $(seq 1 30); do curl -fsS http://localhost:8080/v1/health >/dev/null 2>&1 && break; sleep 1; done
    echo "Local server started (log: /tmp/oneshot-server.log)"
  fi
  exec "$APP/Contents/MacOS/Shotcut"
  ;;
*)
  echo "usage: $0 deps | build [local|staging|prod] | run [local|staging|prod] | local" >&2
  exit 2
  ;;
esac
