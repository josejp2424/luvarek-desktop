// SPDX-License-Identifier: GPL-3.0-or-later
#include "globaltheme.hpp"
#include "decorations.hpp"
#include "appearance.hpp"
#include "catalog.hpp"
#include "core.hpp"
#include "gtkintegration.hpp"
#include "notifypopup.hpp"
#include "panelsettings.hpp"
#include "qtthemes.hpp"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>

namespace luvarek
{
namespace
{
const QRegularExpression &idPattern()
{
    static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9-]{0,47}$"));
    return re;
}
const QRegularExpression &colorPattern()
{
    static const QRegularExpression re(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    return re;
}
const QStringList &roleKeys()
{
    static const QStringList keys{
        "Window",      "WindowText", "Base",        "AlternateBase",   "Text",
        "Button",      "ButtonText", "Highlight",   "HighlightedText", "ToolTipBase",
        "ToolTipText", "Link",       "LinkVisited", "BrightText",      "Light",
        "Midlight",    "Mid",        "Dark",        "Shadow",          "PlaceholderText",
        "DisabledText"};
    return keys;
}
QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor(qRound(a.red() * (1 - t) + b.red() * t),
                  qRound(a.green() * (1 - t) + b.green() * t),
                  qRound(a.blue() * (1 - t) + b.blue() * t));
}
double luminance(const QColor &c)
{
    auto ch = [](double v)
    { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * ch(c.redF()) + 0.7152 * ch(c.greenF()) + 0.0722 * ch(c.blueF());
}
double contrast(const QColor &a, const QColor &b)
{
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
QString configFile(const QString &name)
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/luvarek/" + name;
}
QString dataDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}
bool writeFile(const QString &path, const QByteArray &data, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit())
        return true;
    if (error)
        *error = QStringLiteral("cannot write %1").arg(path);
    return false;
}
QJsonObject readJson(const QString &path, qint64 limit = 256 * 1024)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > limit)
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
bool iconThemeInstalled(const QString &name)
{
    if (name.isEmpty())
        return false;
    QStringList roots{QDir::homePath() + "/.icons"};
    for (const auto &r : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        roots << r + "/icons";
    return std::any_of(roots.cbegin(), roots.cend(), [&](const QString &r)
                       { return QFileInfo::exists(r + "/" + name + "/index.theme"); });
}
QString gplText()
{
    for (const char *p : {"/usr/share/common-licenses/GPL-3", "/usr/share/luvarek/LICENSE.GPL-3"})
    {
        QFile f(QString::fromLatin1(p));
        if (f.open(QIODevice::ReadOnly))
            return QString::fromUtf8(f.readAll());
    }
    return QStringLiteral("This theme is licensed under the GNU General Public License version 3.\n"
                          "See https://www.gnu.org/licenses/gpl-3.0.txt\n");
}
// Accept what a hand-written theme may leave out: derive it from the main colours.
QJsonObject completeColors(QJsonObject c)
{
    auto get = [&](const char *k, const QColor &fallback)
    {
        const QColor v(c.value(k).toString());
        return v.isValid() ? v : fallback;
    };
    const QColor w = get("Window", QColor("#1b202c")), f = get("WindowText", QColor("#dbe0e7"));
    const QColor b = get("Base", w), t = get("Text", f), bt = get("Button", w),
                 bf = get("ButtonText", f);
    const QColor a = get("Highlight", QColor("#3d678d"));
    const bool darkTheme = luminance(w) < 0.25;
    QColor s = get("HighlightedText", contrast(a, Qt::white) >= contrast(a, QColor("#101318"))
                                          ? QColor(Qt::white)
                                          : QColor("#101318"));
    const QHash<QString, QColor> derived{
        {"Window", w},
        {"WindowText", f},
        {"Base", b},
        {"AlternateBase", get("AlternateBase", mix(b, t, 0.05))},
        {"Text", t},
        {"Button", bt},
        {"ButtonText", bf},
        {"Highlight", a},
        {"HighlightedText", s},
        {"ToolTipBase", get("ToolTipBase", bt)},
        {"ToolTipText", get("ToolTipText", bf)},
        {"Link", get("Link", mix(a, t, 0.35))},
        {"LinkVisited", get("LinkVisited", mix(a, t, 0.6))},
        {"BrightText", get("BrightText", darkTheme ? QColor(Qt::white) : QColor("#a52132"))},
        {"Light", get("Light", mix(w, f, 0.22))},
        {"Midlight", get("Midlight", mix(w, f, 0.17))},
        {"Mid", get("Mid", mix(w, f, 0.27))},
        {"Dark", get("Dark", mix(w, Qt::black, 0.30))},
        {"Shadow", get("Shadow", mix(w, Qt::black, 0.65))},
        {"PlaceholderText", get("PlaceholderText", mix(w, f, 0.55))},
        {"DisabledText", get("DisabledText", mix(w, f, 0.40))},
    };
    QJsonObject out;
    for (const auto &k : roleKeys())
        out.insert(k, derived.value(k).name());
    return out;
}
} // namespace

// ---------------------------------------------------------------- GlobalTheme

