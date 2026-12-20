// SPDX-License-Identifier: GPL-3.0-or-later
#include "core.hpp"
#include "i18n.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QLocale>
#include <QProcess>
#include <QHash>
#include <algorithm>
#ifndef LUVAREK_RELEASE
#define LUVAREK_RELEASE "0.1.7"
#endif
namespace luvarek {
void setupApplication(){QCoreApplication::setOrganizationName("Luvarek");QCoreApplication::setApplicationName("luvarek");QCoreApplication::setApplicationVersion(QStringLiteral(LUVAREK_RELEASE));installTranslations();}
static QString configFile(){return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)+"/luvarek/desktop.conf";}
int desktopCount(){QSettings s(configFile(),QSettings::IniFormat);const bool cube=s.value("Compositor/Enabled",false).toBool()&&s.value("Compositor/Backend","xrender").toString()=="opengl"&&s.value("Compositor/Orbit",false).toBool()&&s.value("Compositor/OrbitDrag",false).toBool();return std::clamp(s.value("Windows/Desktops",2).toInt(),cube?4:1,12);}
QString roxExecutable(){QSettings s(configFile(),QSettings::IniFormat);return QStandardPaths::findExecutable(s.value("Desktop/Executable","rox-filer2-qt").toString());}
QString sibling(const QString& name){return QCoreApplication::applicationDirPath()+"/"+name;}
QStringList commandLine(const QString& command){return QProcess::splitCommand(command.trimmed());}
QString localized(const QString& key){
 // dev36: the translations are in translations/luvarek_<lang>.ts.
 static const char* const texts[]={LTR_NOOP("Run command"),LTR_NOOP("Enter a program and its arguments:"),LTR_NOOP("Run"),LTR_NOOP("Cancel"),LTR_NOOP("Unable to start the program.")};
 static const QStringList keys={"title","prompt","run","cancel","error"};int i=keys.indexOf(key);return i<0?key:ltr(texts[i]);
}
}
