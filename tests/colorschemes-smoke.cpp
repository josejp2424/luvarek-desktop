// SPDX-License-Identifier: GPL-3.0-or-later
// The GTK3 themes and the Qt palettes must come from the same colours.
#include "colorschemes.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QRegularExpression>
#include <iostream>
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
static QString read(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
static QString defined(const QString &css, const QString &name)
{
    const auto all =
        QRegularExpression("(?m)^@define-color " + name + " ([^;]+);").globalMatch(css);
    QString last;
    for (auto it = all; it.hasNext();)
        last = it.next().captured(1);
    return last;
}
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    CHECK(argc == 3); // <adw-gtk3 gtk-dark.css> <generated themes dir>
    const auto base = read(argv[1]);
    CHECK(!base.isEmpty());
    CHECK(luvarek::colorSchemes().size() == 2);
    for (const auto &s : luvarek::colorSchemes())
    {
        const auto palette = luvarek::paletteFor(s);
        const auto css = read(QString(argv[2]) + "/" + s.gtkTheme + "/gtk-3.0/gtk.css");
        CHECK(!css.isEmpty());
        CHECK(css == read(QString(argv[2]) + "/" + s.gtkTheme + "/gtk-3.0/gtk-dark.css"));
        CHECK(css.startsWith("/* " + s.gtkTheme));
        // Same colours as the Qt palette, defined once (no second definition later).
        auto name = [](const QColor &c) { return c.name(); };
        CHECK(defined(css, "window_bg_color") == name(palette.color(QPalette::Window)));
        CHECK(defined(css, "window_fg_color") == name(palette.color(QPalette::WindowText)));
        CHECK(defined(css, "view_bg_color") == name(palette.color(QPalette::Base)));
        CHECK(defined(css, "view_fg_color") == name(palette.color(QPalette::Text)));
        CHECK(defined(css, "accent_bg_color") == name(palette.color(QPalette::Highlight)));
        CHECK(defined(css, "accent_fg_color") == name(palette.color(QPalette::HighlightedText)));
        CHECK(defined(css, "headerbar_bg_color") == name(palette.color(QPalette::Window)));
        CHECK(defined(css, "sidebar_bg_color") == name(palette.color(QPalette::AlternateBase)));
        CHECK(css.count("@define-color window_bg_color") == 1);
        // The legacy names that GTK3 applications and Luvarek's probe read still point there.
        CHECK(defined(css, "theme_bg_color") == "@window_bg_color");
        CHECK(defined(css, "theme_selected_bg_color") == "@accent_bg_color");
        // Nothing else of adw-gtk3 was touched.
        CHECK(css.count('\n') == base.count('\n') + 3);
        CHECK(!css.contains("#222226") && !css.contains("#1d1d20") && !css.contains("#2e2e32"));
        CHECK(luvarek::colorScheme(s.key) == &s &&
              luvarek::colorSchemeForGtkTheme(s.gtkTheme) == &s);
    }
    // A base that lacks a colour must be refused, not produce a half-recoloured theme.
    QString error;
    CHECK(luvarek::gtkThemeCss(luvarek::colorSchemes().first(),
                               "@define-color window_bg_color #000;", &error)
              .isEmpty());
    CHECK(error.contains("adw-gtk3"));
    CHECK(!luvarek::colorScheme("unavailable-test"));
    std::cout << "PASS: Qt palettes and GTK3 themes share one colour source\n";
    return 0;
}
