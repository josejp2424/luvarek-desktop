// SPDX-License-Identifier: GPL-3.0-or-later
#include "colorschemes.hpp"
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace luvarek
{
namespace
{
ColorScheme steelGreen()
{
    // Adapted from the supplied Steel Green palette, not copied GTK drawing code.
    ColorScheme s;
    s.key = "steel-green";
    s.gtkTheme = "Luvarek-Steel-Green";
    s.name = "Steel Green";
    s.window = QColor("#112333");
    s.windowText = QColor("#c8dbec");
    s.base = QColor("#0e1b28");
    s.alternateBase = QColor("#152b3c");
    s.text = QColor("#d3dae3");
    s.button = QColor("#13324d");
    s.buttonText = QColor("#c8dbec");
    s.highlight = QColor("#1f7a52");
    s.highlightedText = QColor("#ffffff");
    s.toolTipBase = QColor("#112333");
    s.toolTipText = QColor("#c8dbec");
    s.link = QColor("#e56637");
    s.linkVisited = QColor("#c69bdc");
    s.brightText = QColor("#ffffff");
    s.light = QColor("#34556c");
    s.midlight = QColor("#284357");
    s.mid = QColor("#20394b");
    s.dark = QColor("#0b1721");
    s.shadow = QColor("#080f16");
    s.placeholder = QColor("#899eaf");
    s.disabledText = QColor("#738797");
    s.disabledHighlight = QColor("#284357");
    return s;
}
ColorScheme outline()
{
    ColorScheme s = steelGreen();
    s.key = "outline";
    s.gtkTheme = "Luvarek-Outline";
    s.name = "Luvarek Outline";
    s.window = QColor("#1b202c");
    s.windowText = QColor("#dbe0e7");
    s.base = QColor("#171c25");
    s.alternateBase = QColor("#252d38");
    s.text = QColor("#dbe0e7");
    s.button = QColor("#282f3c");
    s.buttonText = QColor("#dbe0e7");
    s.highlight = QColor("#a1c124");
    s.highlightedText = QColor("#1b202c");
    s.toolTipBase = QColor("#282f3c");
    s.toolTipText = QColor("#dbe0e7");
    s.mid = QColor("#3b4653");
    // Until dev23 these five were inherited from Steel Green (blue-teal bevels on a
    // neutral theme). They are now the neutral greys of Outline itself.
    s.light = QColor("#3e4856");
    s.midlight = QColor("#303845");
    s.dark = QColor("#12161e");
    s.shadow = QColor("#0b0e13");
    s.placeholder = QColor("#8c95a3");
    s.disabledText = QColor("#6e7783");
    s.disabledHighlight = QColor("#3b4653");
    return s;
}
// a*(1-t) + b*t, opaque.
QColor mix(const QColor &a, const QColor &b, double t)
{
    auto c = [t](int x, int y) { return qBound(0, qRound(x * (1 - t) + y * t), 255); };
    return QColor(c(a.red(), b.red()), c(a.green(), b.green()), c(a.blue(), b.blue()));
}
QString hex(const QColor &c)
{
    return c.name(QColor::HexRgb);
}
} // namespace

const QList<ColorScheme> &colorSchemes()
{
    static const QList<ColorScheme> all{steelGreen(), outline()};
    return all;
}
const ColorScheme *colorScheme(const QString &key)
{
    for (const auto &s : colorSchemes())
        if (s.key == key)
            return &s;
    return nullptr;
}
const ColorScheme *colorSchemeForGtkTheme(const QString &gtkTheme)
{
    for (const auto &s : colorSchemes())
        if (s.gtkTheme == gtkTheme)
            return &s;
    return nullptr;
}

QPalette paletteFor(const ColorScheme &s)
{
    QPalette p;
    auto set = [&](QPalette::ColorRole r, const QColor &c) { p.setColor(r, c); };
    set(QPalette::Window, s.window);
    set(QPalette::WindowText, s.windowText);
    set(QPalette::Base, s.base);
    set(QPalette::AlternateBase, s.alternateBase);
    set(QPalette::Text, s.text);
    set(QPalette::Button, s.button);
    set(QPalette::ButtonText, s.buttonText);
    set(QPalette::Highlight, s.highlight);
    set(QPalette::HighlightedText, s.highlightedText);
    set(QPalette::ToolTipBase, s.toolTipBase);
    set(QPalette::ToolTipText, s.toolTipText);
    set(QPalette::Link, s.link);
    set(QPalette::LinkVisited, s.linkVisited);
    set(QPalette::BrightText, s.brightText);
    set(QPalette::Light, s.light);
    set(QPalette::Midlight, s.midlight);
    set(QPalette::Mid, s.mid);
    set(QPalette::Dark, s.dark);
    set(QPalette::Shadow, s.shadow);
    set(QPalette::PlaceholderText, s.placeholder);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    set(QPalette::Accent, s.highlight);
#endif
    for (auto role :
         {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText})
        p.setColor(QPalette::Disabled, role, s.disabledText);
    p.setColor(QPalette::Disabled, QPalette::Highlight, s.disabledHighlight);
    return p;
}

QList<QPair<QString, QString>> gtkNamedColors(const ColorScheme &s)
{
    // The window manager draws title bars in Window/WindowText, so a GTK header bar
    // (client-side decoration) uses the same colour and the two cannot be told apart.
    const QColor surface = mix(s.window, s.windowText, 0.07);
    return {
        {"accent_bg_color", hex(s.highlight)},
        {"accent_fg_color", hex(s.highlightedText)},
        {"accent_color", hex(mix(s.highlight, Qt::white, 0.4))},
        {"window_bg_color", hex(s.window)},
        {"window_fg_color", hex(s.windowText)},
        {"view_bg_color", hex(s.base)},
        {"view_fg_color", hex(s.text)},
        {"headerbar_bg_color", hex(s.window)},
        {"headerbar_fg_color", hex(s.windowText)},
        {"headerbar_border_color", hex(s.windowText)},
        {"headerbar_backdrop_color", hex(s.window)},
        {"sidebar_bg_color", hex(s.alternateBase)},
        {"sidebar_fg_color", hex(s.windowText)},
        {"sidebar_backdrop_color", hex(mix(s.alternateBase, s.window, 0.5))},
        {"dialog_bg_color", hex(surface)},
        {"dialog_fg_color", hex(s.windowText)},
        {"popover_bg_color", hex(surface)},
        {"popover_fg_color", hex(s.windowText)},
        {"thumbnail_bg_color", hex(mix(s.window, s.windowText, 0.12))},
        {"thumbnail_fg_color", hex(s.windowText)},
        {"card_fg_color", hex(s.windowText)},
    };
}

QString gtkThemeCss(const ColorScheme &s, const QString &baseCss, QString *error)
{
    QHash<QString, QString> wanted;
    for (const auto &[name, value] : gtkNamedColors(s))
        wanted.insert(name, value);
    static const QRegularExpression define(
        QStringLiteral("^@define-color\\s+([A-Za-z0-9_]+)\\s+[^;]*;\\s*$"));
    QStringList out;
    out << QStringLiteral("/* %1 — generated by luvarek-gtk-theme-gen from the Luvarek colour")
               .arg(s.gtkTheme)
        << QStringLiteral(
               " * scheme \"%1\" (core/colorschemes.cpp) and adw-gtk3 (LGPL-2.1-or-later,")
               .arg(s.key)
        << QStringLiteral(
               " * third_party/adw-gtk3). Do not edit: change the scheme and rebuild. */");
    QSet<QString> done;
    const auto lines = baseCss.split('\n');
    for (const auto &line : lines)
    {
        const auto m = define.match(line);
        if (m.hasMatch() && wanted.contains(m.captured(1)))
        {
            out << QStringLiteral("@define-color %1 %2;")
                       .arg(m.captured(1), wanted.value(m.captured(1)));
            done.insert(m.captured(1));
            continue;
        }
        out << line;
    }
    for (auto it = wanted.cbegin(); it != wanted.cend(); ++it)
        if (!done.contains(it.key()))
        {
            if (error)
                *error = QStringLiteral("adw-gtk3 base does not define %1").arg(it.key());
            return {};
        }
    return out.join('\n');
}
} // namespace luvarek
