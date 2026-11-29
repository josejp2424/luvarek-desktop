// SPDX-License-Identifier: GPL-3.0-or-later
#include "panellaunchers.hpp"
#include <QApplication>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#define CHECK(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": " #x "\n";return 1;} } while(0)
using namespace luvarek;
namespace pl=luvarek::panelLaunchers;
int main(int argc,char** argv){
    QTemporaryDir tmp;
    CHECK(tmp.isValid());qputenv("XDG_CONFIG_HOME",tmp.path().toUtf8());
    QApplication app(argc,argv);
    CHECK(launcherIconName("/usr/share/icons/Luvarek-Retired-Test/symbolic/apps/folder-symbolic.svg")=="folder-symbolic");
    CHECK(launcherIconName("/usr/share/icons/Neon-Marge/32x32/apps/example.png")=="example");
    CHECK(launcherIconName("/home/example/custom.png")=="/home/example/custom.png");
    {QSettings s(configDir()+"/panel.conf",QSettings::IniFormat);
     s.setValue("Panel/LaunchersJson",QByteArray(R"([{"name":"Files","command":"rox-filer2-qt","icon":"/usr/share/icons/Luvarek-Retired-Test/symbolic/places/folder-symbolic.svg"}])"));s.sync();}
    CHECK(PanelSettings::read().programs.first().icon=="folder-symbolic");
    const QString path=tmp.path()+"/Test App.desktop";
    QFile f(path);CHECK(f.open(QIODevice::WriteOnly));
    f.write("[Desktop Entry]\nType=Application\nName=Test App\nExec=/usr/bin/example \"a b\" %U %c %%\nIcon=folder\nTerminal=false\n");f.close();
    const auto entry=menu::readDesktopFile(path);const auto launcher=pl::fromApp(entry);
    CHECK(entry.name=="Test App"&&entry.icon=="folder");
    CHECK(QProcess::splitCommand(launcher.command)==QStringList({"/usr/bin/example","a b","Test App","%"}));
    CHECK(QProcess::splitCommand(pl::quote("/tmp/an app.AppImage"))==QStringList({"/tmp/an app.AppImage"}));
    auto terminal=entry;terminal.terminal=true;terminal.working="/tmp/my folder";
    CHECK(QProcess::splitCommand(pl::commandFor(terminal)).mid(0,5)==QStringList({"env","-C","/tmp/my folder","x-terminal-emulator","-e"}));
    PanelSettings initial;initial.layout={"menu","tasks","tray","clock"};initial.height=57;initial.programs.clear();initial.write();
    {QSettings s(configDir()+"/panel.conf",QSettings::IniFormat);s.setValue("Panel/Unrelated","keep");s.sync();}
    CHECK(pl::add(launcher));auto p=PanelSettings::read();
    CHECK(p.launchers&&p.programs.size()==1&&p.height==57);
    CHECK(p.layout==QStringList({"menu","launchers","tasks","tray","clock"}));
    CHECK(pl::add(launcher)&&PanelSettings::read().programs.size()==1);
    CHECK(pl::add({"Other","/usr/bin/other","folder"},0));p=PanelSettings::read();CHECK(p.programs.size()==2&&p.programs.first().name=="Other");
    p.programs.move(0,1);CHECK(pl::store(p));CHECK(PanelSettings::read().programs.first()==launcher);
    CHECK(pl::remove(launcher));CHECK(PanelSettings::read().programs.size()==1);
    CHECK(pl::remove({"Other","/usr/bin/other","folder"}));CHECK(PanelSettings::read().programs.isEmpty());
    QSettings s(configDir()+"/panel.conf",QSettings::IniFormat);CHECK(s.value("Panel/Unrelated").toString()=="keep");
    CHECK(!pl::add({"Empty",{},"folder"}));
    std::cout<<"PASS: panel launchers\n";return 0;
}
