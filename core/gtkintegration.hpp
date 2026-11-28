// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QStringList>
namespace luvarek {
struct GtkPreferences {
 QString theme, icons, cursor, font;
 int cursorSize=24;
 bool animations=true, sync=false, xsettings=false;
 // read() replaced a removed theme name; write() would store the replacement.
 bool migrated=false;
 static GtkPreferences read();
 bool write(QString* error=nullptr) const;
};
QStringList gtkThemePaths();
QStringList installedGtkThemes();
QStringList cursorThemePaths();
QStringList installedCursorThemes();
// Only consider plugins in the active Qt SDK, not a different distribution's Qt.
bool gtkPlatformAvailable();
}
