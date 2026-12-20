#!/bin/bash
# dev27: global themes — create, export, install (and refuse unsafe archives), apply,
# catalog rules, preview. Usage: globaltheme-smoke.sh luvarek-theme SRC
set -u
tool=$1 src=$2
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export HOME=$tmp/home XDG_CONFIG_HOME=$tmp/home/.config XDG_DATA_HOME=$tmp/home/.local/share
export XDG_DATA_DIRS=$tmp/system XDG_RUNTIME_DIR=$tmp/run QT_QPA_PLATFORM=offscreen
export LUVAREK_ADW_GTK3_DIR=$src/third_party/adw-gtk3
mkdir -p "$HOME" "$XDG_RUNTIME_DIR" "$tmp/system"
chmod 700 "$XDG_RUNTIME_DIR"
fail() { echo "FAIL: $*" >&2; exit 1; }
themes=$XDG_DATA_HOME/luvarek/global-themes

# 1. Create from the current desktop: always GPL-3, with LICENSE and preview.
"$tool" create "Prueba Uno" --author Tester --description "smoke" >/dev/null 2>&1 || fail create
[ -f "$themes/prueba-uno/theme.json" ] || fail "no theme.json"
grep -q '"license": "GPL-3.0-or-later"' "$themes/prueba-uno/theme.json" || fail "created theme is not GPL-3.0-or-later"
grep -q "GNU GENERAL PUBLIC LICENSE" "$themes/prueba-uno/LICENSE" 2>/dev/null || [ -s "$themes/prueba-uno/LICENSE" ] || fail "no LICENSE"
[ -s "$themes/prueba-uno/preview.png" ] || fail "no preview.png"
"$tool" validate "$themes/prueba-uno" --catalog >/dev/null 2>&1 || fail "created theme fails the catalog rules"
(cd "$themes" && "$tool" validate prueba-uno --catalog >/dev/null 2>&1) || fail "catalog check with a relative path"

# 2. Export → remove → install round trip.
"$tool" export prueba-uno "$tmp/p.luvarek-theme" >/dev/null 2>&1 || fail export
tar -tzf "$tmp/p.luvarek-theme" | grep -q '^prueba-uno/theme.json$' || fail "archive layout"
"$tool" remove prueba-uno >/dev/null 2>&1 || fail remove
[ ! -e "$themes/prueba-uno" ] || fail "remove left files"
"$tool" install "$tmp/p.luvarek-theme" >/dev/null 2>&1 || fail install
"$tool" list 2>/dev/null | grep -q prueba-uno || fail "not listed after install"

# 3. Unsafe archives are refused and leave nothing behind.
mk() { # name, then tar arguments run inside $tmp/evil
    rm -rf "$tmp/evil"; mkdir -p "$tmp/evil"
    (cd "$tmp/evil" && eval "$2") || fail "could not build $1"
    if "$tool" install "$tmp/$1.luvarek-theme" >/dev/null 2>&1; then fail "installed unsafe archive $1"; fi
}
good='{"format":2,"id":"evil","name":"Evil","license":"GPL-3.0-or-later","author":"x","colors":{"Window":"#202020","WindowText":"#eeeeee","Base":"#181818","Text":"#eeeeee","Highlight":"#3daee9","HighlightedText":"#000000","Button":"#303030","ButtonText":"#eeeeee"}}'
mk dotdot   "mkdir evil && echo '$good' > evil/theme.json && tar -czf $tmp/dotdot.luvarek-theme evil/theme.json ../../etc/hostname 2>/dev/null || tar -czf $tmp/dotdot.luvarek-theme --transform 's,^,evil/../../,' evil/theme.json"
mk absolute "mkdir evil && echo '$good' > evil/theme.json && tar -czf $tmp/absolute.luvarek-theme -P --transform 's,^evil,/tmp/evil,' evil/theme.json"
mk symlink  "mkdir evil && echo '$good' > evil/theme.json && ln -s /etc/passwd evil/LICENSE && tar -czf $tmp/symlink.luvarek-theme evil"
mk twotops  "mkdir evil other && echo '$good' > evil/theme.json && echo x > other/x && tar -czf $tmp/twotops.luvarek-theme evil other"
mk script   "mkdir evil && echo '$good' > evil/theme.json && echo 'rm -rf ~' > evil/run.sh && tar -czf $tmp/script.luvarek-theme evil"
mk badid    "mkdir evil && echo '${good/\"evil\"/\"../x\"}' > evil/theme.json && tar -czf $tmp/badid.luvarek-theme evil"
[ ! -e "$themes/evil" ] || fail "an unsafe archive left $themes/evil"
ls -A "$themes" | grep -qv '^prueba-uno$' && fail "staging leftovers: $(ls -A "$themes")"

