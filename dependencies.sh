#!/usr/bin/env bash
set -euo pipefail
# Print/check only; never invoke apt or request elevation implicitly.
case ${1:---check} in
 --check) missing=0; for tool in cmake g++ pkg-config; do if ! command -v "$tool" >/dev/null; then echo "Missing: $tool"; missing=1; fi; done
 pkg-config --exists x11 xcomposite xdamage xfixes xrender || { echo "Missing native compositor development libraries (X11, Composite, Damage, Fixes, Render)"; missing=1; }
 pkg-config --exists gl || echo "Optional: libgl-dev enables the native OpenGL backend."
 pkg-config --exists xrandr || echo "Optional: libxrandr-dev lets the compositor follow the monitor refresh rate (otherwise 60 Hz)."
 pkg-config --exists xcb || { echo 'Missing XCB development library'; missing=1; }
 pkg-config --exists xcb-cursor || { echo 'Missing libxcb-cursor-dev (window manager cursors)'; missing=1; }
 pkg-config --exists xcb-randr || { echo 'Missing libxcb-randr0-dev (window manager monitors)'; missing=1; }
pkg-config --exists xcb-xinput || { echo 'Missing libxcb-xinput-dev (Super key alone)'; missing=1; }
pkg-config --exists xcb-composite || { echo 'Missing libxcb-composite0-dev (window thumbnails)'; missing=1; }
pkg-config --exists xcb-render || { echo 'Missing libxcb-render0-dev (window thumbnails)'; missing=1; }
 pkg-config --exists xcb-screensaver || { echo 'Missing libxcb-screensaver0-dev (idle lock and suspend)'; missing=1; }
 pkg-config --exists xcb-xkb || { echo 'Missing libxcb-xkb-dev (keyboard layout indicator)'; missing=1; }
 pkg-config --exists xcb-xtest || echo 'Optional: libxcb-xtest0-dev enables the window-manager behaviour test.'
 pkg-config --exists polkit-agent-1 || { echo 'Missing libpolkit-agent-1-dev'; missing=1; }
 qt=0; for prefix in "${QT_PREFIX:-/opt/essora/qt6}" /usr; do for f in "$prefix"/lib/cmake/Qt6/Qt6Config.cmake "$prefix"/lib64/cmake/Qt6/Qt6Config.cmake "$prefix"/lib/*/cmake/Qt6/Qt6Config.cmake; do if [[ -f $f ]]; then printf 'Qt6 SDK: %s\n' "$f"; qt=1; fi; done; done
 ((qt)) || { echo 'Missing Qt6 development SDK'; missing=1; }
 mm=0; for prefix in "${QT_PREFIX:-/opt/essora/qt6}" /usr; do for f in "$prefix"/lib/cmake/Qt6Multimedia/Qt6MultimediaConfig.cmake "$prefix"/lib64/cmake/Qt6Multimedia/Qt6MultimediaConfig.cmake "$prefix"/lib/*/cmake/Qt6Multimedia/Qt6MultimediaConfig.cmake; do [[ ! -f $f ]] || mm=1; done; done
 ((mm)) || { echo 'Missing Qt6 Multimedia SDK (qt6-multimedia-dev on Debian)'; missing=1; }
sv=0; for prefix in "${QT_PREFIX:-/opt/essora/qt6}" /usr; do for f in "$prefix"/lib/cmake/Qt6Svg/Qt6SvgConfig.cmake "$prefix"/lib64/cmake/Qt6Svg/Qt6SvgConfig.cmake "$prefix"/lib/*/cmake/Qt6Svg/Qt6SvgConfig.cmake; do [[ ! -f $f ]] || sv=1; done; done
((sv)) || { echo 'Missing Qt6 Svg SDK (qt6-svg-dev on Debian): window decorations use it'; missing=1; }
 # dev36: lrelease compiles the translations (or configure with -DLUVAREK_TRANSLATIONS=OFF).
 lr=0; for f in "${QT_PREFIX:-/opt/essora/qt6}"/bin/lrelease /usr/lib/qt6/bin/lrelease "$(command -v lrelease-qt6 || true)"; do [[ -n $f && -x $f ]] && { printf 'lrelease: %s\n' "$f"; lr=1; break; }; done
 ((lr)) || { echo 'Missing lrelease (qt6-l10n-tools): it compiles the translations'; missing=1; }
 command -v rox-filer2-qt >/dev/null || echo 'Runtime: install ROX-Filer2-Qt separately (required for the desktop session; not bundled).'
 command -v ffmpeg >/dev/null || echo 'Optional runtime: install ffmpeg for screen recording; pulseaudio-utils enables system audio.'
 exit "$missing";;
 --debian) echo 'apt install build-essential cmake pkg-config libx11-dev libxcomposite-dev libxdamage-dev libxfixes-dev libxrender-dev libxrandr-dev libgl-dev libxcb1-dev libxcb-cursor-dev libxcb-randr0-dev libxcb-xinput-dev libxcb-composite0-dev libxcb-render0-dev libxcb-screensaver0-dev libxcb-xkb-dev libxcb-xtest0-dev libpolkit-agent-1-dev dpkg-dev qt6-base-dev qt6-multimedia-dev qt6-svg-dev qt6-l10n-tools qt6-qpa-plugins xvfb xauth xserver-xephyr dbus-daemon dbus-bin polkitd libglib2.0-bin';;
 *) echo 'Usage: ./dependencies.sh [--check|--debian]' >&2; exit 1;;
esac
