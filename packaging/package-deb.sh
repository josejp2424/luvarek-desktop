#!/usr/bin/env bash
# Two DEBs since dev22:
#   luvarek-desktop  (architecture-specific) all programs, Qt style plugin, menu data
#   luvarek-artwork  (architecture: all)     icon theme and GTK theme, data only
# luvarek-desktop only *recommends* luvarek-artwork and luvarek-artwork depends on
# nothing, so either can be installed first, alone, with EssDeb or dpkg -i.
# ROX remains a separate dependency.
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
BUILD=$(cd "${1:?Build directory required}" && pwd)
PREFIX=${2:-/usr}
VERSION=$(cat "$ROOT/VERSION")
# First version in which the artwork files left luvarek-desktop.
ARTWORK_SINCE='0.1.0~dev22'
command -v dpkg-shlibdeps >/dev/null || { echo 'Install dpkg-dev' >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
stage=$work/stage
art=$work/artwork
mkdir -p "$stage" "$art" "$work/debian" "$ROOT/output"
DESTDIR="$stage" cmake --install "$BUILD" --prefix /usr --component Unspecified
DESTDIR="$art" cmake --install "$BUILD" --prefix /usr --component artwork
[[ -n $(find "$art/usr" -type f -print -quit 2>/dev/null) ]] || { echo 'No artwork in install tree' >&2; exit 1; }
arch=$(dpkg --print-architecture)
cat > "$work/debian/control" <<CONTROL
Source: luvarek-desktop
Section: x11
Priority: optional
Maintainer: Essora Project
Standards-Version: 4.6.2

Package: luvarek-desktop
Architecture: any
Description: LUVAREK Desktop Environment
CONTROL
opts=(-O)
if [[ $PREFIX != /usr ]]; then
    if [[ $PREFIX != /opt/essora/qt6 ]]; then echo 'Custom SDK: use PACKAGE_DEB=0 unless using packaged Essora Qt.' >&2; exit 1; fi
    qtver=$(dpkg-query -W -f='${Version}' essora-qt6 2>/dev/null) || { echo 'Private Qt package essora-qt6 not registered; use PACKAGE_DEB=0.' >&2; exit 1; }
    opts+=(--ignore-missing-info)
    for d in "$PREFIX/lib" "$PREFIX/lib64" "$PREFIX/lib/$(gcc -dumpmachine)"; do [[ ! -d $d ]] || opts+=("-l$d"); done
    # The style plugin must match the SDK used for compilation.
    qtdep="essora-qt6 (= $qtver)"
else
    # The SVG image/icon-engine plugins are runtime-only: shlibdeps cannot see them,
    # and without them the panel, menu and switcher show no SVG icons.
    qtdep='qt6-qpa-plugins, libqt6svg6'
fi
elfs=()
while IFS= read -r -d '' file; do
    if [[ $(od -An -tx1 -N4 "$file" | tr -d ' \n') == 7f454c46 ]]; then elfs+=("$file"); fi
done < <(find "$stage" -type f -print0)
((${#elfs[@]})) || { echo 'No ELF binaries in install tree' >&2; exit 1; }
for name in luvarek-compositor luvarek-system-monitor luvarek-disk-probe luvarek-monitor-helper luvarek-studio luvarek-recorder luvarek-narrator luvarek-about luvarek-run luvarek-wm luvarek-menu luvarek-xdg luvarek-panel luvarek-session luvarek-autostart luvarek-logout luvarek-polkit luvarek-notifications startluvarek luvarek-test-session; do
    [[ -x $stage/usr/bin/$name ]] || { echo "Missing executable: $name" >&2; exit 1; }
done
out=$(cd "$work" && dpkg-shlibdeps "${opts[@]}" "${elfs[@]}")
deps=$(sed -n 's/^shlibs:Depends=//p' <<<"$out")
[[ -n $deps ]] || { echo 'Cannot determine ELF dependencies' >&2; exit 1; }
# Replace the obsolete dev8-dev10 split packages. Versioned virtual names
# preserve dependencies that other packages may declare on a component.
components=(core wm menu panel session polkit notifications themes narrator)
conflicts='' provides=''
for c in "${components[@]}"; do
    conflicts+="${conflicts:+, }luvarek-$c"
    if [[ $c == narrator ]]; then provides+="${provides:+, }luvarek-narrator (= 0.3.4)"; else provides+="${provides:+, }luvarek-$c (= $VERSION)"; fi
done
mkdir -p "$stage/DEBIAN" "$stage/usr/share/doc/luvarek-desktop"
install -m644 "$ROOT/LICENSE" "$stage/usr/share/doc/luvarek-desktop/copyright"
install -m644 "$ROOT/LICENSES.md" "$stage/usr/share/doc/luvarek-desktop/LICENSES.md"
install -m644 "$ROOT/README.md" "$stage/usr/share/doc/luvarek-desktop/README.md"
install -m644 "$ROOT/ABOUT.md" "$stage/usr/share/doc/luvarek-desktop/ABOUT.md"
install -m644 "$ROOT/ABOUT.es.md" "$stage/usr/share/doc/luvarek-desktop/ABOUT.es.md"
install -m644 "$ROOT/CHANGELOG.md" "$stage/usr/share/doc/luvarek-desktop/CHANGELOG.md"
install -m644 "$ROOT/compositor/README.md" "$stage/usr/share/doc/luvarek-desktop/COMPOSITOR.md"
cat > "$stage/DEBIAN/control" <<CONTROL
Package: luvarek-desktop
Version: $VERSION
Architecture: $arch
Section: x11
Priority: optional
Maintainer: Essora Project
Installed-Size: $(du -sk "$stage" | cut -f1)
Depends: $deps, $qtdep, dbus-daemon, dbus-bin, polkitd, rox-filer2-qt (>= 1.0.12)
Recommends: ffmpeg, luvarek-artwork, xsettingsd, x11-xserver-utils, xserver-xephyr, xauth, xdg-utils, ca-certificates, pulseaudio-utils, upower, brightnessctl, xss-lock, i3lock | xsecurelock, x11-xkb-utils
Provides: $provides
Conflicts: $conflicts
Replaces: $conflicts
Description: LUVAREK Desktop Environment by Essora Project
 Native Qt6/X11 desktop with window manager, compositor, panel, menu, session,
 authentication agent, notifications, autostart and Qt themes.
 Icon and GTK themes are in luvarek-artwork.
CONTROL
# dev28: the menu also follows `dpkg -i`. A file trigger on the applications folder fires
# whenever any package adds or removes a .desktop file there (apt, dpkg, Synaptic…), and
# the postinst asks every open Luvarek menu to rebuild, without opening it. noawait: other
# packages never wait for it.
cat > "$stage/DEBIAN/triggers" <<'TRIGGERS'
interest-noawait /usr/share/applications
TRIGGERS
# 0.1.6-dev9: luvarek-settingsd is started by luvarek-session. The old XDG autostart entry
# was a conffile, so dpkg would keep it after an upgrade: remove it the Debian way (an edited
# copy is kept as .dpkg-bak). luvarek-autostart ignores it anyway ("Managed by desktop").
RM_CONFFILE='dpkg-maintscript-helper rm_conffile /etc/xdg/autostart/luvarek-settingsd.desktop 0.1.6-dev9~ -- "$@"'
for script in preinst postrm; do
    printf '#!/bin/sh\nset -e\n%s\nexit 0\n' "$RM_CONFFILE" > "$stage/DEBIAN/$script"
    chmod 755 "$stage/DEBIAN/$script"
done
cat > "$stage/DEBIAN/postinst" <<POSTINST
#!/bin/sh
set -e
$RM_CONFFILE
case "\$1" in
    configure|triggered)
        if [ -x /usr/bin/luvarek-menu ]; then
            /usr/bin/luvarek-menu --update >/dev/null 2>&1 || true
        fi
        ;;
esac
exit 0
POSTINST
chmod 755 "$stage/DEBIAN/postinst"
roots=(usr); [[ -d $stage/etc ]] && roots+=(etc)
(cd "$stage" && find "${roots[@]}" -type f -print0 | sort -z | xargs -0 -r md5sum) > "$stage/DEBIAN/md5sums"
# dev26: files in /etc are conffiles, so a user's edit survives upgrades.
if [[ -d $stage/etc ]]; then (cd "$stage" && find etc -type f | sort | sed 's|^|/|') > "$stage/DEBIAN/conffiles"; fi

# Artwork. Replaces (without Breaks) lets it take over the files that
# luvarek-desktop 0.1.0~dev11..dev21 owned, in any installation order.
mkdir -p "$art/DEBIAN" "$art/usr/share/doc/luvarek-artwork"
install -m644 "$ROOT/packaging/artwork-copyright" "$art/usr/share/doc/luvarek-artwork/copyright"
cat > "$art/DEBIAN/control" <<CONTROL
Package: luvarek-artwork
Version: $VERSION
Architecture: all
Section: x11
Priority: optional
Maintainer: Essora Project
Installed-Size: $(du -sk "$art" | cut -f1)
Depends: librsvg2-common
Recommends: papirus-icon-theme
Suggests: luvarek-essora-theme
Replaces: luvarek-desktop (<< $ARTWORK_SINCE), luvarek-extra-themes (<< 3.0.0), luvarek-essence-cursor-themes (<= 1.0.0)
Breaks: luvarek-essence-cursor-themes (<= 1.0.0)
Description: LUVAREK desktop artwork: icons, GTK3 themes and global themes
 Neon-Luvarek icon and cursor theme, derived from Neon Icon Theme by Akrata
 (GPL-3.0), and the GTK3 themes Luvarek-Steel-Green and Luvarek-Outline,
 adw-gtk3 by Lassekongo83 and contributors (LGPL-2.1-or-later) recoloured
 with the same colours as the Luvarek Qt palettes.
 Neon-Luvarek provides colour application, device, file-type and folder icons
 and symbolic action/status icons; colour action and status icons are
 inherited from Papirus, hence the recommendation.
 Includes the eight global themes (Luvarek, the default, Marge, Ned,
 Aquarelle Dyno and its variants, Dark Teal Collection) that the
 luvarek-extra-themes package used to install, and Neon-Marge: Neon-Luvarek in
 Marge's colour, with white cursors (since 0.1.0~dev33). Since 0.1.0~dev34 the
 symbolic icons are light (#EDF1F6) in Neon-Luvarek and Marge's colour in
 Neon-Marge. Also includes the supplied Luvarek Dark Teal icons and
 Essora Outline Teal GTK theme (see licence notes before redistribution).
CONTROL
(cd "$art" && find usr -type f -print0 | sort -z | xargs -0 -r md5sum) > "$art/DEBIAN/md5sums"

filename="luvarek-desktop_${VERSION}_${arch}.deb"
artname="luvarek-artwork_${VERSION}_all.deb"
dpkg-deb --build --root-owner-group "$stage" "$work/$filename"
dpkg-deb --build --root-owner-group "$art" "$work/$artname"
dpkg-deb --info "$work/$filename" >/dev/null
dpkg-deb --info "$work/$artname" >/dev/null
# Never leave outdated Luvarek DEBs in output, where a user might click them.
# Keep unrelated packages (e.g. ROX) and move obsolete Luvarek artifacts aside.
for old in "$ROOT/output/"luvarek-{desktop,core,wm,menu,panel,session,polkit,notifications,themes,artwork}_*.deb; do
    [[ -f $old && $old != "$ROOT/output/$filename" && $old != "$ROOT/output/$artname" ]] || continue
    mkdir -p "$ROOT/output/archive"
    mv -f -- "$old" "$ROOT/output/archive/"
done
for f in "$filename" "$artname"; do
    cp -- "$work/$f" "$ROOT/output/$f.tmp"
    mv -f -- "$ROOT/output/$f.tmp" "$ROOT/output/$f"
done
printf '\nDEB: %s\nDEB: %s\nInstall both with ./install.sh, or open them with EssDeb in any order.\n' \
    "$ROOT/output/$filename" "$ROOT/output/$artname"
