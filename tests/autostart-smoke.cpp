// SPDX-License-Identifier: GPL-3.0-or-later
#include "autostart.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <iostream>
int main(int argc,char** argv){QCoreApplication app(argc,argv);QTemporaryDir t;if(!t.isValid())return 1;auto user=t.path()+"/user",sys=t.path()+"/system";QDir().mkpath(user+"/autostart");QDir().mkpath(sys+"/autostart");qputenv("XDG_CONFIG_HOME",user.toUtf8());qputenv("XDG_CONFIG_DIRS",sys.toUtf8());qputenv("XDG_CURRENT_DESKTOP","Luvarek");
 auto write=[&](QString path,QString file,QByteArray body){QFile f(path+"/autostart/"+file);if(!f.open(QIODevice::WriteOnly))return false;return f.write("[Desktop Entry]\nType=Application\nName=Test\nExec=/bin/echo\n"+body)>0;};
 if(!write(sys,"hidden.desktop",{})||!write(user,"hidden.desktop","Hidden=true\n")||!write(sys,"only.desktop","OnlyShowIn=KDE;\n")||!write(sys,"not.desktop","NotShowIn=Luvarek;\n")||!write(sys,"try.desktop","TryExec=/does/not/exist\n")||!write(sys,"enabled.desktop","OnlyShowIn=Luvarek;\nExec=/bin/echo \"a b\" %% %f\n")||!write(sys,"disabled.desktop","X-GNOME-Autostart-enabled=false\n"))return 2;
 if(!write(sys,"picom.desktop","Exec=picom --config /tmp/test.conf\n")||!write(sys,"wrapped.desktop","Exec=/bin/sh -c \"picom -b\"\n"))return 6;
 QHash<QString,luvarek::StartupEntry> entries;for(auto e:luvarek::startupEntries())entries.insert(QFileInfo(e.file).fileName(),e);if(entries.size()!=8)return 3;for(auto id:{"hidden.desktop","only.desktop","not.desktop","try.desktop","disabled.desktop","picom.desktop","wrapped.desktop"})if(entries.value(id).reason.isEmpty()){std::cerr<<id<<" should be skipped\n";return 4;}auto e=entries.value("enabled.desktop");if(!e.reason.isEmpty()||e.args!=QStringList{"a b","%"})return 5;return 0;}
