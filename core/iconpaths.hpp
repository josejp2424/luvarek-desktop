// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QIcon>
#include <QDir>
#include <QStandardPaths>
namespace luvarek {
inline void configureIconPaths() {
    QStringList roots=QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    roots << QStringLiteral("/usr/local/share") << QStringLiteral("/usr/share")
          << QStringLiteral("/var/lib/flatpak/exports/share")
          << QDir::homePath()+QStringLiteral("/.local/share/flatpak/exports/share");
    roots.removeDuplicates();
    auto themes=QIcon::themeSearchPaths();
    auto fallback=QIcon::fallbackSearchPaths();
    for(const auto& root:roots) {
        themes << root+QStringLiteral("/icons");
        fallback << root+QStringLiteral("/pixmaps") << root+QStringLiteral("/icons");
    }
    themes << QDir::homePath()+QStringLiteral("/.icons");
    themes.removeDuplicates(); fallback.removeDuplicates();
    if(themes!=QIcon::themeSearchPaths()) QIcon::setThemeSearchPaths(themes);
    if(fallback!=QIcon::fallbackSearchPaths()) QIcon::setFallbackSearchPaths(fallback);
    if(QIcon::fallbackThemeName().isEmpty()) QIcon::setFallbackThemeName(QStringLiteral("hicolor"));
}
}
