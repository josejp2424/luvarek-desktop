// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "i18n.hpp"
#include "docksettings.hpp"
#include "rsssettings.hpp"
#include <QFileInfo>
#include <QDir>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QLocale>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <algorithm>
namespace luvarek
{
// dev26: Luvarek's menu icons (/usr/share/luvarek/icons-menu). The lime-yellow one
// is the default; a MenuIcon chosen by the user always wins.
inline QString menuIconDir()
{
    const QString env = qEnvironmentVariable("LUVAREK_MENU_ICON_DIR");
    return env.isEmpty() ? QStringLiteral("/usr/share/luvarek/icons-menu") : env;
}
inline QString defaultMenuIcon()
{
    const QString icon = menuIconDir() + "/luvarek-menu-amarillo-lima.png";
    return QFileInfo::exists(icon) ? icon : QStringLiteral("/usr/share/luvarek/luvarek-menu.svg");
}
// The Essora panel uses its leaf logo only when the user has not chosen one.
inline QString panelMenuIcon(const QString &style, const QString &custom)
{
    if (!custom.isEmpty()) return custom;
    if (style == "essora") {
        const auto leaf = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
            "icons/Luvarek-Essora/scalable/apps/luvarek.svg");
        if (!leaf.isEmpty()) return leaf;
    }
    return defaultMenuIcon();
}
inline QString configDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/luvarek";
}
inline QString launcherIconName(const QString &value)
{
    if (!QFileInfo(value).isAbsolute()) return value;
    const auto path = QDir::cleanPath(value);
    QStringList roots{QStringLiteral("/usr/share/icons"), QStringLiteral("/usr/local/share/icons"),
                      QDir::homePath()+"/.icons", QStringLiteral("/var/lib/flatpak/exports/share/icons"),
                      QDir::homePath()+"/.local/share/flatpak/exports/share/icons"};
    for (const auto &root : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        roots << root+"/icons";
    const auto file = QFileInfo(path);
    const QStringList suffixes{"svg", "svgz", "png", "xpm", "ico", "webp", "jpg", "jpeg", "bmp"};
    if (!suffixes.contains(file.suffix().toLower())) return value;
    for (const auto &root : roots)
        if (path.startsWith(QDir::cleanPath(root)+"/") &&
            path.mid(QDir::cleanPath(root).size()+1).count('/') >= 2)
            return file.completeBaseName();
    return value;
}
struct PanelLauncher
{
    QString name, command, icon;
    bool operator==(const PanelLauncher &) const = default;
};
inline QList<PanelLauncher> defaultLaunchers()
{
    return {{"Package Manager", "edpkg-gui", "system-software-install"},
            {"File Manager", "rox-filer2-qt", "system-file-manager"},
            {"Terminal", "essoraterm", "utilities-terminal"},
            {"Web Browser", "essora-browser", "web-browser"}};
}
// dev31: the panel is a row of pieces, in the order of PanelSettings::layout. A piece that is
// not in the list is not shown. Spacers and separators may appear more than once.
namespace pieces
{
inline const QStringList &all()
{
    static const QStringList ids{"menu",  "launchers", "tasks",  "tray",
                                 "clock", "cpu",       "spacer", "separator"};
    return ids;
}
inline QStringList defaults()
{
    return {"menu", "launchers", "tasks", "tray", "clock"};
}
inline bool repeatable(const QString &id)
{
    return id == QLatin1String("spacer") || id == QLatin1String("separator");
}
// Unknown ids out, single pieces once, at most 40 entries.
inline QStringList clean(const QStringList &in)
{
    QStringList out;
    for (const auto &raw : in)
    {
        const QString id = raw.trimmed().toLower();
        if (all().contains(id) && (repeatable(id) || !out.contains(id)) && out.size() < 40)
            out << id;
    }
    return out;
}
// Where a piece goes when added back: after the nearest piece that comes before it in the
// default order, else at the start.
inline QStringList withPiece(QStringList layout, const QString &id)
{
    if (!all().contains(id) || (!repeatable(id) && layout.contains(id)))
        return layout;
    const QStringList order = defaults();
    int at = int(layout.size());
    if (order.contains(id))
    {
        at = 0;
        for (int i = int(order.indexOf(id)) - 1; i >= 0; --i)
            if (const int found = int(layout.indexOf(order[i])); found >= 0)
            {
                at = found + 1;
                break;
            }
    }
    else
    {
        // The CPU monitor, spacers and separators: after the taskbar, before the tray or
        // clock that follows it; else at the end.
        const int tasks = int(layout.indexOf("tasks"));
        for (int i = tasks + 1; tasks >= 0 && i < layout.size(); ++i)
            if (layout[i] == "tray" || layout[i] == "clock")
            {
                at = i;
                break;
            }
    }
    layout.insert(at, id);
    return layout;
}
// Shown in Config.
inline QString name(const QString &id)
{
    static const QHash<QString, const char *> names{
        {"menu", LTR_NOOP("Menu button")},
        {"launchers", LTR_NOOP("Launchers")},
        {"tasks", LTR_NOOP("Taskbar")},
        {"tray", LTR_NOOP("System tray")},
        {"clock", LTR_NOOP("Clock")},
        {"cpu", LTR_NOOP("CPU monitor")},
        {"spacer", LTR_NOOP("Flexible space")},
        {"separator", LTR_NOOP("Separator")}};
    const auto it = names.find(id);
    return it == names.end() ? id : ltr(it.value());
}
} // namespace pieces

struct PanelSettings
{
    DockSettings dock;
    QList<PanelLauncher> programs = defaultLaunchers();
    int width = 100, height = 48, icons = 32, menuSize = 38;
    QString position = "bottom", alignment = "center", mode = "both", taskMode = "both",
            text = "LUVAREK", icon;
    QString style = "classic";
    bool menu = true, workspaces = true, launchers = true, tasks = true, tray = true, clock = true;
    // dev31: order and presence of the pieces. menu, launchers, tasks, tray and clock above
    // follow it (they are kept for the code that reads them and for older versions).
    QStringList layout = pieces::defaults();
    void syncPieces()
    {
        layout = pieces::clean(layout);
        menu = layout.contains("menu");
        launchers = layout.contains("launchers");
        tasks = layout.contains("tasks");
        tray = layout.contains("tray");
        clock = layout.contains("clock");
    }
    // dev23: date under the time, pinned+running launchers as one task (Plasma, off by
    // default since dev23-fix1: running windows always appear in the taskbar),
    // one panel per monitor, each monitor's panel listing its own windows.
    bool clockDate = true, mergeLaunchers = false, allScreens = true, screenTasks = true;
    // dev25: Google News headlines in the clock's calendar popup, and their region
    // ("auto" follows the system language, otherwise a locale such as es_AR).
    bool news = true;
    QString newsRegion = "auto";
    // dev31: the name in the news header ("LUVAREK / NEWS"); another distribution puts its own.
    QString newsName = "Luvarek";
    bool rssEnabled = false;
    QList<RssFeed> rssFeeds = defaultRssFeeds();
    // dev25: the panel handles the volume and brightness keys (with an OSD).
    bool mediaKeys = true;
    // dev26: the program the volume applet opens ("Mixer…"); essora-audio by default.
    QString mixer = "essora-audio";
    // dev29: clipboard history in the tray; how many entries; kept across sessions.
    bool systemMonitor = false;
    bool clipboard = true, clipboardRemember = true;
    int clipboardSize = 30;
    // dev30: a picture of the window (and playback controls) when the pointer rests on a
    // task; the top-left corner of the screen opens the overview.
    bool previews = true, hotCorner = true;
    int effectiveHeight() const
    {
        if (style == "essora")
            return std::max({height, icons + 14, menu && mode != "text" ? menuSize + 14 : 0});
        return std::max({height, icons + 6, menu && mode != "text" ? menuSize + 10 : 0});
    }
    bool operator==(const PanelSettings &) const = default;
    static PanelSettings read()
    {
        QSettings s(configDir() + "/panel.conf", QSettings::IniFormat);
        s.sync(); // import changes written by the running configuration dialog
        PanelSettings p;
        p.dock = DockSettings::read(s);
        const bool factoryDock=p.dock.mode=="dock" && p.dock.presentation!="complete";
        if(factoryDock){p.height=40;p.icons=24;p.menuSize=36;p.mode="icon";}
        s.beginGroup("Panel");
        p.style = s.value("Style", factoryDock?"essora":"classic").toString() == "essora" ? "essora" : "classic";
        p.width = std::clamp(s.value("Width", p.width).toInt(), 30, 100);
        p.height = std::clamp(s.value("Height", p.height).toInt(), 24, 100);
        p.icons = std::clamp(s.value("IconSize", p.icons).toInt(), 16, 64);
        p.menuSize = std::clamp(s.value("MenuIconSize", p.menuSize).toInt(), 16, 64);
        p.position = s.value("Position", p.position).toString();
        p.alignment = s.value("Alignment", p.alignment).toString();
        p.mode = s.value("MenuMode", p.mode).toString();
        p.taskMode = s.value("TaskMode", p.taskMode).toString();
        if (p.taskMode != "icon")
            p.taskMode = "both";
        p.text = s.value("MenuText", p.text).toString();
        p.icon = s.value("MenuIcon", p.icon).toString();
        p.menu = s.value("ShowMenu", true).toBool();
        p.workspaces = s.value("ShowWorkspaces", true).toBool();
        p.launchers = s.value("ShowLaunchers", true).toBool();
        p.tasks = s.value("ShowTasks", true).toBool();
        p.tray = s.value("ShowTray", true).toBool();
        p.clock = s.value("ShowClock", true).toBool();
        p.clockDate = s.value("ShowDate", true).toBool();
        p.mergeLaunchers = s.value("MergeLaunchers", false).toBool();
        p.allScreens = s.value("AllScreens", true).toBool();
        p.screenTasks = s.value("TasksOnOwnScreen", true).toBool();
        p.news = s.value("ShowNews", true).toBool();
        p.newsRegion = s.value("NewsRegion", p.newsRegion).toString();
        p.newsName = s.value("NewsName", p.newsName).toString().simplified().left(24);
        p.rssEnabled = s.value("ShowRss", false).toBool();
        p.rssFeeds = decodeRssFeeds(s.value("RssFeeds", encodeRssFeeds(defaultRssFeeds())).toByteArray());
        p.mediaKeys = s.value("MediaKeys", true).toBool();
        p.mixer = s.value("AudioMixer", p.mixer).toString().trimmed();
        p.systemMonitor = s.value("SystemMonitor", false).toBool();
        p.clipboard = s.value("Clipboard", true).toBool();
        p.clipboardRemember = s.value("ClipboardRemember", true).toBool();
        p.clipboardSize = std::clamp(s.value("ClipboardSize", 30).toInt(), 5, 200);
        p.previews = s.value("TaskPreviews", true).toBool();
        p.hotCorner = s.value("HotCorner", true).toBool();
        if (s.contains("Layout"))
            p.layout = pieces::clean(s.value("Layout").toString().split(',', Qt::SkipEmptyParts));
        else
        {
            // Before dev31: the default order, without the pieces that were turned off.
            p.layout.clear();
            const bool shown[] = {p.menu, p.launchers, p.tasks || p.workspaces, p.tray, p.clock};
            for (int i = 0; i < 5; ++i)
                if (shown[i])
                    p.layout << pieces::defaults()[i];
        }
        p.syncPieces();
        if (p.mixer.isEmpty())
            p.mixer = "essora-audio";
        if (s.contains("LaunchersJson"))
        {
            auto doc = QJsonDocument::fromJson(s.value("LaunchersJson").toByteArray());
            if (doc.isArray())
            {
                p.programs.clear();
                for (const auto &value : doc.array())
                {
                    const auto o = value.toObject();
                    const auto cmd = o.value("command").toString().trimmed();
                    if (!cmd.isEmpty())
                        p.programs.append(PanelLauncher{o.value("name").toString(), cmd,
                                                        launcherIconName(o.value("icon").toString())});
                }
            }
        }
        return p;
    }
    void write() const
    {
        QSettings s(configDir() + "/panel.conf", QSettings::IniFormat);
        s.beginGroup("Panel");
        s.setValue("Style", style == "essora" ? "essora" : "classic");
        s.setValue("Width", width);
        s.setValue("Height", height);
        s.setValue("IconSize", icons);
        s.setValue("MenuIconSize", menuSize);
        s.setValue("Position", position);
        s.setValue("Alignment", alignment);
        s.setValue("MenuMode", mode);
        s.setValue("TaskMode", taskMode);
        s.setValue("MenuText", text);
        s.setValue("MenuIcon", icon);
        s.setValue("ShowMenu", layout.contains("menu"));
        s.setValue("ShowWorkspaces", workspaces);
        s.setValue("ShowLaunchers", layout.contains("launchers"));
        s.setValue("ShowTasks", layout.contains("tasks"));
        s.setValue("ShowTray", layout.contains("tray"));
        s.setValue("ShowClock", layout.contains("clock"));
        s.setValue("ShowDate", clockDate);
        s.setValue("MergeLaunchers", mergeLaunchers);
        s.setValue("AllScreens", allScreens);
        s.setValue("TasksOnOwnScreen", screenTasks);
        s.setValue("ShowNews", news);
        s.setValue("NewsRegion", newsRegion);
        s.setValue("NewsName", newsName.simplified().left(24));
        s.setValue("ShowRss", rssEnabled);
        s.setValue("RssFeeds", encodeRssFeeds(rssFeeds));
        s.setValue("MediaKeys", mediaKeys);
        s.setValue("AudioMixer", mixer);
        s.setValue("SystemMonitor", systemMonitor);
        s.setValue("Clipboard", clipboard);
        s.setValue("ClipboardRemember", clipboardRemember);
        s.setValue("ClipboardSize", clipboardSize);
        s.setValue("TaskPreviews", previews);
        s.setValue("HotCorner", hotCorner);
        s.setValue("Layout", pieces::clean(layout).join(','));
        QJsonArray list;
        for (const auto &a : programs)
            list.append(QJsonObject{{"name", a.name}, {"command", a.command}, {"icon", launcherIconName(a.icon)}});
        s.setValue("LaunchersJson", QJsonDocument(list).toJson(QJsonDocument::Compact));
        s.endGroup();
        s.sync();
    }
};
} // namespace luvarek
