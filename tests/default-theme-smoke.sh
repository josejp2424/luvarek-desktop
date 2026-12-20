#!/usr/bin/env bash
# dev32: Luvarek is the default theme. luvarek-settingsd --default-theme does what the daemon
# does at login: apply Luvarek once for a user without an appearance, keep a chosen theme,
# and wait (try again later) when Marge is not installed.
# Usage: default-theme-smoke.sh luvarek-settingsd SOURCE_DIR
set -uo pipefail
settingsd=$1 src=$2
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }
mkdir -p "$work/share/luvarek" "$work/empty/luvarek"
ln -s "$src/themes/global-themes" "$work/share/luvarek/global-themes"
ln -s "$src/resources/icons" "$work/share/icons"
ln -s "$src/resources/gtk-themes" "$work/share/themes"
export LUVAREK_ADW_GTK3_DIR="$src/third_party/adw-gtk3" QT_QPA_PLATFORM=offscreen
user() { # fresh home $1
    export HOME="$work/$1" XDG_CONFIG_HOME="$work/$1/.config" XDG_DATA_HOME="$work/$1/.local/share"
    mkdir -p "$XDG_CONFIG_HOME/luvarek"
}
conf() { cat "$XDG_CONFIG_HOME/luvarek/desktop.conf" 2>/dev/null; }

# 1. A new user: Luvarek, with Luvarek-Dark-Teal icons and its GTK theme; only once.
user new
export XDG_DATA_DIRS="$work/share"
[[ $("$settingsd" --default-theme) == "applied luvarek" ]] || fail "Luvarek not applied for a new user"
conf | grep -qx "Theme=external:global-luvarek" || fail "Theme: $(conf)"
conf | grep -qx "IconTheme=Luvarek-Dark-Teal" || fail "icons: $(conf)"
conf | grep -qx "CursorTheme=Luvarek-Essence-Forest" || fail "cursor: $(conf)"  # default Essence Forest
conf | grep -qx "DefaultTheme=luvarek" || fail "not marked"
grep -qx "gtk-icon-theme-name=Luvarek-Dark-Teal" "$XDG_CONFIG_HOME/gtk-3.0/settings.ini" || fail "GTK icons"
conf | grep -qx "GtkTheme=essora-outline-teal" || fail "GTK theme: $(conf)"
grep -qx "gtk-theme-name=essora-outline-teal" "$XDG_CONFIG_HOME/gtk-3.0/settings.ini" || fail "GTK theme not selected"
sed -i 's/^Theme=.*/Theme=outline/' "$XDG_CONFIG_HOME/luvarek/desktop.conf" # the user changes it
[[ $("$settingsd" --default-theme) == "already done" ]] || fail "applied twice"
conf | grep -qx "Theme=outline" || fail "the user's later choice was replaced"

# 2. A user who already has a theme keeps it.
user chosen
printf '[Appearance]\nTheme=steel-green\n' > "$XDG_CONFIG_HOME/luvarek/desktop.conf"
[[ $("$settingsd" --default-theme) == "kept steel-green" ]] || fail "a chosen theme was not kept"
conf | grep -qx "Theme=steel-green" || fail "chosen theme replaced"
[[ $("$settingsd" --default-theme) == "already done" ]] || fail "kept user checked again"

# 3. Luvarek not installed (no luvarek-artwork): nothing now, again at the next login.
user noart
export XDG_DATA_DIRS="$work/empty"
out=$("$settingsd" --default-theme); rc=$?
[[ $rc != 0 && $out == "not applied" ]] || fail "without Luvarek: $out ($rc)"
conf | grep -q "DefaultTheme" && fail "marked although Luvarek was missing"
export XDG_DATA_DIRS="$work/share"
[[ $("$settingsd" --default-theme) == "applied luvarek" ]] || fail "not applied once Luvarek is there"

# 4. 0.1.6-dev8: a user of the old ID "luverak" who still has an old copy of the theme in
# ~/.local is migrated to the corrected official palette; the old copy cannot hide it and the
# files generated for the old ID are removed, so Config lists only one "Luvarek".
user legacy
export XDG_DATA_DIRS="$work/share"
mkdir -p "$XDG_DATA_HOME/luvarek/global-themes/luverak" "$XDG_DATA_HOME/luvarek/themes/qt" "$XDG_DATA_HOME/luvarek/menu/presets"
cp "$src/themes/global-themes/luvarek/LICENSE" "$XDG_DATA_HOME/luvarek/global-themes/luverak/"
sed -e 's/"id": "luvarek"/"id": "luverak"/' -e 's/#146d80/#1e9ab0/g' "$src/themes/global-themes/luvarek/theme.json" > "$XDG_DATA_HOME/luvarek/global-themes/luverak/theme.json"
echo '{"id":"global-luverak","palette":{"Highlight":"#1e9ab0"}}' > "$XDG_DATA_HOME/luvarek/themes/qt/global-luverak.json"
echo '{}' > "$XDG_DATA_HOME/luvarek/menu/presets/global-luverak.json"
printf '[Appearance]\nTheme=external:global-luverak\nDefaultTheme=luverak\n' > "$XDG_CONFIG_HOME/luvarek/desktop.conf"
[[ $("$settingsd" --default-theme) == "migrated luvarek" ]] || fail "legacy user not migrated"
conf | grep -qx "Theme=external:global-luvarek" || fail "legacy Theme: $(conf)"
conf | grep -qx "DefaultTheme=luvarek" || fail "legacy not marked"
grep -q '#146d80' "$XDG_DATA_HOME/luvarek/themes/qt/global-luvarek.json" || fail "the old copy's palette was applied"
[[ ! -e $XDG_DATA_HOME/luvarek/themes/qt/global-luverak.json ]] || fail "old Qt theme file left behind"
[[ ! -e $XDG_DATA_HOME/luvarek/menu/presets/global-luverak.json ]] || fail "old menu preset left behind"
[[ $("$settingsd" --default-theme) == "already done" ]] || fail "legacy migrated twice"
echo "default theme smoke OK"