bool GlobalTheme::gpl3() const
{
    return license == "GPL-3.0-only" || license == "GPL-3.0-or-later";
}
bool GlobalTheme::dark() const
{
    return luminance(QColor(colors.value("Window").toString())) < 0.25;
}
QString GlobalTheme::gtkName() const
{
    // Keep generated themes distinct from built-ins and installed legacy GTK3 themes.
    QString out = "Luvarek-Global";
    for (const auto &part : id.split('-', Qt::SkipEmptyParts))
        out += "-" + part.left(1).toUpper() + part.mid(1);
    return out;
}
QString GlobalTheme::preview() const
{
    const QString p = dir + "/preview.png";
    return QFileInfo::exists(p) ? p : QString();
}
ColorScheme GlobalTheme::scheme() const
{
    const auto c = completeColors(colors);
    auto col = [&](const char *k) { return QColor(c.value(k).toString()); };
    ColorScheme s;
    s.key = "external:global-" + id;
    s.gtkTheme = gtkName();
    s.name = name;
    s.window = col("Window");
    s.windowText = col("WindowText");
    s.base = col("Base");
    s.alternateBase = col("AlternateBase");
    s.text = col("Text");
    s.button = col("Button");
    s.buttonText = col("ButtonText");
    s.highlight = col("Highlight");
    s.highlightedText = col("HighlightedText");
    s.toolTipBase = col("ToolTipBase");
    s.toolTipText = col("ToolTipText");
    s.link = col("Link");
    s.linkVisited = col("LinkVisited");
    s.brightText = col("BrightText");
    s.light = col("Light");
    s.midlight = col("Midlight");
    s.mid = col("Mid");
    s.dark = col("Dark");
    s.shadow = col("Shadow");
    s.placeholder = col("PlaceholderText");
    s.disabledText = col("DisabledText");
    s.disabledHighlight = col("Mid");
    return s;
}
QPalette GlobalTheme::palette() const
{
    return paletteFor(scheme());
}
namespace
{
// The translation for es_AR, then es; empty when there is none.
QString translated(const QJsonObject &tr, const QString &locale, const char *key)
{
    const QString l = locale.isEmpty() ? QLocale::system().name() : locale;
    for (const QString &k : {l, l.section('_', 0, 0)})
    {
        const QString v = tr.value(k).toObject().value(QLatin1String(key)).toString();
        if (!v.isEmpty())
            return v;
    }
    return {};
}
} // namespace
QString GlobalTheme::displayName(const QString &locale) const
{
    const QString v = translated(translations, locale, "name");
    return v.isEmpty() ? name : v;
}
QString GlobalTheme::displayDescription(const QString &locale) const
{
    const QString v = translated(translations, locale, "description");
    return v.isEmpty() ? description : v;
}
QJsonObject GlobalTheme::toJson() const
{
    QJsonObject o{{"format", 2},
                  {"id", id},
                  {"name", name},
                  {"version", version},
                  {"author", author},
                  {"license", license},
                  {"description", description},
                  {"colors", completeColors(colors)}};
    if (!basedOn.isEmpty())
        o.insert("based_on", basedOn);
    if (!decoration.isEmpty())
        o.insert("decoration", decoration);
    if (!panel.isEmpty())
        o.insert("panel", panel);
    if (!menu.isEmpty())
        o.insert("menu", menu);
    if (!icons.isEmpty())
        o.insert("icons", icons);
    if (!cursor.isEmpty())
        o.insert("cursor", cursor);
    if (!gtkTheme.isEmpty())
        o.insert("gtk_theme", gtkTheme);
    if (!notifications.isEmpty())
        o.insert("notifications", notifications);
    if (!translations.isEmpty())
        o.insert("translations", translations);
    return o;
}
std::optional<GlobalTheme> GlobalTheme::fromJson(const QJsonObject &o, QString *error)
{
    auto fail = [&](const QString &why) -> std::optional<GlobalTheme>
    {
        if (error)
            *error = why;
        return std::nullopt;
    };
    if (o.value("format").toInt() != 2)
        return fail("theme.json: \"format\" must be 2");
    GlobalTheme t;
    t.id = o.value("id").toString();
    if (!idPattern().match(t.id).hasMatch())
        return fail("theme.json: \"id\" must be lowercase letters, digits and dashes (max. 48)");
    t.name = o.value("name").toString().trimmed().left(80);
    if (t.name.isEmpty())
        return fail("theme.json: \"name\" is missing");
    t.license = o.value("license").toString().trimmed();
    if (t.license.isEmpty())
        return fail(
            "theme.json: \"license\" is missing (themes made with Luvarek use GPL-3.0-or-later)");
    t.version = o.value("version").toString("1.0.0").left(20);
    t.author = o.value("author").toString().left(120);
    t.description = o.value("description").toString().left(600);
    t.basedOn = o.value("based_on").toObject();
    // dev29: only language codes and short texts.
    {
        static const QRegularExpression code(QStringLiteral("^[a-z]{2,3}(_[A-Z]{2})?$"));
        const auto tr = o.value("translations").toObject();
        for (auto it = tr.begin(); it != tr.end(); ++it)
        {
            if (!code.match(it.key()).hasMatch() || !it.value().isObject())
                continue;
            const auto v = it.value().toObject();
            QJsonObject clean;
            if (v.value("name").isString() && !v.value("name").toString().trimmed().isEmpty())
                clean.insert("name", v.value("name").toString().left(80));
            if (v.value("description").isString())
                clean.insert("description", v.value("description").toString().left(600));
            if (!clean.isEmpty())
                t.translations.insert(it.key(), clean);
        }
    }
    t.colors = o.value("colors").toObject();
    for (const char *k : {"Window", "WindowText", "Base", "Text", "Button", "ButtonText",
                          "Highlight", "HighlightedText"})
        if (!colorPattern().match(t.colors.value(k).toString()).hasMatch())
            return fail(QStringLiteral("theme.json: colour \"%1\" missing or not #rrggbb").arg(k));
    for (auto it = t.colors.begin(); it != t.colors.end(); ++it)
        if (!colorPattern().match(it.value().toString()).hasMatch())
            return fail(QStringLiteral("theme.json: colour \"%1\" is not #rrggbb").arg(it.key()));
    t.decoration = o.value("decoration").toObject();
    if (t.decoration.contains("style") && !validDecorationId(t.decoration.value("style").toString()))
        return fail(QStringLiteral("theme.json: decoration.style must be a decoration id"));
    t.panel = o.value("panel").toObject();
    t.menu = o.value("menu").toObject();
    auto name = [](const QString &v)
    { return v.contains('/') || v.contains("..") ? QString() : v.left(80); };
    t.icons = name(o.value("icons").toString());
    t.cursor = name(o.value("cursor").toString());
    t.gtkTheme = name(o.value("gtk_theme").toString());
    t.notifications = o.value("notifications").toString().left(30);
    return t;
}

