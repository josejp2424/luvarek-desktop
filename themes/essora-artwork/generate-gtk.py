#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
# Recolour the vendored adw-gtk3 CSS without changing its original selectors.
from pathlib import Path
import re, sys
colors = {'accent_bg_color': '#A1C124', 'accent_fg_color': '#17210B', 'accent_color': '#C7DA7C', 'window_bg_color': '#122121', 'window_fg_color': '#E4ECE7', 'view_bg_color': '#0B1717', 'view_fg_color': '#E4ECE7', 'headerbar_bg_color': '#172827', 'headerbar_fg_color': '#E4ECE7', 'headerbar_border_color': '#4F6861', 'headerbar_backdrop_color': '#122121', 'sidebar_bg_color': '#172827', 'sidebar_fg_color': '#E4ECE7', 'sidebar_backdrop_color': '#142524', 'dialog_bg_color': '#203431', 'dialog_fg_color': '#E4ECE7', 'popover_bg_color': '#203431', 'popover_fg_color': '#E4ECE7', 'thumbnail_bg_color': '#263D38', 'thumbnail_fg_color': '#E4ECE7', 'card_fg_color': '#E4ECE7', 'panel_bg_color': '#122121', 'panel_fg_color': '#E4ECE7'}
source = Path(sys.argv[1]).read_text()
for key, value in colors.items():
    source, n = re.subn(r'^@define-color '+key+r'[^;]*;', '@define-color '+key+' '+value+';', source, count=1, flags=re.M)
    if n != 1: raise ValueError('Missing colour: '+key)
extra = """
/* Essora Project: dark forest header and lime controls. */
headerbar, .titlebar { background-image: linear-gradient(to bottom, #203431, #122121); border-bottom: 1px solid #344d46; }
headerbar:backdrop, .titlebar:backdrop { background-image: none; background-color: #122121; }
headerbar button.titlebutton.close { color: #17210b; background-color: #a1c124; border-radius: 5px; }
headerbar button.titlebutton.close:hover { background-color: #b9d95b; }
"""
Path(sys.argv[2]).write_text('/* adw-gtk3 — LGPL-2.1-or-later; Essora colour and header changes. */\n'+source+extra)
