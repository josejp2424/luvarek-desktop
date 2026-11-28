// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The single colour source of the Luvarek themes. The Qt palettes (and through
// them the window decorations, panel and menu) and the generated GTK3 themes
// are all built from these values, so Qt and GTK applications match.
#include <QColor>
#include <QList>
#include <QPalette>
#include <QString>

namespace luvarek
{
struct ColorScheme
{
    QString key;      // Appearance/Theme value, e.g. "outline"
    QString gtkTheme; // matching GTK3 theme, e.g. "Luvarek-Outline"
    QString name;     // display name
    QColor window, windowText, base, alternateBase, text, button, buttonText, highlight,
        highlightedText, toolTipBase, toolTipText, link, linkVisited, brightText, light, midlight,
        mid, dark, shadow, placeholder, disabledText, disabledHighlight;
};

const QList<ColorScheme> &colorSchemes();
// nullptr when the key is not a built-in Luvarek scheme.
const ColorScheme *colorScheme(const QString &key);
const ColorScheme *colorSchemeForGtkTheme(const QString &gtkTheme);
QPalette paletteFor(const ColorScheme &scheme);

// The adw-gtk3 named colours (@define-color) as derived from a scheme, in #rrggbb
// or rgba() form. Exposed for tests and for the appearance preview.
QList<QPair<QString, QString>> gtkNamedColors(const ColorScheme &scheme);
// Rewrites the @define-color lines of a compiled adw-gtk3 dark stylesheet. Returns an
// empty string, and names the missing colour in *error, when the base no longer
// defines one of them (a changed upstream must not silently produce a half theme).
QString gtkThemeCss(const ColorScheme &scheme, const QString &baseCss, QString *error = nullptr);
} // namespace luvarek
