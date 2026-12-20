// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-theme (dev27): global themes from the command line. Same library as
// Config → Global themes, and the checker the luvarek-themes catalog runs.
#include "globaltheme.hpp"
#include "themepreview.hpp"
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QStandardPaths>
#include <iostream>

using namespace luvarek;

namespace
{
int usage()
{
    std::cerr << "Usage: luvarek-theme <command> …\n"
                 "  list                              installed global themes\n"
                 "  info ID|DIR                       details of a theme\n"
                 "  apply ID [--panel] [--no-colors] [--no-windows] [--no-menu] [--no-icons] "
                 "[--no-notifications] [--no-wallpaper]\n"
                 "  install FILE.luvarek-theme|DIR    install for this user\n"
                 "  remove ID                         remove a theme installed by this user\n"
                 "  export ID FILE.luvarek-theme      share a theme\n"
                 "  create NAME [--author A] [--description D] [--panel] [--output FILE]\n"
                 "                                    the current desktop as a new theme "
                 "(GPL-3.0-or-later)\n"
                 "  preview ID|DIR OUT.png            render the preview image\n"
                 "  validate DIR [--catalog]          check a theme (--catalog: rules of "
                 "luvarek-themes)\n";
    return 2;
}
std::optional<GlobalTheme> resolve(const QString &what, QString *error)
{
    if (QFileInfo(what).isDir())
        return loadGlobalTheme(what, error);
    auto t = findGlobalTheme(what);
    if (!t && error)
        *error = QStringLiteral("no global theme \"%1\" (see luvarek-theme list)").arg(what);
    return t;
}
QImage render(const GlobalTheme &t)
{
    PreviewState s;
    s.theme = "external:global-" + t.id;
    s.colors = t.colors;
    s.icons = t.icons;
    s.gtk = t.gtkName();
    s.title = t.decoration.value("title_height").toInt(36);
    s.border = t.decoration.value("border").toInt(2);
    s.radius = t.decoration.value("corner_radius").toInt(12);
    s.buttonsLeft = t.decoration.value("buttons").toString() == "left";
    s.decoration = t.decoration.value("style").toString();
    ThemePreview preview;
    preview.resize(ThemePreview::Width, ThemePreview::Height);
    preview.setState(s);
    return preview.image();
}
bool writePreview(const GlobalTheme &t, const QString &file)
{
    const QImage image = render(t);
    return !image.isNull() && image.save(file, "PNG");
}
} // namespace

