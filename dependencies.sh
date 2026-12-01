#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# LUVAREK: build/test dependencies. No implicit privilege escalation.
# Default: check only. Installation requires --install and root.
set -euo pipefail

usage() {
    cat <<'HELP'
Usage: ./dependencies.sh [--check|--install|--dry-run|--essora|--debian|--void]
  --check     Check the compiler, libraries, Qt SDK and translation tools (default).
  --install   Install build/test dependencies for the detected distribution (root).
  --dry-run   Simulate installation without changing packages or refreshing indexes.
  --essora    Print the APT command for Essora's private Qt SDK.
  --debian    Print the APT command for native Qt6 on Debian/Devuan.
  --void      Print the XBPS command for native Qt6 on Void Linux.
QT_MODE=auto|system|essora and QT_PREFIX follow the same SDK selection as build.sh.
Edge TTS, Piper, eSpeak NG and ROX-Filer2-Qt are not installed by this script.
HELP
}

# Core build and Debian packaging; Xvfb is the X.Org package, not XLibre's variant.
# A PulseAudio server is optional: do not replace a PipeWire audio stack.
deb_build=(build-essential cmake pkg-config dpkg-dev python3
    libvulkan-dev libgl-dev libegl-dev libglvnd-dev libxkbcommon-dev
    libx11-dev libx11-xcb-dev libxcb1-dev libxcb-cursor-dev
    libxcb-randr0-dev libxcb-xinput-dev libxcb-composite0-dev libxcb-render0-dev
    libxcb-screensaver0-dev libxcb-xkb-dev libxcb-xtest0-dev libpolkit-agent-1-dev)
deb_qt=(qt6-base-dev qt6-multimedia-dev qt6-l10n-tools qt6-qpa-plugins libqt6svg6)
deb_tests=(xvfb xauth x11-utils x11-xserver-utils x11-xkb-utils dbus-daemon dbus-bin dbus-x11
    libglib2.0-bin polkitd libgtk-3-0t64 ffmpeg xdotool xterm imagemagick
    pulseaudio-utils xss-lock i3lock)
# Void libxcb-devel includes the Composite, RandR, Render, XInput, XKB,
# ScreenSaver and XTest headers; libX11-devel includes Xlib-xcb.
void_build=(base-devel cmake pkg-config python3 libX11-devel libxcb-devel
    xcb-util-cursor-devel libxkbcommon-devel MesaLib-devel vulkan-loader-devel polkit-devel)
void_qt=(qt6-base-devel qt6-multimedia-devel qt6-tools qt6-svg)
void_tests=(xorg-server-xvfb xvfb-run xauth xorg-server-xephyr xrandr xset setxkbmap
    dbus polkit gtk+3 ffmpeg xdotool xterm ImageMagick)

