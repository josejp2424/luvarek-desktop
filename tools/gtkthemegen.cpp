// SPDX-License-Identifier: GPL-3.0-or-later
// Build-time generator of the Luvarek GTK3 themes:
//   luvarek-gtk-theme-gen <adw-gtk3 gtk-dark.css> <output themes dir>
// writes <dir>/<Theme>/{index.theme,gtk-3.0/gtk.css,gtk-3.0/gtk-dark.css} for every
// built-in colour scheme. Assets and licence files are installed by CMake.
#include "colorschemes.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>

static bool write(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    QTextStream err(stderr);
    if (args.size() != 3)
    {
        err << "usage: luvarek-gtk-theme-gen <adw-gtk3 gtk-dark.css> <output dir>\n";
        return 2;
    }
    QFile base(args[1]);
    if (!base.open(QIODevice::ReadOnly))
    {
        err << "cannot read " << args[1] << "\n";
        return 1;
    }
    const auto css = QString::fromUtf8(base.readAll());
    for (const auto &scheme : luvarek::colorSchemes())
    {
        QString error;
        const auto out = luvarek::gtkThemeCss(scheme, css, &error).toUtf8();
        if (out.isEmpty())
        {
            err << scheme.gtkTheme << ": " << error << "\n";
            return 1;
        }
        const auto dir = args[2] + "/" + scheme.gtkTheme;
        const auto index = QStringLiteral("[Desktop Entry]\nType=X-GNOME-Metatheme\nName=%1\n"
                                          "Comment=%2 for GTK3, matching the Luvarek Qt palette "
                                          "(based on adw-gtk3)\nEncoding=UTF-8\n\n"
                                          "[X-GNOME-Metatheme]\nGtkTheme=%1\n")
                               .arg(scheme.gtkTheme, scheme.name)
                               .toUtf8();
        if (!write(dir + "/gtk-3.0/gtk.css", out) || !write(dir + "/gtk-3.0/gtk-dark.css", out) ||
            !write(dir + "/index.theme", index))
        {
            err << "cannot write " << dir << "\n";
            return 1;
        }
    }
    return 0;
}
