#!/usr/bin/env bash
# Build from source; no privilege escalation. Only --install invokes APT.
set -euo pipefail
INSTALL_AFTER=0
if [[ ${1:-} == --install ]]; then INSTALL_AFTER=1; shift; fi
if ((INSTALL_AFTER)); then
 [[ $EUID == 0 ]] || { echo "Run ./build.sh --install as root, or build first and run ./install.sh as root." >&2; exit 1; }
 [[ ${PACKAGE_DEB:-auto} != 0 ]] || { echo "--install requires Debian packaging." >&2; exit 1; }
fi
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
MODE=${QT_MODE:-auto}; PREFIX=${QT_PREFIX:-}; JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN || echo 2)}
[[ $JOBS =~ ^[1-9][0-9]*$ ]] || { echo 'Invalid JOBS' >&2; exit 1; }
case "$MODE" in auto|system|essora) ;; *) echo 'QT_MODE must be auto, system or essora' >&2; exit 1;; esac
if [[ -n $PREFIX && $MODE == system && $PREFIX != /usr || -n $PREFIX && $MODE == essora && $PREFIX != /opt/essora/qt6 ]]; then echo 'Conflicting QT_MODE and QT_PREFIX' >&2; exit 1; fi
if [[ -z $PREFIX ]]; then
 PREFIX=/usr
 if [[ $MODE == essora ]]; then PREFIX=/opt/essora/qt6; elif [[ $MODE == auto ]]; then
  for p in /opt/essora/qt6/lib/cmake/Qt6/Qt6Config.cmake /opt/essora/qt6/lib64/cmake/Qt6/Qt6Config.cmake /opt/essora/qt6/lib/*/cmake/Qt6/Qt6Config.cmake; do [[ ! -f $p ]] || { PREFIX=/opt/essora/qt6; break; }; done
 fi
fi
qtconfig=''; for f in "$PREFIX"/lib/cmake/Qt6/Qt6Config.cmake "$PREFIX"/lib64/cmake/Qt6/Qt6Config.cmake "$PREFIX"/lib/*/cmake/Qt6/Qt6Config.cmake "$PREFIX"/lib/qt6/lib/cmake/Qt6/Qt6Config.cmake; do if [[ -f $f ]]; then qtconfig=$f; break; fi; done
[[ -n $qtconfig ]] || { echo "Qt6 SDK not found in $PREFIX. Run ./dependencies.sh --check" >&2; exit 1; }
BUILD=${BUILD_DIR:-$ROOT/build-$(if [[ $PREFIX == /usr ]]; then echo system; else echo private; fi)}
mkdir -p -- "$BUILD"; BUILD=$(cd "$BUILD" && pwd)
if [[ -f $BUILD/.luvarek-qt && $(cat "$BUILD/.luvarek-qt") != "$qtconfig" ]]; then echo 'Qt SDK changed. Select a different BUILD_DIR.' >&2; exit 1; fi
printf '%s\n' "$qtconfig" > "$BUILD/.luvarek-qt"
args=(-DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr "-DQt6_DIR=$(dirname "$qtconfig")" "-DCMAKE_PREFIX_PATH=$PREFIX" -DLUVAREK_X11_TEST_ONLY=OFF -DBUILD_TESTING=ON)
if [[ $PREFIX != /usr ]]; then args+=("-DCMAKE_INSTALL_RPATH=$PREFIX/lib;$PREFIX/lib64;$PREFIX/lib/$(gcc -dumpmachine)"); fi
cmake -S "$ROOT" -B "$BUILD" "${args[@]}" "$@"
cmake --build "$BUILD" --parallel "$JOBS"
if command -v xvfb-run >/dev/null && command -v xauth >/dev/null; then
 ctest --test-dir "$BUILD" --output-on-failure
else
 ctest --test-dir "$BUILD" --output-on-failure -R '^qt-.*-smoke$'
fi
case ${PACKAGE_DEB:-auto} in
 1) "$ROOT/packaging/package-deb.sh" "$BUILD" "$PREFIX";;
 auto) if [[ -f /etc/debian_version ]] && command -v dpkg-deb >/dev/null; then "$ROOT/packaging/package-deb.sh" "$BUILD" "$PREFIX"; fi;;
 0) ;; *) echo 'PACKAGE_DEB must be auto, 0 or 1' >&2; exit 1;;
esac

if ((INSTALL_AFTER)); then
 exec "$ROOT/install.sh"
fi