# 4. A theme with every part: apply writes Qt, GTK, frames, menu and notifications.
full=$themes/completo
mkdir -p "$full"
cp "$themes/prueba-uno/LICENSE" "$full/LICENSE"
cat > "$full/theme.json" <<JSON
{"format":2,"id":"completo","name":"Completo","version":"1.2.0","author":"Tester","license":"GPL-3.0-only",
 "based_on":{"name":"Origen","author":"Alguien","license":"GPL-3.0-only"},
 "colors":{"Window":"#1e2a1e","WindowText":"#e8f0e8","Base":"#162016","Text":"#f0f8f0",
           "Highlight":"#a1c124","HighlightedText":"#101010","Button":"#2a3a2a","ButtonText":"#e8f0e8"},
 "decoration":{"title_height":30,"border":3,"buttons":"left","corner_radius":8},
 "panel":{"position":"top","height":40,"icon_size":24,"menu_icon_size":26,"style":"essora"},
 "menu":{"name":"Completo","layout":"outline","window":{"width":600,"height":480,"icon_size":40}},
 "notifications":"smoke"}
JSON
"$tool" validate "$full" >/dev/null 2>&1 || fail "complete theme does not validate"
mkdir -p "$XDG_DATA_HOME/themes/Luvarek-Completo/gtk-3.0"
printf 'legacy marker\n' > "$XDG_DATA_HOME/themes/Luvarek-Completo/gtk-3.0/gtk.css"
"$tool" apply completo --panel >/dev/null 2>&1 || fail apply
conf=$XDG_CONFIG_HOME/luvarek/desktop.conf
grep -q '^Theme=external:global-completo$' "$conf" || fail "Appearance/Theme"
grep -q '^ButtonsLeft=true$' "$conf" || fail "Windows/ButtonsLeft"
grep -q '^TitleHeight=30$' "$conf" || fail "Windows/TitleHeight"
grep -q '^Radius=8$' "$conf" || fail "Compositor/Radius"
[ -f "$XDG_DATA_HOME/luvarek/themes/qt/global-completo.json" ] || fail "Qt external theme"
css=$XDG_DATA_HOME/themes/Luvarek-Global-Completo/gtk-3.0/gtk.css
grep -qx 'legacy marker' "$XDG_DATA_HOME/themes/Luvarek-Completo/gtk-3.0/gtk.css" || fail "legacy theme overwritten"
grep -qi '@define-color window_bg_color #1e2a1e;' "$css" || fail "GTK window colour"
grep -qi '@define-color accent_bg_color #a1c124;' "$css" || fail "GTK accent colour"
[ -e "$XDG_DATA_HOME/themes/Luvarek-Global-Completo/gtk-3.0/assets" ] || fail "GTK assets"
grep -q 'gtk-theme-name=Luvarek-Global-Completo' "$XDG_CONFIG_HOME/gtk-3.0/settings.ini" || fail "GTK settings.ini"
grep -q '^GtkTheme=Luvarek-Global-Completo$' "$conf" && grep -q '^SyncGtk=true$' "$conf" || fail "Appearance/GtkTheme and SyncGtk (Config would turn GTK sync off)"
[ -f "$XDG_DATA_HOME/luvarek/menu/presets/global-completo.json" ] || fail "menu preset"
grep -q 'global-completo.json' "$XDG_CONFIG_HOME/luvarek/menu.json" || fail "menu.json preset"
grep -q '^Theme=smoke$' "$XDG_CONFIG_HOME/luvarek/notifications.conf" || fail "notification theme"
grep -q 'Position=top' "$XDG_CONFIG_HOME/luvarek/panel.conf" 2>/dev/null || grep -rq 'top' "$XDG_CONFIG_HOME/luvarek/panel.conf" || fail "panel layout"

