// SPDX-License-Identifier: GPL-3.0-or-later
#include "catalog.hpp"
#include "panelsettings.hpp"
#include <QApplication>
#include <QTemporaryDir>
#include <QDir>
#include <QImage>
#include <QImageWriter>
#include <QFile>
#include <iostream>
#define CHECK(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<'\n';return 1;} } while(0)
int main(int argc,char** argv){
 QTemporaryDir dir;CHECK(dir.isValid());
 qputenv("XDG_CONFIG_HOME",(dir.path()+"/config").toUtf8());
 qputenv("XDG_DATA_HOME",(dir.path()+"/data").toUtf8());
 qputenv("XDG_DATA_DIRS",(dir.path()+"/system").toUtf8());
 QApplication app(argc,argv);
 CHECK(QDir().mkpath(luvarek::configDir()));
 auto p=luvarek::PanelSettings::read();CHECK(p.taskMode=="both");
 CHECK(p.programs.size()==4);CHECK(p.programs.at(0).command=="edpkg-gui");CHECK(p.programs.at(1).command=="rox-filer2-qt");CHECK(p.programs.at(2).command=="essoraterm");CHECK(p.programs.at(3).command=="essora-browser");
 p.taskMode="icon";p.programs[0].command="my-package-manager --test";p.programs[0].icon="custom-icon";p.programs.removeAt(1);p.programs.append(luvarek::PanelLauncher{"Example","example --test","example-icon"});p.write();CHECK(luvarek::PanelSettings::read()==p);
 p.programs.clear();p.write();CHECK(luvarek::PanelSettings::read().programs.isEmpty());
 p.taskMode="invalid";p.write();CHECK(luvarek::PanelSettings::read().taskMode=="both");
 const auto pixmaps=dir.path()+"/data/pixmaps";CHECK(QDir().mkpath(pixmaps));
 QImage im(32,32,QImage::Format_RGB32);im.fill(Qt::green);
 for(const auto& ext:{QByteArray("png"),QByteArray("jpg"),QByteArray("xpm"),QByteArray("bmp")}){
   if(!QImageWriter::supportedImageFormats().contains(ext))continue;
   auto name=QString("luvarek-test-")+QString::fromLatin1(ext);
   auto file=pixmaps+"/"+name+"."+QString::fromLatin1(ext);
   CHECK(im.save(file,ext.constData()));
   CHECK(!luvarek::menu::findIcon(file).pixmap(32,32).isNull());
   CHECK(!luvarek::menu::findIcon(name).pixmap(32,32).isNull());
 }
 CHECK(luvarek::menu::findIcon("luvarek-no-such-icon-12345").isNull());
 std::cout<<"PASS: task mode roundtrip and available image format lookups\n";
 return 0;
}
