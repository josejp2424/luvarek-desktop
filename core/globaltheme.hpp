// SPDX-License-Identifier: GPL-3.0-or-later
// dev27: Luvarek global themes. A theme is data only —
// JSON and images, never code — in a folder with theme.json, LICENSE and an optional
// preview.png, shared as a .luvarek-theme file (tar.gz). Applying one sets colours
// (Qt, window frames, panel, menu and a generated GTK3 theme), window decoration,
// menu, icons, cursor, notification theme and optionally the panel layout.
//
//   ~/.local/share/luvarek/global-themes/<id>/   (user, installed or created)
//   /usr/share/luvarek/global-themes/<id>/       (packages, e.g. luvarek-extra-themes)
#pragma once
#include "colorschemes.hpp"
#include <QJsonObject>
#include <QList>
#include <QString>
#include <optional>

namespace luvarek
{
struct GlobalTheme
{
    QString id, name, version = "1.0.0", author, license, description;
    QJsonObject basedOn;    // {name, author, license, url} of the work it adapts, if any
    QJsonObject colors;     // the palette roles of format 1: Window, WindowText, Base, …
    QJsonObject decoration; // title_height, border, buttons ("left"/"right"), corner_radius,
                            // style (0.1.4-44: a window decoration id, see decorations.hpp)
    QJsonObject panel;      // style, position, height, icon_size, menu_icon_size (optional)
    QJsonObject menu;       // a menu preset: name, layout, window, colors (optional)
    QString icons, cursor, gtkTheme, notifications;
    // dev29: {"es": {"name": "…", "description": "…"}, "pt_BR": {…}}; name and description
    // above are the English (or original) text.
    QJsonObject translations;
    QString displayName(const QString &locale = {}) const;        // system language by default
    QString displayDescription(const QString &locale = {}) const;
    QString dir;         // where it was loaded from
    bool system = false; // under /usr/share: cannot be removed from Config

    bool gpl3() const; // GPL-3.0-only or GPL-3.0-or-later
    bool dark() const;
    QString gtkName() const; // GTK3 theme generated from the colours: "Luvarek-Global-Marge"
    QString wallpaper() const;
    QString preview() const; // preview.png, empty if there is none
    QPalette palette() const;
    ColorScheme scheme() const;
    QJsonObject toJson() const;
    static std::optional<GlobalTheme> fromJson(const QJsonObject &o, QString *error);
};

// Licence of everything created with Luvarek's own tools (Config, luvarek-theme).
inline constexpr const char *kCreatedThemeLicense = "GPL-3.0-or-later";

QString userGlobalThemeDir();
QStringList globalThemeRoots(); // user first: a user copy shadows a system one
QList<GlobalTheme> globalThemes();
std::optional<GlobalTheme> loadGlobalTheme(const QString &dir, QString *error = nullptr);
std::optional<GlobalTheme> findGlobalTheme(const QString &id);

struct ApplyOptions
{
    bool colors = true, windows = true, menu = true, icons = true, notifications = true,
         panel = false, wallpaper = false;
};
bool applyGlobalTheme(const GlobalTheme &theme, const ApplyOptions &options,
                      QString *error = nullptr);
// The global theme the desktop currently uses (Appearance/Theme = external:global-<id>).
QString currentGlobalThemeId();
// 0.1.1: Luvarek is the default global theme. For a user who has never chosen an appearance
// (no Appearance/Theme in desktop.conf), luvarek-settingsd applies it once at login and
// writes Appearance/DefaultTheme so it never happens again; a user who already has a theme
// is only marked. Returns what happened: "applied luvarek", "kept <theme>", "already done",
// or "" when the default theme is not installed yet (then it is tried again at the next login).
constexpr const char *DefaultGlobalTheme = "luvarek";
// 0.1.6-dev7 renamed the official theme. Copies with the old ID are migrated, never listed
// or installed, so they cannot hide the corrected palette.
constexpr const char *LegacyDefaultGlobalTheme = "luverak";
QString applyDefaultGlobalThemeOnce(QString *error = nullptr);

// A .luvarek-theme archive or a theme folder. Archives are listed and checked before
// anything is extracted: only plain files and folders, one top folder, no absolute
// paths or "..", at most 200 entries and 20 MiB.
bool installGlobalTheme(const QString &archiveOrDir, QString *error = nullptr,
                        QString *installedId = nullptr);
bool removeGlobalTheme(const QString &id, QString *error = nullptr);
// Writes theme.json and LICENSE (the GPL text when the licence is GPL-3).
bool saveGlobalTheme(const GlobalTheme &theme, const QString &dir, QString *error = nullptr);
bool exportGlobalTheme(const GlobalTheme &theme, const QString &file, QString *error = nullptr);
// The current desktop as a theme, licensed GPL-3.0-or-later (GPL-3.0-only when the
// current colours come from a GPL-3.0-only theme, as its licence requires).
GlobalTheme globalThemeFromCurrent(const QString &name, const QString &author,
                                   const QString &description, bool includePanel);
// Rules of the luvarek-themes catalog: GPL-3, LICENSE, preview.png, allowed files.
QStringList catalogProblems(const QString &dir);

QString slugify(const QString &name);
QString adwGtk3Dir(); // /usr/share/luvarek/adw-gtk3 (LUVAREK_ADW_GTK3_DIR for tests)
} // namespace luvarek
