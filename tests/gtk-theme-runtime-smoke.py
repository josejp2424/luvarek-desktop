#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Real GTK3 loads the generated Luvarek themes and resolves their colours.
# Run: xvfb-run -a python3 tests/gtk-theme-runtime-smoke.py <build>/gtk-themes
# Needs runtime GTK3 only (ctypes, no Python GTK bindings).
import ctypes as c, os, re, sys, tempfile
from pathlib import Path
root = Path(__file__).resolve().parents[1]
themes = Path(sys.argv[1] if len(sys.argv) > 1 else root / "build/gtk-themes").resolve()
data = tempfile.TemporaryDirectory()
Path(data.name, "themes").mkdir()
for t in themes.iterdir():
    # Installed layout: generated CSS plus the unmodified adw-gtk3 assets.
    d = Path(data.name, "themes", t.name)
    (d / "gtk-3.0").mkdir(parents=True)
    for f in ("gtk.css", "gtk-dark.css"):
        (d / "gtk-3.0" / f).symlink_to(t / "gtk-3.0" / f)
    (d / "gtk-3.0/assets").symlink_to(root / "third_party/adw-gtk3/src/assets")
    (d / "index.theme").symlink_to(t / "index.theme")
Path(data.name, "icons").symlink_to(root / "resources/icons")
os.environ["XDG_DATA_HOME"] = data.name
os.environ["XDG_DATA_DIRS"] = "/usr/share"
from ctypes import c_void_p as P, c_char_p as S, c_int as I, c_double as D
L = c.CDLL("libgtk-3.so.0")
def f(n, r, *a):
    x = getattr(L, n); x.restype = r; x.argtypes = a; return x
assert f("gtk_init_check", I, P, P)(None, None)
class RGBA(c.Structure): _fields_ = [(i, D) for i in ("r", "g", "b", "a")]
lookup = f("gtk_style_context_lookup_color", I, P, S, c.POINTER(RGBA))
settings = f("gtk_settings_get_default", P)()
setstr = c.CDLL("libgobject-2.0.so.0").g_object_set
setstr.argtypes = [P, S, S, P]
for theme in ("Luvarek-Steel-Green", "Luvarek-Outline"):
    css = (themes / theme / "gtk-3.0/gtk.css").read_text()
    want = {k: re.search(r"(?m)^@define-color %s (#[0-9a-f]{6});" % k, css).group(1)
            for k in ("window_bg_color", "window_fg_color", "view_bg_color", "accent_bg_color")}
    setstr(settings, b"gtk-theme-name", theme.encode(), None)
    w = f("gtk_window_new", P, I)(0); ctx = f("gtk_widget_get_style_context", P, P)(w)
    # theme_* are what GTK3 applications (and luvarek-gtk-palette) ask for.
    for key, src in (("theme_bg_color", "window_bg_color"), ("theme_fg_color", "window_fg_color"),
                     ("theme_base_color", "view_bg_color"), ("theme_selected_bg_color", "accent_bg_color")):
        a = RGBA(); assert lookup(ctx, key.encode(), c.byref(a)), (theme, key)
        v = "#%02x%02x%02x" % tuple(round(x * 255) for x in (a.r, a.g, a.b))
        print(theme, key, v); assert v == want[src], (theme, key, v, want[src])
    f("gtk_widget_destroy", None, P)(w)
icons = f("gtk_icon_theme_new", P)(); f("gtk_icon_theme_set_custom_theme", None, P, S)(icons, b"Neon-Luvarek")
for key in ["folder", "user-trash", "utilities-terminal", "text-x-generic", "drive-harddisk"]:
    i = f("gtk_icon_theme_lookup_icon", P, P, S, I, I)(icons, key.encode(), 32, 0); assert i, key
    path = f("gtk_icon_info_get_filename", S, P)(i).decode(); print(key, path)
    assert Path(path).resolve().is_relative_to(root / "resources/icons/Neon-Luvarek"), (key, path)
print("PASS: GTK3 resolves the generated Luvarek themes")