# The panel theme is opt-in, survives theme export, and does not affect frame styles.
grep -q '^Style=essora$' "$XDG_CONFIG_HOME/luvarek/panel.conf" || fail "panel style"
grep -q '^MenuIconSize=26$' "$XDG_CONFIG_HOME/luvarek/panel.conf" || fail "panel menu icon size"
"$tool" create "Panel snapshot" --panel >/dev/null 2>&1 || fail "create with panel style"
python3 - "$themes/panel-snapshot/theme.json" <<'PYTEST'
import json,sys
p=json.load(open(sys.argv[1]))['panel']
assert p['style']=='essora' and p['menu_icon_size']==26
PYTEST
rm -rf "$themes/panel-snapshot"

# 4b. 0.1.4-44: the window decoration. A theme names one ("decoration.style"); a theme
# without one gets the built-in title bar; a bad id is refused; a created theme keeps it.
grep -q '^Decoration=' "$conf" && fail "a theme without decoration.style left Windows/Decoration"
deco=$themes/decorado
mkdir -p "$deco"; cp "$full/LICENSE" "$deco/"
sed 's/"completo"/"decorado"/;s/"corner_radius":8}/"corner_radius":8,"style":"marge"}/' "$full/theme.json" > "$deco/theme.json"
grep -q '"style":"marge"' "$deco/theme.json" || fail "test fixture"
"$tool" apply decorado >/dev/null 2>&1 || fail "apply decorado"
grep -q '^Decoration=marge$' "$conf" || fail "Windows/Decoration not set by the theme"
"$tool" create "Con decoracion" >/dev/null 2>&1 || fail "create with decoration"
grep -q '"style": "marge"' "$themes/con-decoracion/theme.json" || fail "created theme lost its decoration"
"$tool" apply completo >/dev/null 2>&1 || fail "apply completo again"
grep -q '^Decoration=' "$conf" && fail "the previous theme's decoration stayed"
bad=$themes/maldeco; mkdir -p "$bad"; cp "$full/LICENSE" "$bad/"
sed 's/"completo"/"maldeco"/;s/"corner_radius":8}/"corner_radius":8,"style":"..\/x"}/' "$full/theme.json" > "$bad/theme.json"
"$tool" validate "$bad" >/dev/null 2>&1 && fail "a decoration.style that is not an id was accepted"
rm -rf "$bad" "$themes/con-decoracion" "$deco"

# 5. Creating while a GPL-3.0-only theme is active gives GPL-3.0-only.
"$tool" create "Derivado" >/dev/null 2>&1 || fail "create derived"
grep -q '"license": "GPL-3.0-only"' "$themes/derivado/theme.json" || fail "derived theme must stay GPL-3.0-only"
grep -q '"based_on"' "$themes/derivado/theme.json" || fail "derived theme lost based_on"

# 6. Catalog rules: no GPL-3 or no LICENSE → refused.
mkdir -p "$tmp/mit/mit"
sed 's/"GPL-3.0-only"/"MIT"/;s/"completo"/"mit"/' "$full/theme.json" > "$tmp/mit/mit/theme.json"
cp "$themes/prueba-uno/preview.png" "$tmp/mit/mit/"
cp "$full/LICENSE" "$tmp/mit/mit/"
"$tool" validate "$tmp/mit/mit" >/dev/null 2>&1 || fail "an MIT theme is fine for personal use"
"$tool" validate "$tmp/mit/mit" --catalog >/dev/null 2>&1 && fail "MIT theme accepted by the catalog"
rm "$tmp/mit/mit/LICENSE"; sed -i 's/"MIT"/"GPL-3.0-only"/' "$tmp/mit/mit/theme.json"
"$tool" validate "$tmp/mit/mit" --catalog >/dev/null 2>&1 && fail "catalog accepted a theme without LICENSE"

