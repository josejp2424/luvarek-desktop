#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 0.1.4-41: regenerate the user guide screenshots (resources/manual/images/<lang>/) from a
# real Luvarek session running on private Xvfb servers, one per step and language.
#
# Requirements: Luvarek installed (luvarek-session and friends in PATH, data in
# /usr/share/luvarek), Xvfb, xdotool, feh, ImageMagick (import/convert), dbus-run-session,
# fonts for every language (e.g. fonts-noto-core, fonts-noto-cjk).
# Never touches your own display or configuration: every session has its own HOME.
#
# Usage: tools/manual-screenshots.sh [outdir] [lang ...]
#   default outdir: resources/manual/images ; default: all 12 languages, 3 at a time
# The menu shows sample entries (Essora application names with Neon-Luvarek icons) that only
# exist inside the temporary session; the guides say that the menu applications are examples.
set -uo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$here/resources/manual/images}; shift || true
langs=${*:-"en es pt fr de it ca hu ru ar ja zh"}
declare -A locale=([en]=en_US [es]=es_AR [pt]=pt_BR [fr]=fr_FR [de]=de_DE [it]=it_IT [ca]=ca_ES [hu]=hu_HU [ru]=ru_RU [ar]=ar_EG [ja]=ja_JP [zh]=zh_CN)
themes=/usr/share/luvarek/global-themes
for tool in Xvfb xdotool feh import convert dbus-run-session luvarek-session luvarek-config; do
    command -v "$tool" >/dev/null || { echo "missing: $tool" >&2; exit 1; }
done
work=$(mktemp -d /tmp/luvarek-shots.XXXX)
trap 'rm -rf "$work"' EXIT

# Sample applications for the menu (desktop entries + do-nothing executables).
mkdir -p "$work/sample/applications" "$work/sample/bin"
entry() { printf '[Desktop Entry]\nType=Application\nName=%s\nIcon=%s\nExec=true\nCategories=%s\n' "$2" "$3" "$4" > "$work/sample/applications/$1.desktop"; }
entry firefox "Essora Browser" firefox "Network;WebBrowser;"
entry rox-filer2-qt "ROX-Filer2" system-file-manager "System;FileManager;"
entry essora-office "Essora Office" libreoffice-writer "Office;"
entry essora-writer "Essora Writer" libreoffice-writer "Office;WordProcessor;"
entry essora-sheet "Essora Sheet" libreoffice-calc "Office;Spreadsheet;"
entry essora-slides "Essora Slides" libreoffice-impress "Office;Presentation;"
entry essora-paint "Essora Paint" gimp "Graphics;RasterGraphics;"
entry essora-store "Essora Store" system-software-install "System;PackageManager;"
entry essora-monitor "Essora Monitor" utilities-system-monitor "System;Monitor;"
entry essora-network "Essora Network" preferences-system-network "Settings;Network;"
entry essora-bluetooth "Essora Bluetooth" blueman "Settings;HardwareSettings;"
entry essoratg "EssoraTG" telegram "Network;InstantMessaging;"
entry essora-editor "Essora Editor" geany "Development;TextEditor;"
entry vlc "VLC" vlc "AudioVideo;Player;"
for b in firefox x-www-browser rox-filer2-qt essora-store essora-monitor essora-office essora-editor; do
    printf '#!/bin/sh\nexit 0\n' > "$work/sample/bin/$b"; chmod +x "$work/sample/bin/$b"
done

free_display() { for n in $(seq "$1" $(($1 + 60))); do [[ -e /tmp/.X11-unix/X$n || -e /tmp/.X$n-lock ]] || { echo "$n"; return; }; done; }