qt_config() {
    local prefix=$1 f
    for f in "$prefix"/lib/cmake/Qt6/Qt6Config.cmake \
             "$prefix"/lib64/cmake/Qt6/Qt6Config.cmake \
             "$prefix"/lib/*/cmake/Qt6/Qt6Config.cmake \
             "$prefix"/lib/qt6/lib/cmake/Qt6/Qt6Config.cmake; do
        if [[ -f $f ]]; then printf '%s\n' "$f"; return 0; fi
    done
    return 1
}
select_qt() {
    local mode=${QT_MODE:-auto}
    case "$mode" in auto|system|essora) ;; *) echo 'Invalid QT_MODE' >&2; return 1;; esac
    PREFIX=${QT_PREFIX:-}
    if [[ -n $PREFIX ]]; then
        if [[ $mode == system && $PREFIX != /usr || $mode == essora && $PREFIX != /opt/essora/qt6 ]]; then
            echo 'Conflicting QT_MODE and QT_PREFIX' >&2; return 1
        fi
    elif [[ $mode == essora ]] || { [[ $mode == auto ]] && qt_config /opt/essora/qt6 >/dev/null; }; then
        PREFIX=/opt/essora/qt6
    else
        PREFIX=/usr
    fi
}
print_cmd() { printf '%q ' "$@"; printf '\n'; }
check_deps() {
    local missing=0 tool module f lr='' config='' cmakedir component
    select_qt
    for tool in cmake g++ pkg-config; do
        command -v "$tool" >/dev/null || { echo "Missing tool: $tool"; missing=1; }
    done
    if command -v pkg-config >/dev/null; then
        for module in x11-xcb xcb xcb-cursor xcb-randr xcb-xinput xcb-composite xcb-render xcb-screensaver xcb-xkb xcb-xtest polkit-agent-1 vulkan gl egl; do
            pkg-config --exists "$module" || { echo "Missing development module: $module"; missing=1; }
        done
    fi
    if config=$(qt_config "$PREFIX"); then
        echo "Qt6 SDK: $config"
        cmakedir=$(dirname "$(dirname "$config")")
        for component in Core Gui Widgets DBus Network Multimedia MultimediaWidgets; do
            [[ -f $cmakedir/Qt6${component}/Qt6${component}Config.cmake ]] || { echo "Missing Qt6 component: $component"; missing=1; }
        done
    else
        echo "Missing Qt6 SDK in $PREFIX"; missing=1
    fi
    for f in "$PREFIX"/bin/lrelease-qt6 "$PREFIX"/bin/lrelease \
             "$PREFIX"/lib/qt6/bin/lrelease "$PREFIX"/lib/qt6/libexec/lrelease \
             "$PREFIX"/libexec/lrelease "$PREFIX"/lib64/qt6/bin/lrelease; do
        if [[ -x $f ]]; then lr=$f; break; fi
    done
    if [[ -z $lr ]]; then echo "Missing Qt6 lrelease in $PREFIX"; missing=1; else echo "lrelease: $lr"; fi
    for tool in Xvfb xvfb-run xauth Xephyr xrandr dbus-run-session gdbus python3 ffmpeg ffprobe xdotool xterm identify pulseaudio pactl xss-lock i3lock setxkbmap xset; do
        command -v "$tool" >/dev/null || echo "Test/runtime tool unavailable: $tool (some tests may be skipped or fail)"
    done
    if command -v Xvfb >/dev/null && command -v dpkg-query >/dev/null; then
        dpkg-query -S "$(command -v Xvfb)" 2>/dev/null || true
    fi
    command -v rox-filer2-qt >/dev/null || echo 'Runtime: install ROX-Filer2-Qt separately for the complete desktop.'
    command -v edge-tts >/dev/null || echo 'Optional runtime: Edge TTS is not installed.'
    if ((missing)); then echo 'Some build dependencies are missing.' >&2; else echo 'Build dependency checks passed.'; fi
    return "$missing"
}

# Avoid replacing a working XLibre Xephyr just to install the X.Org variant.
# Use X.Org Xvfb explicitly for the tests; never silently remove XLibre packages.
apt_packages() {
    packages=("${deb_build[@]}" "${deb_tests[@]}")
    if ! command -v Xephyr >/dev/null; then packages+=(xserver-xephyr); fi
    if [[ $1 == system ]]; then packages+=("${deb_qt[@]}"); fi
}
void_packages() {
    packages=("${void_build[@]}" "${void_tests[@]}")
    if [[ $1 == system ]]; then packages+=("${void_qt[@]}"); fi
}

case ${1:---check} in
    --check) check_deps ;;
    --essora) apt_packages private; print_cmd apt-get --no-remove install "${packages[@]}" ;;
    --debian) apt_packages system; print_cmd apt-get --no-remove install "${packages[@]}" ;;
    --void) void_packages system; print_cmd xbps-install -S "${packages[@]}" ;;
    --install|--dry-run)
        action=$1
        select_qt
        sdk=system
        if [[ $PREFIX != /usr ]]; then
            sdk=private
            qt_config "$PREFIX" >/dev/null || { echo "Install your Qt6 SDK in $PREFIX first." >&2; exit 1; }
        fi
        if [[ $action == --install && $EUID != 0 ]]; then
            echo 'Run --install as root. No automatic sudo is used.' >&2; exit 1
        fi
        echo "Selected Qt prefix: $PREFIX"
        if command -v xbps-install >/dev/null; then
            void_packages "$sdk"
            if [[ $action == --dry-run ]]; then
                xbps-install -n "${packages[@]}"
            else
                xbps-install -S "${packages[@]}"
                check_deps
            fi
        elif command -v apt-get >/dev/null && command -v dpkg-query >/dev/null; then
            apt_packages "$sdk"
            if [[ $action == --install ]]; then apt-get update; fi
            if ! simulation=$(LC_ALL=C apt-get -s --no-remove install "${packages[@]}" 2>&1); then
                printf '%s\n' "$simulation"
                echo 'APT simulation failed. No packages were installed.' >&2
                echo 'If XLibre Xvfb conflicts with X.Org Xvfb, review apt-get -s install xvfb separately.' >&2
                echo 'Do not remove the XLibre desktop server or force package versions.' >&2
                exit 1
            fi
            printf '%s\n' "$simulation"
            if grep -q '^Remv ' <<<"$simulation"; then
                echo 'APT proposes removing packages. Installation cancelled; review the transaction manually.' >&2
                exit 1
            fi
            if [[ $action == --install ]]; then
                apt-get --no-remove install "${packages[@]}"
                check_deps
            fi
        else
            echo 'Unsupported package manager. Install the dependencies for your distribution manually.' >&2
            exit 1
        fi ;;
    -h|--help) usage ;;
    *) usage >&2; exit 2 ;;
esac