int main(int argc, char **argv)
{
    // No display (root during a package build, ssh): render offscreen.
    if (qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") &&
        qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    // The offscreen platform knows no icon folders (only ":/icons"): give it the XDG ones,
    // so previews rendered without a display show the theme's icons.
    {
        QStringList paths = QIcon::themeSearchPaths();
        QStringList wanted{QDir::homePath() + "/.icons"};
        for (const auto &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
            wanted << d + "/icons";
        for (const auto &d : wanted)
            if (!paths.contains(d) && QFileInfo(d).isDir())
                paths << d;
        QIcon::setThemeSearchPaths(paths);
    }
    QApplication::setApplicationName("luvarek-theme");
    QStringList args = app.arguments().mid(1);
    if (args.isEmpty())
        return usage();
    const QString cmd = args.takeFirst();
    auto flag = [&](const QString &f)
    {
        const bool has = args.contains(f);
        args.removeAll(f);
        return has;
    };
    auto option = [&](const QString &f) -> QString
    {
        const int i = args.indexOf(f);
        if (i < 0 || i + 1 >= args.size())
            return {};
        const QString v = args.at(i + 1);
        args.remove(i, 2);
        return v;
    };
    QString error;
    auto fail = [&](const QString &why)
    {
        std::cerr << "luvarek-theme: " << why.toStdString() << "\n";
        return 1;
    };

    if (cmd == "list")
    {
        const QString current = currentGlobalThemeId();
        for (const auto &t : globalThemes())
            std::cout << (t.id == current ? "* " : "  ") << t.id.toStdString() << "\t"
                      << t.displayName().toStdString() << "\t" << t.license.toStdString()
                      << (t.system ? "\tsystem" : "\tuser") << "\n";
        return 0;
    }
    if (cmd == "info" && args.size() == 1)
    {
        const auto t = resolve(args[0], &error);
        if (!t)
            return fail(error);
        std::cout << "id: " << t->id.toStdString() << "\nname: " << t->name.toStdString()
                  << "\nversion: " << t->version.toStdString()
                  << "\nauthor: " << t->author.toStdString()
                  << "\nlicense: " << t->license.toStdString()
                  << "\nfolder: " << t->dir.toStdString() << "\ngtk: " << t->gtkName().toStdString()
                  << "\nicons: " << t->icons.toStdString()
                  << "\ncursor: " << t->cursor.toStdString() << "\n";
        if (!t->description.isEmpty())
            std::cout << "description: " << t->description.toStdString() << "\n";
        if (!t->translations.isEmpty())
        {
            std::cout << "translations: " << t->translations.keys().join(", ").toStdString()
                      << "\n";
            if (t->displayName() != t->name || t->displayDescription() != t->description)
                std::cout << "shown as: " << t->displayName().toStdString() << " — "
                          << t->displayDescription().toStdString() << "\n";
        }
        if (!t->basedOn.isEmpty())
            std::cout << "based on: " << t->basedOn.value("name").toString().toStdString() << " ("
                      << t->basedOn.value("author").toString().toStdString() << ", "
                      << t->basedOn.value("license").toString().toStdString() << ")\n";
        return 0;
    }
    if (cmd == "apply" && !args.isEmpty())
    {
        ApplyOptions o;
        o.panel = flag("--panel");
        o.colors = !flag("--no-colors");
        o.windows = !flag("--no-windows");
        o.menu = !flag("--no-menu");
        o.icons = !flag("--no-icons");
        o.notifications = !flag("--no-notifications");
        o.wallpaper = !flag("--no-wallpaper");
        if (args.size() != 1)
            return usage();
        const auto t = resolve(args[0], &error);
        if (!t)
            return fail(error);
        if (!applyGlobalTheme(*t, o, &error))
            return fail(error);
        std::cout << "Applied " << t->displayName().toStdString() << ".";
        if (o.colors && QStandardPaths::findExecutable("xsettingsd").isEmpty())
            std::cout << " GTK programs take it when restarted (install xsettingsd to change "
                         "them at once).";
        std::cout << "\n";
        return 0;
    }
    if (cmd == "install" && args.size() == 1)
    {
        QString id;
        if (!installGlobalTheme(args[0], &error, &id))
            return fail(error);
        std::cout << "Installed " << id.toStdString() << " in "
                  << userGlobalThemeDir().toStdString() << "\n";
        return 0;
    }
    if (cmd == "remove" && args.size() == 1)
        return removeGlobalTheme(args[0], &error) ? 0 : fail(error);
    if (cmd == "export" && args.size() == 2)
    {
        const auto t = resolve(args[0], &error);
        if (!t)
            return fail(error);
        return exportGlobalTheme(*t, args[1], &error) ? 0 : fail(error);
    }
    if (cmd == "create" && !args.isEmpty())
    {
        const QString author = option("--author"), description = option("--description"),
                      output = option("--output");
        const bool panel = flag("--panel");
        if (args.size() != 1)
            return usage();
        auto t = globalThemeFromCurrent(args[0], author, description, panel);
        const QString dir = userGlobalThemeDir() + "/" + t.id;
        if (!saveGlobalTheme(t, dir, &error))
            return fail(error);
        t.dir = dir;
        writePreview(t, dir + "/preview.png");
        std::cout << "Created " << t.id.toStdString() << " (" << t.license.toStdString() << ") in "
                  << dir.toStdString() << "\n";
        if (!output.isEmpty() && !exportGlobalTheme(t, output, &error))
            return fail(error);
        return 0;
    }
    if (cmd == "preview" && args.size() == 2)
    {
        const auto t = resolve(args[0], &error);
        if (!t)
            return fail(error);
        return writePreview(*t, args[1]) ? 0 : fail("cannot write " + args[1]);
    }
    if (cmd == "validate" && !args.isEmpty())
    {
        const bool catalog = flag("--catalog");
        if (args.size() != 1)
            return usage();
        if (catalog)
        {
            const auto problems = catalogProblems(args[0]);
            for (const auto &p : problems)
                std::cerr << args[0].toStdString() << ": " << p.toStdString() << "\n";
            if (problems.isEmpty())
                std::cout << args[0].toStdString() << ": OK for the catalog\n";
            return problems.isEmpty() ? 0 : 1;
        }
        const auto t = loadGlobalTheme(args[0], &error);
        if (!t)
            return fail(error);
        std::cout << args[0].toStdString() << ": OK (" << t->name.toStdString() << ")\n";
        return 0;
    }
    return usage();
}