# start <dir> <locale> <conf>: a real first-login session; prints nothing, exports its env.
start() {
    local w=$1 loc=$2 conf=$3 d
    rm -rf "$w"; mkdir -p "$w/essora/.config/luvarek" "$w/essora/run" "$w/essora/.local/share"; chmod 700 "$w/essora/run"
    cp -r "$work/sample/applications" "$w/essora/.local/share/"
    printf '%b' "$conf" > "$w/essora/.config/luvarek/desktop.conf"
    d=$(free_display 300); Xvfb ":$d" -screen 0 1366x768x24 -nolisten tcp >/dev/null 2>&1 & echo $! > "$w/xvfb.pid"
    for _ in $(seq 50); do [[ -e /tmp/.X11-unix/X$d ]] && break; sleep 0.1; done
    export PATH="$work/sample/bin:$PATH" USER=essora LOGNAME=essora DISPLAY=":$d" HOME="$w/essora" \
           XDG_CONFIG_HOME="$w/essora/.config" XDG_DATA_HOME="$w/essora/.local/share" XDG_RUNTIME_DIR="$w/essora/run" \
           LANG="$loc.UTF-8" LANGUAGE="${loc%%_*}"
    dbus-run-session -- luvarek-session > "$w/session.log" 2>&1 &
    for _ in $(seq 60); do grep -q LUVAREK_MENU_READY "$w/session.log" && break; sleep 0.25; done
    # First login: apps started before the default global theme is applied use the fallback palette.
    for _ in $(seq 60); do grep -q "default theme: applied" "$w/session.log" && break; sleep 0.25; done
    sleep 2
    xdotool mousemove 1200 400            # away from the top-left hot corner (it opens the overview)
    feh --bg-fill "$themes/luvarek/wallpaper.jpg" 2>/dev/null
    sleep 1
}
# stop <dir>: everything with this session's runtime dir, then its X server.
stop() {
    local w=$1 p sig
    for sig in TERM KILL; do
        for p in /proc/[0-9]*; do
            { tr '\0' '\n' < "$p/environ"; } 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$w/essora/run" && kill -$sig "${p#/proc/}" 2>/dev/null
        done
        [[ $sig == TERM ]] && { sleep 0.5; kill "$(cat "$w/xvfb.pid")" 2>/dev/null; sleep 0.5; }
    done
}
config() { # config <dir> <page>: opens Luvarek Config, prints its client window id
    luvarek-config --page "$2" >/dev/null 2>&1 & echo $! > "$1/cfg.pid"; sleep 3
    local id; for _ in $(seq 40); do id=$(xdotool search --onlyvisible --name "Config" 2>/dev/null | tail -1); [[ -n $id ]] && break; sleep 0.25; done
    xdotool windowsize "$id" 960 660; sleep 0.3; xdotool windowmove "$id" 200 24; sleep 1.2; echo "$id"
}
crop() { # crop <png> <id> <out>: the window frame with its shadow, 640 px wide
    eval "$(xdotool getwindowgeometry --shell "$2")"
    local x=$((X - 16)) y=$((Y - 62)); ((x < 0)) && x=0; ((y < 0)) && y=0
    convert "$1" -crop $((WIDTH + 32))x$((HEIGHT + 78))+$x+$y +repage -resize 640x -strip -quality 86 "$3"
}
themed() { # themed <jpg>: the default theme's accent, not the fallback palette
    local lime teal
    lime=$(convert "$1" -fuzz 10% -fill white -opaque "#a1c124" -fill black +opaque white -format "%[fx:int(mean*100000)]" info:)
    teal=$(convert "$1" -fuzz 10% -fill white -opaque "#1e9ab0" -fill black +opaque white -format "%[fx:int(mean*100000)]" info:)
    ((teal > lime))
}

shoot() { # shoot <lang>
    local lang=$1 loc=${locale[$1]} w=$work/$1 o=$out/$1 id aq nd page name try
    mkdir -p "$o"
    # 1 and 3: desktop with the menu open; Panorama with windows on three workspaces.
    start "$w" "$loc" "[Compositor]\nEnabled=true\nBackend=xrender\nPanorama=true\n[Windows]\nDesktops=4\n"
    feh -g 520x330+700+90 -Z --title "Marge" "$themes/marge/preview.png" >/dev/null 2>&1 & sleep 1.5
    xdotool mousemove 40 743 click 1; sleep 2; import -window root "$w/menu.png"; xdotool key Escape; sleep 0.5
    convert "$w/menu.png" -crop 820x768+0+0 +repage -resize 640x -strip -quality 86 "$o/01-menu.jpg"
    feh -g 560x350+380+120 -Z --title "Aquarelle" "$themes/aquarelle-dyno/preview.png" >/dev/null 2>&1 & sleep 3
    aq=$(xdotool search --name "Aquarelle" | tail -1); xdotool set_desktop_for_window "$aq" 1; sleep 0.5
    feh -g 500x320+500+200 -Z --title "Ned" "$themes/ned/preview.png" >/dev/null 2>&1 & sleep 3
    nd=$(xdotool search --name "Ned" | tail -1); xdotool set_desktop_for_window "$nd" 2; sleep 0.5
    xdotool key super+w; sleep 3; import -window root "$w/overview.png"; xdotool key Escape; sleep 0.5
    convert "$w/overview.png" -resize 640x -strip -quality 86 "$o/03-overview.jpg"
    stop "$w"
    # 2, 4 and 6: Config pages.
    start "$w" "$loc" "[Compositor]\nEnabled=true\nBackend=opengl\nAnimations=true\nDuration=300\nOrbit=true\nFrost=true\n"
    for page in "panel 02-panel" "compositor 04-compositor" "shortcuts 06-shortcuts"; do
        set -- $page
        for try in 1 2 3; do
            id=$(config "$w" "$1"); import -window root "$w/c.png"; crop "$w/c.png" "$id" "$w/try.jpg"
            kill "$(cat "$w/cfg.pid")" 2>/dev/null; sleep 1
            if themed "$w/try.jpg"; then mv "$w/try.jpg" "$o/$2.jpg"; break; fi
            echo "$lang $2: fallback palette, retrying" >&2; sleep 2
        done
    done
    stop "$w"
    # 5: an explicit conflicting choice is repaired when Config opens, with its notice.
    start "$w" "$loc" "[Compositor]\nEnabled=true\nBackend=opengl\nOrbit=true\nPanorama=true\nUnredirectFullscreen=true\n"
    id=$(config "$w" compositor); sleep 1.5; import -window root "$w/n.png"
    convert "$w/n.png" -crop 1000x720+180+0 +repage -resize 640x -strip -quality 86 "$o/05-compatibility.jpg"
    stop "$w"
    echo "$lang: $(ls "$o" | wc -l) screenshots"
}
export -f shoot start stop config crop themed free_display entry
export work out themes
for lang in $langs; do echo "$lang"; done | xargs -P 3 -I{} bash -c "$(declare -p locale); shoot {}"