// ---------------------------------------------------------------- listing

QString userGlobalThemeDir()
{
    return dataDir() + "/luvarek/global-themes";
}
QStringList globalThemeRoots()
{
    QStringList roots;
    for (const auto &r : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        roots << r + "/luvarek/global-themes";
    roots.removeDuplicates();
    return roots;
}
std::optional<GlobalTheme> loadGlobalTheme(const QString &dir, QString *error)
{
    const QString file = dir + "/theme.json";
    if (!QFileInfo(file).isFile())
    {
        if (error)
            *error = QStringLiteral("%1: no theme.json").arg(dir);
        return std::nullopt;
    }
    const auto o = readJson(file);
    if (o.isEmpty())
    {
        if (error)
            *error = QStringLiteral("%1: theme.json is not valid JSON (or larger than 256 KiB)")
                         .arg(file);
        return std::nullopt;
    }
    auto t = GlobalTheme::fromJson(o, error);
    if (t)
    {
        t->dir = QFileInfo(dir).absoluteFilePath();
        t->system = !t->dir.startsWith(userGlobalThemeDir());
    }
    return t;
}
QList<GlobalTheme> globalThemes()
{
    QList<GlobalTheme> out;
    QStringList seen;
    for (const auto &root : globalThemeRoots())
        for (const auto &entry :
             QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            if (auto t = loadGlobalTheme(entry.absoluteFilePath());
                t && t->id != QLatin1String(LegacyDefaultGlobalTheme) && !seen.contains(t->id))
            {
                seen << t->id;
                out << *t;
            }
    std::sort(out.begin(), out.end(), [](const GlobalTheme &a, const GlobalTheme &b)
              { return a.name.localeAwareCompare(b.name) < 0; });
    return out;
}
std::optional<GlobalTheme> findGlobalTheme(const QString &id)
{
    for (const auto &t : globalThemes())
        if (t.id == (id == QLatin1String(LegacyDefaultGlobalTheme)
                         ? QString::fromLatin1(DefaultGlobalTheme)
                         : id))
            return t;
    return std::nullopt;
}
namespace
{
// 0.1.6-dev8: files Luvarek itself generated for the legacy "luverak" ID. They are removed
// once nothing points at them, so Config does not list a second "Luvarek" with the old colours.
void removeLegacyDefaultThemeFiles(const QSettings &desktop)
{
    const QString legacy = QStringLiteral("global-") + QLatin1String(LegacyDefaultGlobalTheme);
    if (desktop.value("Appearance/Theme").toString() != QStringLiteral("external:") + legacy)
        QFile::remove(dataDir() + "/luvarek/themes/qt/" + legacy + ".json");
    if (readJson(configFile("menu.json"), 1024 * 1024).value("preset").toString() !=
        legacy + ".json")
        QFile::remove(dataDir() + "/luvarek/menu/presets/" + legacy + ".json");
}
} // namespace
QString applyDefaultGlobalThemeOnce(QString *error)
{
    QSettings desktop(configFile("desktop.conf"), QSettings::IniFormat);
    struct Cleanup
    {
        QSettings &desktop;
        ~Cleanup()
        {
            desktop.sync();
            removeLegacyDefaultThemeFiles(desktop);
        }
    } cleanup{desktop};
    // Migrate only the old official theme; preserve unrelated appearance choices.
    if (desktop.value("Appearance/Theme").toString() ==
        QStringLiteral("external:global-") + QLatin1String(LegacyDefaultGlobalTheme))
    {
        const auto theme = findGlobalTheme(QString::fromLatin1(DefaultGlobalTheme));
        if (!theme)
            return {};
        ApplyOptions options;
        options.windows = options.icons = options.notifications = options.panel = options.wallpaper = false;
        options.menu = readJson(configFile("menu.json"), 1024 * 1024).value("preset").toString() ==
                       QStringLiteral("global-") + QLatin1String(LegacyDefaultGlobalTheme) + ".json";
        if (!applyGlobalTheme(*theme, options, error))
            return {};
        desktop.sync();
        desktop.setValue("Appearance/DefaultTheme", QString::fromLatin1(DefaultGlobalTheme));
        desktop.sync();
        return QStringLiteral("migrated luvarek");
    }
    if (desktop.value("Appearance/DefaultTheme").toString() == QLatin1String(LegacyDefaultGlobalTheme))
    {
        desktop.setValue("Appearance/DefaultTheme", QString::fromLatin1(DefaultGlobalTheme));
        desktop.sync();
    }
    if (desktop.contains("Appearance/DefaultTheme"))
        return QStringLiteral("already done");
    if (desktop.contains("Appearance/Theme"))
    {
        // Chosen before (or saved by Config): never replaced by the default.
        const QString kept = desktop.value("Appearance/Theme").toString();
        desktop.setValue("Appearance/DefaultTheme", QStringLiteral("kept"));
        desktop.sync();
        return QStringLiteral("kept ") + kept;
    }
    const auto theme = findGlobalTheme(QString::fromLatin1(DefaultGlobalTheme));
    if (!theme)
        return {}; // luvarek-artwork not installed yet: try at the next login
    desktop.sync();
    // Do not mark the first-login setup complete before the artwork is available.
    if ((!theme->icons.isEmpty() && !iconThemeInstalled(theme->icons)) ||
        (!theme->cursor.isEmpty() && !iconThemeInstalled(theme->cursor)) ||
        (!theme->gtkTheme.isEmpty() && !installedGtkThemes().contains(theme->gtkTheme)))
        return {};
    ApplyOptions options;
    options.panel = !QFileInfo::exists(configFile("panel.conf"));
    if (!applyGlobalTheme(*theme, options, error))
        return {};
    QSettings after(configFile("desktop.conf"), QSettings::IniFormat);
    after.setValue("Appearance/DefaultTheme", QString::fromLatin1(DefaultGlobalTheme));
    after.sync();
    return QStringLiteral("applied ") + QString::fromLatin1(DefaultGlobalTheme);
}
QString currentGlobalThemeId()
{
    const QString theme = appearance();
    return theme.startsWith("external:global-")
               ? theme.mid(QStringLiteral("external:global-").size())
               : QString();
}
QString adwGtk3Dir()
{
    const auto env = qEnvironmentVariable("LUVAREK_ADW_GTK3_DIR");
    return env.isEmpty() ? QStringLiteral("/usr/share/luvarek/adw-gtk3") : env;
}

// ---------------------------------------------------------------- apply

QString GlobalTheme::wallpaper() const
{
    for(const auto &name: {"wallpaper.jpg", "wallpaper.png", "wallpaper.svg", "wallpaper.jpeg", "wallpaper.webp"}) {
        const QString path=QDir(dir).absoluteFilePath(name);
        if(QFileInfo(path).isFile() && QImageReader(path).canRead()) return path;
    }
    return {};
}

bool applyGlobalTheme(const GlobalTheme &t, const ApplyOptions &opt, QString *error)
{
    QSettings desktop(configFile("desktop.conf"), QSettings::IniFormat);
    const auto colors = completeColors(t.colors);
    const bool haveIcons = iconThemeInstalled(t.icons), haveCursor = iconThemeInstalled(t.cursor);
    const QString gtkThemeName = (!t.gtkTheme.isEmpty() && installedGtkThemes().contains(t.gtkTheme))
                                     ? t.gtkTheme : t.gtkName();
    if (opt.colors)
    {
        if (gtkThemeName != t.gtkTheme || t.gtkTheme.isEmpty())
        {
        // 1. GTK3: adw-gtk3 recoloured from the theme's colours (as the built-in themes).
        const bool light = !t.dark();
        QFile base(adwGtk3Dir() + (light ? "/gtk-light.css" : "/gtk-dark.css"));
        if (!base.open(QIODevice::ReadOnly))
        {
            if (error)
                *error =
                    QStringLiteral("missing %1 (part of luvarek-desktop)").arg(base.fileName());
            return false;
        }
        QString cssError;
        const QByteArray css =
            gtkThemeCss(t.scheme(), QString::fromUtf8(base.readAll()), &cssError).toUtf8();
        if (css.isEmpty())
        {
            if (error)
                *error = cssError;
            return false;
        }
        const QString gtkDir = dataDir() + "/themes/" + t.gtkName();
        const QByteArray index =
            QStringLiteral("[Desktop Entry]\nType=X-GNOME-Metatheme\nName=%1\nComment=Generated by "
                           "Luvarek from the global theme \"%2\" (adw-gtk3, LGPL-2.1-or-later)\n\n"
                           "[X-GNOME-Metatheme]\nGtkTheme=%1\n")
                .arg(t.gtkName(), t.name)
                .toUtf8();
        if (!writeFile(gtkDir + "/gtk-3.0/gtk.css", css, error) ||
            !writeFile(gtkDir + "/gtk-3.0/gtk-dark.css", css, error) ||
            !writeFile(gtkDir + "/index.theme", index, error))
            return false;
        QFile::remove(gtkDir + "/gtk-3.0/assets");
        // Installed: <dir>/assets; source tree (LUVAREK_ADW_GTK3_DIR=third_party/adw-gtk3):
        // <dir>/src/assets.
        const QString assets = QFileInfo(adwGtk3Dir() + "/assets").isDir()
                                   ? adwGtk3Dir() + "/assets"
                                   : adwGtk3Dir() + "/src/assets";
        QFile::link(assets, gtkDir + "/gtk-3.0/assets");
        }
        // 2. Qt: the theme as a format-1 external palette, so the session, the style
        //    plugin and every Luvarek program use it exactly like other external themes.
        QJsonObject external{{"format", 1},
                             {"id", "global-" + t.id},
                             {"name", t.name},
                             {"gtk", gtkThemeName},
                             {"palette", colors}};
        if (haveIcons)
            external.insert("icons", t.icons);
        if (haveCursor)
            external.insert("cursor", t.cursor);
        if (!t.menu.isEmpty())
            external.insert("menu", "global-" + t.id + ".json");
        if (!writeFile(dataDir() + "/luvarek/themes/qt/global-" + t.id + ".json",
                       QJsonDocument(external).toJson(QJsonDocument::Indented), error))
            return false;
        desktop.setValue("Appearance/Theme", "external:global-" + t.id);
        auto gtk = GtkPreferences::read();
        gtk.theme = gtkThemeName;
        if (opt.icons && haveIcons)
            gtk.icons = t.icons;
        if (opt.icons && haveCursor)
            gtk.cursor = t.cursor;
        gtk.sync = true;
        // dev27-fix2: GTK3 programs change theme while running only through XSETTINGS.
        // With xsettingsd installed the session runs it and reloads it on every change.
        if (!QStandardPaths::findExecutable("xsettingsd").isEmpty())
            gtk.xsettings = true;
        QString gtkError;
        if (!gtk.write(&gtkError) && error)
            *error = gtkError; // not fatal: Qt side is applied
        // GtkPreferences::write() only writes GTK's own files; Config and the session read
        // these keys, so without them the next "OK" in Config would turn GTK sync off.
        desktop.setValue("Appearance/GtkTheme", gtk.theme);
        desktop.setValue("Appearance/SyncGtk", true);
        desktop.setValue("Appearance/XSettings", gtk.xsettings);
        desktop.setValue("Appearance/IconTheme", gtk.icons);
        desktop.setValue("Appearance/CursorTheme", gtk.cursor);
    }
    else if (opt.icons)
    {
        auto gtk = GtkPreferences::read();
        if (haveIcons)
            gtk.icons = t.icons;
        if (haveCursor)
            gtk.cursor = t.cursor;
        gtk.write();
        desktop.setValue("Appearance/IconTheme", gtk.icons);
        desktop.setValue("Appearance/CursorTheme", gtk.cursor);
    }
    if (opt.windows && !t.decoration.isEmpty())
    {
        const auto d = t.decoration;
        if (d.contains("title_height"))
            desktop.setValue("Windows/TitleHeight",
                             std::clamp(d.value("title_height").toInt(36), 24, 64));
        if (d.contains("border"))
            desktop.setValue("Windows/Border", std::clamp(d.value("border").toInt(2), 0, 8));
        if (d.contains("buttons"))
            desktop.setValue("Windows/ButtonsLeft", d.value("buttons").toString() == "left");
        if (d.contains("corner_radius"))
            desktop.setValue("Compositor/Radius", std::clamp(d.value("corner_radius").toInt(12), 0, 30));
    }
    if (opt.windows)
    {
        // 0.1.4-44: the theme's window decoration (themes/decorations); a theme without one
        // gets the built-in title bar, as its author saw it. A missing decoration is not an
        // error: the window manager falls back to the built-in one.
        const QString style = t.decoration.value("style").toString();
        if (validDecorationId(style))
            desktop.setValue("Windows/Decoration", style);
        else
            desktop.remove("Windows/Decoration");
    }
    desktop.sync();
    if (opt.menu && !t.menu.isEmpty())
    {
        // The preset goes next to the user's data, where the menu (dev27) looks first.
        if (!writeFile(dataDir() + "/luvarek/menu/presets/global-" + t.id + ".json",
                       QJsonDocument(t.menu).toJson(QJsonDocument::Indented), error))
            return false;
        auto user = readJson(configFile("menu.json"), 1024 * 1024);
        user.insert("preset", "global-" + t.id + ".json");
        if (!writeFile(configFile("menu.json"), QJsonDocument(user).toJson(QJsonDocument::Indented),
                       error))
            return false;
    }
    if (opt.notifications && !t.notifications.isEmpty())
    {
        auto n = NotifySettings::read();
        n.theme = t.notifications;
        n.write();
    }
    if (opt.panel && !t.panel.isEmpty())
    {
        auto p = PanelSettings::read();
        const auto j = t.panel;
        if (j.value("style").toString() == "classic" || j.value("style").toString() == "essora")
            p.style = j.value("style").toString();
        if (j.contains("menu_icon_size"))
            p.menuSize = std::clamp(j.value("menu_icon_size").toInt(38), 16, 64);
        if (j.value("position").toString() == "top" || j.value("position").toString() == "bottom")
            p.position = j.value("position").toString();
        if (j.contains("height"))
            p.height = std::clamp(j.value("height").toInt(48), 24, 96);
        if (j.contains("icon_size"))
            p.icons = std::clamp(j.value("icon_size").toInt(32), 16, 64);
        p.write();
    }
    if(opt.wallpaper && !t.wallpaper().isEmpty()) {
        // ROX owns the desktop. Persist its known wallpaper setting, not the X root pixmap.
        QSettings rox(QSettings::NativeFormat,QSettings::UserScope,"ROX-Filer2","rox-filer2-qt");
        rox.setValue("desktop-shell/wallpaper",t.wallpaper());
        // Current ROX Qt reads external preferences on its existing 4.5 s poll.
        // Keep the user's scaling mode and request an immediate desktop refresh as well.
        rox.setValue("desktop-shell/externalRefresh",true);
        rox.sync();
        if(rox.status()!=QSettings::NoError){if(error)*error=QStringLiteral("Could not save ROX wallpaper settings");return false;}
        const auto executable=QStandardPaths::findExecutable(QStringLiteral("rox-filer2-qt"));
        if(!executable.isEmpty() && !qEnvironmentVariableIsEmpty("DISPLAY"))
            QProcess::startDetached(executable,{QStringLiteral("--desktop-refresh")});
    }
    return true;
}

// ---------------------------------------------------------------- files

namespace
{
QString runTar(const QStringList &args, int *code)
{
    QProcess tar;
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C");
    tar.setProcessEnvironment(env);
    tar.start("tar", args);
    if (!tar.waitForFinished(30000))
    {
        tar.kill();
        *code = -1;
        return {};
    }
    *code = tar.exitStatus() == QProcess::NormalExit ? tar.exitCode() : -1;
    return QString::fromUtf8(tar.readAllStandardOutput());
}
bool allowedFile(const QString &relative)
{
    static const QRegularExpression ok(
        QStringLiteral("^(theme\\.json|LICENSE|CREDITS(\\.md)?|README(\\.md)?|preview\\.png|"
                       "wallpaper\\.(png|jpg|jpeg|webp|svg)|source/[A-Za-z0-9._ -]+)$"));
    return ok.match(relative).hasMatch();
}
} // namespace

bool installGlobalTheme(const QString &input, QString *error, QString *installedId)
{
    auto fail = [&](const QString &why)
    {
        if (error)
            *error = why;
        return false;
    };
    QTemporaryDir tmp;
    if (!tmp.isValid())
        return fail("cannot create a temporary folder");
    QString source;
    if (QFileInfo(input).isDir())
        source = QFileInfo(input).absoluteFilePath();
    else
    {
        int code = 0;
        const QString listing = runTar({"-tvzf", input}, &code);
        if (code != 0)
            return fail(QStringLiteral("%1 is not a .luvarek-theme (tar.gz) file").arg(input));
        // "-rw-r--r-- user/group 1234 2026-11-26 14:00 dir/file"
        static const QRegularExpression line(
            QStringLiteral("^(\\S)\\S*\\s+\\S+\\s+(\\d+)\\s+\\S+\\s+\\S+\\s+(.+)$"));
        QString top;
        qint64 total = 0;
        int entries = 0;
        for (const auto &raw : listing.split('\n', Qt::SkipEmptyParts))
        {
            const auto m = line.match(raw);
            if (!m.hasMatch())
                return fail(QStringLiteral("unexpected archive entry: %1").arg(raw));
            const QString type = m.captured(1), path = m.captured(3);
            if (type != "-" && type != "d")
                return fail(
                    QStringLiteral("links and special files are not allowed: %1").arg(path));
            if (path.startsWith('/') || path.split('/').contains(".."))
                return fail(QStringLiteral("unsafe path in archive: %1").arg(path));
            const QString first = path.section('/', 0, 0);
            // Only what a theme may contain: a script or a binary in a theme is a red flag.
            const QString rel = path.section('/', 1).chopped(path.endsWith('/') ? 1 : 0);
            if (!rel.isEmpty() && (type == "-" ? !allowedFile(rel) : rel != "source"))
                return fail(
                    QStringLiteral("files of this kind are not allowed in a theme: %1").arg(path));
            if (top.isEmpty())
                top = first;
            else if (first != top)
                return fail("the archive must contain one theme folder");
            total += m.captured(2).toLongLong();
            if (++entries > 200 || total > 20 * 1024 * 1024)
                return fail("the archive is too large (max. 200 files, 20 MiB)");
        }
        if (top.isEmpty())
            return fail("empty archive");
        runTar({"-xzf", input, "-C", tmp.path(), "--no-same-owner", "--no-same-permissions"},
               &code);
        if (code != 0)
            return fail("could not extract the archive");
        source = tmp.path() + "/" + top;
    }
    QString why;
    auto t = loadGlobalTheme(source, &why);
    if (!t)
        return fail(why);
    if (t->id == QLatin1String(LegacyDefaultGlobalTheme))
        return fail(QStringLiteral("\"%1\" is the old copy of the official Luvarek theme; "
                                   "the installed \"%2\" theme replaces it")
                        .arg(QLatin1String(LegacyDefaultGlobalTheme),
                             QLatin1String(DefaultGlobalTheme)));
    // Copy only the files a theme may contain.
    const QString target = userGlobalThemeDir() + "/" + t->id;
    if (QFileInfo(target).absoluteFilePath() == QFileInfo(source).absoluteFilePath())
        return fail("this theme is already installed there");
    const QString staging = target + ".installing";
    QDir(staging).removeRecursively();
    QDirIterator it(source, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        const QString file = it.next();
        const QString rel = QDir(source).relativeFilePath(file);
        if (!allowedFile(rel) || it.fileInfo().isSymLink())
            continue;
        QDir().mkpath(QFileInfo(staging + "/" + rel).absolutePath());
        if (!QFile::copy(file, staging + "/" + rel))
            return fail(QStringLiteral("cannot copy %1").arg(rel));
    }
    QDir(target).removeRecursively();
    if (!QDir().rename(staging, target))
        return fail(QStringLiteral("cannot install into %1").arg(target));
    if (installedId)
        *installedId = t->id;
    return true;
}

bool removeGlobalTheme(const QString &id, QString *error)
{
    const QString dir = userGlobalThemeDir() + "/" + id;
    if (!idPattern().match(id).hasMatch() || !QFileInfo(dir + "/theme.json").exists())
    {
        if (error)
            *error = QStringLiteral("%1 is not a theme installed by this user").arg(id);
        return false;
    }
    return QDir(dir).removeRecursively();
}

bool saveGlobalTheme(const GlobalTheme &t, const QString &dir, QString *error)
{
    if (!writeFile(dir + "/theme.json", QJsonDocument(t.toJson()).toJson(QJsonDocument::Indented),
                   error))
        return false;
    if (t.gpl3() && !QFileInfo::exists(dir + "/LICENSE"))
        return writeFile(dir + "/LICENSE", gplText().toUtf8(), error);
    return true;
}

bool exportGlobalTheme(const GlobalTheme &t, const QString &file, QString *error)
{
    QTemporaryDir tmp;
    const QString stage = tmp.path() + "/" + t.id;
    QDir().mkpath(stage);
    QDirIterator it(t.dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        const QString src = it.next(), rel = QDir(t.dir).relativeFilePath(src);
        if (!allowedFile(rel) || rel == "theme.json")
            continue;
        QDir().mkpath(QFileInfo(stage + "/" + rel).absolutePath());
        QFile::copy(src, stage + "/" + rel);
    }
    if (!saveGlobalTheme(t, stage, error))
        return false;
    int code = 0;
    runTar({"-czf", file, "--owner=0", "--group=0", "--numeric-owner", "-C", tmp.path(), t.id},
           &code);
    if (code != 0)
    {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(file);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- create

QString slugify(const QString &name)
{
    QString s = name.normalized(QString::NormalizationForm_KD).toLower();
    QString out;
    for (const QChar c : s)
        if (c.isLetterOrNumber() && c.unicode() < 128)
            out += c;
        else if (!out.endsWith('-') && !out.isEmpty())
            out += '-';
    while (out.endsWith('-'))
        out.chop(1);
    return out.left(48).isEmpty() ? QStringLiteral("theme") : out.left(48);
}

GlobalTheme globalThemeFromCurrent(const QString &name, const QString &author,
                                   const QString &description, bool includePanel)
{
    GlobalTheme t;
    t.name = name.trimmed().left(80);
    t.id = slugify(t.name);
    t.author = author.trimmed();
    t.description = description.trimmed();
    t.license = kCreatedThemeLicense;
    // Colours: what the desktop uses now.
    const QString current = appearance();
    QPalette p;
    if (const auto *s = colorScheme(current))
        p = paletteFor(*s);
    else if (current.startsWith("external:"))
        p = externalPalette(current);
    else if (current == "gtk3")
        p = gtkPalette();
    else
        p = steelPalette();
    const QHash<QString, QPalette::ColorRole> roles{{"Window", QPalette::Window},
                                                    {"WindowText", QPalette::WindowText},
                                                    {"Base", QPalette::Base},
                                                    {"AlternateBase", QPalette::AlternateBase},
                                                    {"Text", QPalette::Text},
                                                    {"Button", QPalette::Button},
                                                    {"ButtonText", QPalette::ButtonText},
                                                    {"Highlight", QPalette::Highlight},
                                                    {"HighlightedText", QPalette::HighlightedText},
                                                    {"ToolTipBase", QPalette::ToolTipBase},
                                                    {"ToolTipText", QPalette::ToolTipText},
                                                    {"Link", QPalette::Link},
                                                    {"LinkVisited", QPalette::LinkVisited},
                                                    {"BrightText", QPalette::BrightText},
                                                    {"Light", QPalette::Light},
                                                    {"Midlight", QPalette::Midlight},
                                                    {"Mid", QPalette::Mid},
                                                    {"Dark", QPalette::Dark},
                                                    {"Shadow", QPalette::Shadow},
                                                    {"PlaceholderText", QPalette::PlaceholderText}};
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        t.colors.insert(it.key(), p.color(QPalette::Active, it.value()).name());
    t.colors.insert("DisabledText", p.color(QPalette::Disabled, QPalette::Text).name());
    // A theme derived from a GPL-3.0-only theme cannot be relicensed "or later".
    if (const auto from = currentGlobalThemeId(); !from.isEmpty())
        if (const auto base = findGlobalTheme(from))
        {
            t.basedOn = QJsonObject{
                {"name", base->name}, {"author", base->author}, {"license", base->license}};
            if (base->license == "GPL-3.0-only")
                t.license = "GPL-3.0-only";
        }
    QSettings desktop(configFile("desktop.conf"), QSettings::IniFormat);
    t.decoration = QJsonObject{
        {"title_height", desktop.value("Windows/TitleHeight", 36).toInt()},
        {"border", desktop.value("Windows/Border", 2).toInt()},
        {"buttons", desktop.value("Windows/ButtonsLeft", false).toBool() ? "left" : "right"},
        {"corner_radius", desktop.value("Compositor/Radius", 12).toInt()}};
    if (const QString style = desktop.value("Windows/Decoration").toString(); validDecorationId(style))
        t.decoration.insert("style", style);
    const auto menu = menu::theme();
    for (const char *k : {"layout", "window", "colors"})
        if (menu.contains(k))
            t.menu.insert(k, menu.value(k));
    if (!t.menu.isEmpty())
        t.menu.insert("name", t.name);
    const auto gtk = GtkPreferences::read();
    t.icons = gtk.icons;
    t.cursor = gtk.cursor;
    t.notifications = NotifySettings::read().theme;
    if (includePanel)
    {
        const auto panel = PanelSettings::read();
        t.panel = QJsonObject{
            {"position", panel.position}, {"height", panel.height}, {"icon_size", panel.icons},
            {"menu_icon_size", panel.menuSize}, {"style", panel.style}};
    }
    return t;
}

QStringList catalogProblems(const QString &input)
{
    const QString dir =
        QFileInfo(input).absoluteFilePath(); // relativeFilePath() needs both absolute
    QStringList problems;
    QString why;
    const auto t = loadGlobalTheme(dir, &why);
    if (!t)
        return {why};
    if (!t->gpl3())
        problems << QStringLiteral("license must be GPL-3.0-only or GPL-3.0-or-later (is \"%1\")")
                        .arg(t->license);
    if (!QFileInfo(dir + "/LICENSE").isFile())
        problems << "LICENSE (the GPL-3 text) is missing";
    if (!QFileInfo(dir + "/preview.png").isFile())
        problems << "preview.png is missing";
    else if (QFileInfo(dir + "/preview.png").size() > 2 * 1024 * 1024)
        problems << "preview.png is larger than 2 MiB";
    if (t->author.isEmpty())
        problems << "author is missing";
    if (QFileInfo(dir).fileName() != t->id)
        problems << QStringLiteral("the folder must be named like the id (%1)").arg(t->id);
    {
        // fromJson() drops bad translations silently; the catalog says which.
        QFile f(dir + "/theme.json");
        const auto raw = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.read(256 * 1024))
                                                           .object()
                                                           .value("translations")
                                                           .toObject()
                                                     : QJsonObject();
        for (auto it = raw.begin(); it != raw.end(); ++it)
            if (!t->translations.contains(it.key()))
                problems << QStringLiteral(
                                "translation \"%1\" ignored (use a code like es or pt_BR "
                                "with a name and/or description)")
                                .arg(it.key());
    }
    QDirIterator it(dir, QDir::Files | QDir::System | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        const QString file = it.next(), rel = QDir(dir).relativeFilePath(file);
        if (it.fileInfo().isSymLink())
            problems << QStringLiteral("symbolic link not allowed: %1").arg(rel);
        else if (!allowedFile(rel))
            problems << QStringLiteral("file not allowed in a theme: %1").arg(rel);
    }
    for (const auto &[a, b] : {std::pair<const char *, const char *>{"Window", "WindowText"},
                               {"Base", "Text"},
                               {"Highlight", "HighlightedText"},
                               {"Button", "ButtonText"}})
    {
        const auto c = completeColors(t->colors);
        if (contrast(QColor(c.value(a).toString()), QColor(c.value(b).toString())) < 4.5)
            problems << QStringLiteral("contrast %1/%2 is below 4.5:1").arg(a, b);
    }
    return problems;
}
} // namespace luvarek
