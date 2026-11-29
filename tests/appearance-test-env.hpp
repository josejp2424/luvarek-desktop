// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QCoreApplication>
#include <QLibraryInfo>
#include <QByteArray>
#include <QTemporaryDir>
#include <QStringList>

// Also isolate standalone test runs (not only CTest). Never read the active
// session's platform theme or its installed Luvarek plugin in these tests.
inline void isolateAppearanceTest(const QTemporaryDir& temp)
{
    for (const char* key : {"QT_STYLE_OVERRIDE", "QT_QPA_PLATFORMTHEME",
                            "QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "ROX_QT_THEME_PALETTE", "LUVAREK_GTK_PALETTE"})
        qunsetenv(key);
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("XDG_CONFIG_HOME", temp.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp.path().toUtf8());
    qputenv("XDG_CONFIG_DIRS", temp.path().toUtf8());
    qputenv("XDG_DATA_DIRS", temp.path().toUtf8());
}
inline void useBuiltAppearancePlugin()
{
    QCoreApplication::setLibraryPaths({
        QCoreApplication::applicationDirPath() + "/test-plugins",
        QLibraryInfo::path(QLibraryInfo::PluginsPath)
    });
}
