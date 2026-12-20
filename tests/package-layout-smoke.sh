#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/source/packaging" "$tmp/build" "$tmp/tree/usr/bin" "$tmp/tree/usr/share/luvarek/menu" "$tmp/tree/usr/share/luvarek/themes" "$tmp/tree/usr/lib/luvarek/qt6-plugins/styles" "$tmp/tree/usr/share/xsessions" "$tmp/tree/usr/share/doc/luvarek-polkit/legacy"
cp "$root/packaging/package-deb.sh" "$tmp/source/packaging/"
cp "$root/packaging/artwork-copyright" "$tmp/source/packaging/"
cp "$root/LICENSE" "$root/LICENSES.md" "$root/VERSION" "$root/README.md" "$root/ABOUT.md" "$root/ABOUT.es.md" "$root/CHANGELOG.md" "$root/install.sh" "$tmp/source/"
mkdir -p "$tmp/source/compositor"
cp "$root/compositor/README.md" "$tmp/source/compositor/"
mkdir -p "$tmp/art/usr/share/icons/Neon-Luvarek" "$tmp/art/usr/share/themes/Luvarek-Outline" "$tmp/art/usr/share/themes/Luvarek-Steel-Green"
echo neon > "$tmp/art/usr/share/icons/Neon-Luvarek/index.theme"
echo gtk > "$tmp/art/usr/share/themes/Luvarek-Outline/index.theme"
echo gtk > "$tmp/art/usr/share/themes/Luvarek-Steel-Green/index.theme"
for n in luvarek-compositor luvarek-system-monitor luvarek-disk-probe luvarek-monitor-helper luvarek-studio luvarek-recorder luvarek-narrator luvarek-about luvarek-run luvarek-wm luvarek-menu luvarek-xdg luvarek-panel luvarek-session luvarek-autostart luvarek-logout luvarek-polkit luvarek-notifications luvarek-config luvarek-widgets; do cp /bin/true "$tmp/tree/usr/bin/$n"; done
for n in startluvarek luvarek-test-session; do printf '#!/bin/sh\nexit 0\n' > "$tmp/tree/usr/bin/$n"; chmod +x "$tmp/tree/usr/bin/$n"; done
for n in desktop.conf panel.conf README.md LICENSE menu/test themes/test; do touch "$tmp/tree/usr/share/luvarek/$n"; done
touch "$tmp/tree/usr/share/xsessions/luvarek.desktop" "$tmp/tree/usr/share/doc/luvarek-polkit/legacy/AUTHORS"
# Synthetic shared library for dpkg-shlibdeps; no real Qt/Polkit is being tested.
# Add a dependency to the dummy library so the packaging script can resolve it.
printf '#include <stdio.h>\nint sample(void){return puts("test");}\n' | cc -x c -shared -fPIC -o "$tmp/tree/usr/lib/luvarek/qt6-plugins/styles/libluvarek-steel-style.so" -
# Mimic CMake install components: programs (Unspecified) and artwork.
cat > "$tmp/build/cmake_install.cmake" <<CMAKE
if(NOT CMAKE_INSTALL_COMPONENT OR CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified")
  file(INSTALL DESTINATION "/usr" TYPE DIRECTORY USE_SOURCE_PERMISSIONS FILES "$tmp/tree/usr/")
endif()
if(NOT CMAKE_INSTALL_COMPONENT OR CMAKE_INSTALL_COMPONENT STREQUAL "artwork")
  file(INSTALL DESTINATION "/usr" TYPE DIRECTORY USE_SOURCE_PERMISSIONS FILES "$tmp/art/usr/")
endif()
CMAKE
# CI/container images may not have a dpkg database for the host libc.
# Stub only shlibdeps: this tests file ownership, metadata and actual dpkg-deb output,
# NOT real library dependencies. Production package-deb.sh always uses real shlibdeps.
mkdir "$tmp/tools"
cat > "$tmp/tools/dpkg-shlibdeps" <<'DEPS'
#!/bin/sh
printf 'shlibs:Depends=libc6\n'
DEPS
chmod +x "$tmp/tools/dpkg-shlibdeps"
PATH="$tmp/tools:$PATH" "$tmp/source/packaging/package-deb.sh" "$tmp/build" /usr
arch=$(dpkg --print-architecture)
version=$(cat "$root/VERSION")
file="$tmp/source/output/luvarek-desktop_${version}_${arch}.deb"
artfile="$tmp/source/output/luvarek-artwork_${version}_all.deb"
[[ -f $file && -f $artfile && $(find "$tmp/source/output" -maxdepth 1 -name '*.deb' | wc -l) == 2 ]]
[[ $(dpkg-deb -f "$artfile" Package) == luvarek-artwork && $(dpkg-deb -f "$artfile" Architecture) == all ]]
[[ $(dpkg-deb -f "$artfile" Version) == "$version" ]]
dpkg-deb -f "$artfile" Replaces | grep -q 'luvarek-desktop (<< 0.1.0~dev22)'
[[ -z $(dpkg-deb -f "$artfile" Depends) && -z $(dpkg-deb -f "$artfile" Breaks) ]]
dpkg-deb -f "$artfile" Recommends | grep -q papirus-icon-theme
dpkg-deb -f "$file" Recommends | grep -q luvarek-artwork
dpkg-deb -c "$artfile" | grep -q 'usr/share/icons/Neon-Luvarek/index.theme'
dpkg-deb -c "$artfile" | grep -q 'usr/share/doc/luvarek-artwork/copyright'
dpkg-deb -c "$artfile" | grep -q 'usr/share/themes/Luvarek-Outline/index.theme'
! dpkg-deb -c "$artfile" | grep -qi 'tokyo'
! dpkg-deb -c "$file" | grep -q 'usr/share/icons/'
! dpkg-deb -c "$file" | grep -q 'usr/share/themes/'
! dpkg-deb -c "$artfile" | grep -q 'usr/bin/'
[[ $(dpkg-deb -f "$file" Package) == luvarek-desktop ]]
[[ $(dpkg-deb -f "$file" Architecture) == "$arch" ]]
for c in core wm menu panel session polkit notifications themes; do
    for field in Provides Replaces Conflicts; do dpkg-deb -f "$file" "$field" | grep -q "luvarek-$c"; done
done
! dpkg-deb -f "$file" Depends | grep -q 'luvarek-'
dpkg-deb -f "$file" Depends | grep -q 'rox-filer2-qt'
# dev28: dpkg file trigger for the menu, and a postinst that never fails.
dpkg-deb -I "$file" triggers | grep -qx 'interest-noawait /usr/share/applications'
dpkg-deb -I "$file" postinst | grep -q 'luvarek-menu --update'
dpkg-deb -I "$file" postinst | grep -q 'triggered'
dpkg-deb -x "$file" "$tmp/new-tree"
for n in "$tmp/tree/usr/bin/"*; do cmp "$n" "$tmp/new-tree/usr/bin/${n##*/}"; done
# Check that stale packages cannot be mistaken for current output.
touch "$tmp/source/output/luvarek-wm_0.1.0~dev10_${arch}.deb" "$tmp/source/output/luvarek-artwork_0.1.0~dev0_all.deb" "$tmp/source/output/rox-filer2-qt_test_${arch}.deb"
PATH="$tmp/tools:$PATH" "$tmp/source/packaging/package-deb.sh" "$tmp/build" /usr >/dev/null
[[ -f $tmp/source/output/archive/luvarek-wm_0.1.0~dev10_${arch}.deb ]]
[[ -f $tmp/source/output/archive/luvarek-artwork_0.1.0~dev0_all.deb ]]
[[ -f $artfile ]]
[[ -f $tmp/source/output/rox-filer2-qt_test_${arch}.deb ]]
# All transactions are on a private dpkg root with synthetic runtime packages.
# Only the dev28 postinst runs, chrooted in the private root; no host packages are installed.
if (( EUID != 0 )); then echo 'Package layout passed; isolated dpkg transaction tests require root.'; exit 0; fi
mkdir -p "$tmp/old" "$tmp/lists/partial"
mkdeb() {
    local dir=$1 name=$2 ver=$3 deps=$4 payload=${5:-} pkgarch=${6:-$arch}
    local tree
    tree=$(mktemp -d "$tmp/p.XXXXXXXX")
    mkdir -p "$tree/DEBIAN"
    printf 'Package: %s\nVersion: %s\nArchitecture: %s\nMaintainer: Test\nDescription: synthetic migration fixture\n' "$name" "$ver" "$pkgarch" > "$tree/DEBIAN/control"
    [[ -z $deps ]] || printf 'Depends: %s\n' "$deps" >> "$tree/DEBIAN/control"
    if [[ $name == luvarek-* && $name != luvarek-desktop && $ver != 99.0 ]]; then
        printf 'Breaks: luvarek-desktop (<< %s)\nReplaces: luvarek-desktop (<< %s)\n' "$ver" "$ver" >> "$tree/DEBIAN/control"
    fi
    mkdir -p "$tree/usr/share/doc/$name"
    echo old > "$tree/usr/share/doc/$name/copyright"
    if [[ -n $payload ]]; then
        mkdir -p "$tree/usr/bin"
        echo old > "$tree/usr/bin/$payload"
    fi
    mkdir -p "$dir"
    dpkg-deb --build --root-owner-group "$tree" "$dir/$name.deb" >/dev/null
    rm -rf "$tree"
}
for dep in libc6 qt6-qpa-plugins libqt6svg6 dbus-daemon dbus-bin polkitd rox-filer2-qt; do mkdeb "$tmp/base" "$dep" 99.0 ''; done
# dev11-dev21: one DEB that also owned the icon theme.
dev21=$(mktemp -d "$tmp/p.XXXXXXXX")
mkdir -p "$dev21/DEBIAN" "$dev21/usr/share/icons/Neon-Luvarek" "$dev21/usr/share/icons/Luvarek-Retired-Test" "$dev21/usr/bin"
printf 'Package: luvarek-desktop\nVersion: 0.1.0~dev21\nArchitecture: %s\nMaintainer: Test\nDepends: rox-filer2-qt\nDescription: synthetic dev21\n' "$arch" > "$dev21/DEBIAN/control"
echo old > "$dev21/usr/share/icons/Neon-Luvarek/index.theme"
echo old > "$dev21/usr/share/icons/Luvarek-Retired-Test/index.theme"
echo old > "$dev21/usr/bin/luvarek-wm"
mkdir -p "$tmp/old/dev21"
dpkg-deb --build --root-owner-group "$dev21" "$tmp/old/dev21/luvarek-desktop.deb" >/dev/null
# dev22-dev23: two DEBs; the artwork package owned a retired GTK3 theme.
mkdeb "$tmp/old/dev23" luvarek-desktop 0.1.0~dev23 'rox-filer2-qt' luvarek-wm
art23=$(mktemp -d "$tmp/p.XXXXXXXX")
mkdir -p "$art23/DEBIAN" "$art23/usr/share/icons/Neon-Luvarek" "$art23/usr/share/themes/Luvarek-Retired-Test/gtk-3.0"
printf 'Package: luvarek-artwork\nVersion: 0.1.0~dev23\nArchitecture: all\nMaintainer: Test\nReplaces: luvarek-desktop (<< 0.1.0~dev22)\nDescription: synthetic dev23 artwork\n' > "$art23/DEBIAN/control"
echo old > "$art23/usr/share/icons/Neon-Luvarek/index.theme"
echo old > "$art23/usr/share/themes/Luvarek-Retired-Test/index.theme"
echo old > "$art23/usr/share/themes/Luvarek-Retired-Test/gtk-3.0/gtk.css"
dpkg-deb --build --root-owner-group "$art23" "$tmp/old/dev23/luvarek-artwork.deb" >/dev/null
# dev28: luvarek-desktop has a postinst (menu trigger). dpkg runs it chrooted in the
# private root, so give that root a shell and the C library it needs.
shell_in_root() {
    local f
    for f in /bin/sh $(ldd /bin/sh | grep -o '/[^ ]*'); do
        mkdir -p "$1$(dirname "$(readlink -f "$f")")" "$1$(dirname "$f")"
        cp -L "$f" "$1$f" 2>/dev/null || true
    done
}
for scenario in clean dev7 dev8 dev9 dev10 partial mixed dev21 dev23; do
    r="$tmp/root-$scenario"; mkdir -p "$r/var/lib/dpkg"; touch "$r/var/lib/dpkg/status"
    shell_in_root "$r"
    dpkg --root="$r" -i "$tmp/base/"*.deb >/dev/null 2>&1
    if [[ $scenario == dev21 ]]; then
        dpkg --root="$r" -i "$tmp/old/dev21/luvarek-desktop.deb" >/dev/null 2>&1
    elif [[ $scenario == dev23 ]]; then
        dpkg --root="$r" -i "$tmp/old/dev23/luvarek-desktop.deb" "$tmp/old/dev23/luvarek-artwork.deb" > "$tmp/old-dev23.log" 2>&1 || { cat "$tmp/old-dev23.log"; exit 1; }
        [[ -e $r/usr/share/themes/Luvarek-Retired-Test/index.theme ]]
    elif [[ $scenario == dev7 ]]; then
        mkdeb "$tmp/old/$scenario" luvarek-desktop 0.1.0~dev7 '' luvarek-wm
        dpkg --root="$r" -i "$tmp/old/$scenario/luvarek-desktop.deb" >/dev/null 2>&1
    elif [[ $scenario != clean ]]; then
        old=$scenario; [[ $scenario != partial && $scenario != mixed ]] || old=dev10
        ver="0.1.0~$old"; dir="$tmp/old/$scenario"; core="luvarek-core (>= $ver)"
        mkdeb "$dir" luvarek-core "$ver" '' luvarek-run
        mkdeb "$dir" luvarek-wm "$ver" "$core" luvarek-wm
        mkdeb "$dir" luvarek-menu "$ver" "$core" luvarek-menu
        mkdeb "$dir" luvarek-panel "$ver" "$core, luvarek-menu (>= $ver)" luvarek-panel
        mkdeb "$dir" luvarek-session "$ver" "$core, luvarek-wm (>= $ver), luvarek-menu (>= $ver)" luvarek-session
        mkdeb "$dir" luvarek-polkit "$ver" "$core, polkitd" luvarek-polkit
        mkdeb "$dir" luvarek-notifications "$ver" "$core" luvarek-notifications
        mkdeb "$dir" luvarek-themes "$ver" "$core"
        meta=''; for c in core wm menu panel session polkit notifications themes; do meta+="${meta:+, }luvarek-$c (>= $ver)"; done
        mkdeb "$dir" luvarek-desktop "$ver" "$meta, rox-filer2-qt (>= 1.0.12)" '' all
        if [[ $scenario == partial ]]; then
            # Screenshot-like state: dev10 session/metapackage failed to configure,
            # other components missing. Install core, then unpack just two packages.
            dpkg --root="$r" -i "$dir/luvarek-core.deb" >/dev/null 2>&1
            dpkg --root="$r" --unpack "$dir/luvarek-session.deb" "$dir/luvarek-desktop.deb" >/dev/null 2>&1
        elif [[ $scenario == mixed ]]; then
            # The repair already removed session/metapackage; remaining WM is dev9.
            olddir="$tmp/old/mixed9"
            mkdeb "$olddir" luvarek-core 0.1.0~dev9 '' luvarek-run
            mkdeb "$olddir" luvarek-wm 0.1.0~dev9 'luvarek-core (>= 0.1.0~dev9)' luvarek-wm
            dpkg --root="$r" -i "$olddir/"*.deb >/dev/null 2>&1
            dpkg --root="$r" --unpack "$dir/luvarek-panel.deb" >/dev/null 2>&1
        else
            dpkg --root="$r" -i "$dir/"*.deb > "$tmp/old-$scenario.log" 2>&1 || { cat "$tmp/old-$scenario.log"; exit 1; }
        fi
    fi
    LC_ALL=C apt-get --simulate --fix-broken --no-install-recommends \
        -o "Dir::State::status=$r/var/lib/dpkg/status" -o "Dir::State::lists=$tmp/lists" \
        -o Dir::Etc::sourcelist=/dev/null -o Dir::Etc::sourceparts=- \
        -o Dir::Cache::pkgcache= -o Dir::Cache::srcpkgcache= \
        install "$file" "$artfile" > "$tmp/apt-$scenario.log" 2>&1 || { cat "$tmp/apt-$scenario.log"; exit 1; }
    grep -q '^Inst luvarek-desktop ' "$tmp/apt-$scenario.log"
    grep -q '^Inst luvarek-artwork ' "$tmp/apt-$scenario.log"
    if grep '^Remv ' "$tmp/apt-$scenario.log" | grep -vE '^Remv luvarek-(core|wm|menu|panel|session|polkit|notifications|themes)( |$)'; then echo 'Unexpected removal'; exit 1; fi
    dpkg --root="$r" -i "$file" "$artfile" > "$tmp/dpkg-$scenario.log" 2>&1 || { cat "$tmp/dpkg-$scenario.log"; exit 1; }
    [[ $(dpkg-query --admindir="$r/var/lib/dpkg" -W -f='${Status} ${Version}' luvarek-artwork) == "install ok installed $version" ]]
    [[ $(dpkg-query --admindir="$r/var/lib/dpkg" -S /usr/share/icons/Neon-Luvarek/index.theme) == 'luvarek-artwork: /usr/share/icons/Neon-Luvarek/index.theme' ]]
    [[ ! -e $r/usr/share/icons/Luvarek-Retired-Test/index.theme ]]
    [[ ! -e $r/usr/share/themes/Luvarek-Retired-Test ]]
    [[ $(dpkg-query --admindir="$r/var/lib/dpkg" -S /usr/share/themes/Luvarek-Outline/index.theme) == 'luvarek-artwork: /usr/share/themes/Luvarek-Outline/index.theme' ]]
    [[ $(dpkg-query --admindir="$r/var/lib/dpkg" -W -f='${Status} ${Version}' luvarek-desktop) == "install ok installed $version" ]]
    [[ $(dpkg-query --admindir="$r/var/lib/dpkg" -W -f='${Status}' rox-filer2-qt) == 'install ok installed' ]]
    [[ -z $(dpkg --root="$r" --audit) ]]
    for n in "$tmp/tree/usr/bin/"*; do cmp "$n" "$r/usr/bin/${n##*/}"; done
    [[ $(dpkg-query --admindir="$r/var/lib/dpkg" -W -f='${Package} ${Status}\n' | grep -c '^luvarek-.*install ok installed$') == 2 ]]
    printf 'Desktop + artwork installation and APT resolution, %s: passed\n' "$scenario"
done
# EssDeb installs one DEB at a time: from dev21, either order must work with dpkg.
for order in artwork-first desktop-first; do
    r="$tmp/order-$order"; mkdir -p "$r/var/lib/dpkg"; touch "$r/var/lib/dpkg/status"
    shell_in_root "$r"
    dpkg --root="$r" -i "$tmp/base/"*.deb >/dev/null 2>&1
    dpkg --root="$r" -i "$tmp/old/dev21/luvarek-desktop.deb" >/dev/null 2>&1
    if [[ $order == artwork-first ]]; then pkgs=("$artfile" "$file"); else pkgs=("$file" "$artfile"); fi
    for pkg in "${pkgs[@]}"; do
        dpkg --root="$r" -i "$pkg" > "$tmp/order.log" 2>&1 || { cat "$tmp/order.log"; exit 1; }
    done
    [[ -z $(dpkg --root="$r" --audit) ]]
    [[ $(dpkg-query --admindir="$r/var/lib/dpkg" -S /usr/share/icons/Neon-Luvarek/index.theme) == 'luvarek-artwork: /usr/share/icons/Neon-Luvarek/index.theme' ]]
    [[ $(cat "$r/usr/share/icons/Neon-Luvarek/index.theme") == neon ]]
    printf 'One DEB at a time from dev21, %s: passed\n' "$order"
done
# The artwork alone, without the desktop, is a valid installation too.
r="$tmp/artwork-alone"; mkdir -p "$r/var/lib/dpkg"; touch "$r/var/lib/dpkg/status"
shell_in_root "$r"
dpkg --root="$r" -i "$artfile" >/dev/null 2>&1 && [[ -z $(dpkg --root="$r" --audit) ]]
printf 'Artwork alone: passed\n'
# Optional installer must refuse a missing build, without touching the host APT.
mv "$file" "$file.missing"
if "$tmp/source/install.sh" --simulate > "$tmp/missing.log" 2>&1; then echo 'Missing-package check unexpectedly succeeded'; exit 1; fi
grep -q 'Missing package:' "$tmp/missing.log"
printf 'Two-DEB layout, stale-output and missing-package checks: passed\n'