# 7. System themes (XDG_DATA_DIRS) are listed and cannot be removed.
mkdir -p "$tmp/system/luvarek/global-themes"
cp -r "$full" "$tmp/system/luvarek/global-themes/sistema"
sed -i 's/"completo"/"sistema"/' "$tmp/system/luvarek/global-themes/sistema/theme.json"
"$tool" list 2>/dev/null | grep -q 'sistema.*system' || fail "system theme not listed"
"$tool" remove sistema >/dev/null 2>&1 && fail "removed a system theme"

# 8. Preview rendering.
"$tool" preview completo "$tmp/prev.png" >/dev/null 2>&1 || fail preview
[ "$(head -c 4 "$tmp/prev.png" | od -An -tx1 | tr -d ' ')" = 89504e47 ] || fail "preview is not a PNG"
# 9. dev29: translated name/description follow the language; bad codes are reported.
tr=$tmp/tr/traducido; mkdir -p "$tmp/tr"; cp -r "$full" "$tr"
python3 - "$tr/theme.json" <<'PY' || fail "could not edit theme.json"
import json, sys
p = sys.argv[1]; d = json.load(open(p))
d.update(id="traducido", name="Dark Steel", description="A dark theme")
d["translations"] = {"es": {"name": "Acero oscuro", "description": "Un tema oscuro"},
                     "pt_BR": {"name": "Aço escuro"}, "Español": {"name": "x"}}
json.dump(d, open(p, "w"))
PY
LC_ALL=es_AR.UTF-8 "$tool" info "$tr" 2>/dev/null | grep -q 'shown as: Acero oscuro — Un tema oscuro' || fail "es_AR does not fall back to es"
LC_ALL=pt_BR.UTF-8 "$tool" info "$tr" 2>/dev/null | grep -q 'shown as: Aço escuro — A dark theme' || fail "pt_BR name / English description"
LC_ALL=C "$tool" info "$tr" 2>/dev/null | grep -q 'shown as' && fail "C locale must show the original"
LC_ALL=C "$tool" info "$tr" 2>/dev/null | grep -q '^translations: es, pt_BR$' || fail "invalid code kept"
"$tool" validate "$tr" --catalog 2>&1 | grep -q 'translation "Español" ignored' || fail "catalog does not report the bad code"
# dev20: apply a theme wallpaper without changing the user's scaling mode.
mkdir -p "$XDG_CONFIG_HOME/ROX-Filer2" "$tmp/bin"
roxconf=$XDG_CONFIG_HOME/ROX-Filer2/rox-filer2-qt.conf
printf '[desktop-shell]\nwallpaper=original.png\nwallpaperMode=fit\n' > "$roxconf"
cp "$themes/prueba-uno/preview.png" "$full/wallpaper.png"
cat > "$tmp/bin/rox-filer2-qt" <<'FAKE'
#!/bin/sh
printf '%s\n' "$@" > "$LUVAREK_TEST_ROX_CALL"
FAKE
chmod +x "$tmp/bin/rox-filer2-qt"
export LUVAREK_TEST_ROX_CALL="$tmp/rox-call"
PATH="$tmp/bin:$PATH" DISPLAY=:dev20-test "$tool" apply completo --no-wallpaper >/dev/null 2>&1 || fail "apply without wallpaper"
grep -qx 'wallpaper=original.png' "$roxconf" || fail "opt-out changed wallpaper"
[ ! -e "$LUVAREK_TEST_ROX_CALL" ] || fail "opt-out called ROX"
PATH="$tmp/bin:$PATH" DISPLAY=:dev20-test "$tool" apply completo >/dev/null 2>&1 || fail "apply wallpaper"
grep -Fxq "wallpaper=$full/wallpaper.png" "$roxconf" || fail "theme wallpaper path"
grep -qx 'wallpaperMode=fit' "$roxconf" || fail "ROX wallpaper scaling changed"
grep -qx 'externalRefresh=true' "$roxconf" || fail "ROX external refresh not enabled"
for _ in $(seq 1 30); do [ -s "$LUVAREK_TEST_ROX_CALL" ] && break; sleep .1; done
grep -Fxq -- '--desktop-refresh' "$LUVAREK_TEST_ROX_CALL" || fail "ROX refresh not requested"
echo "globaltheme smoke OK"
