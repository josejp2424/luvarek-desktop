// SPDX-License-Identifier: GPL-3.0-or-later
#include <QFileInfo>
#include <QFile>
#include "popupfactory.hpp"
#include <QApplication>
#include <QAbstractButton>
#include <QDir>
#include <QImage>
#include <QListWidget>
#include <QLineEdit>
#include <QLabel>
#include <QTemporaryDir>
#include <QWidget>
#include <iostream>
#include <memory>
using namespace luvarek::menu;
#define CHECK(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<'\n';return 1;} } while(0)
int main(int argc,char** argv){
 QTemporaryDir config;CHECK(config.isValid());qputenv("XDG_CONFIG_HOME",config.path().toUtf8());
 // Use an isolated data tree, then deliberately simulate an outdated installed preset.
 const auto userData=config.path()+"/data";
 const auto systemData=config.path()+"/system";
 qputenv("XDG_DATA_HOME",userData.toUtf8());qputenv("XDG_DATA_DIRS",systemData.toUtf8());
 const auto installed=systemData+"/luvarek/menu/presets";
 CHECK(QDir().mkpath(installed));
 for(const auto& name:{QString("06-panorama-smoke.json"),QString("07-panorama-gtk.json"),QString("global-preview-test.json")}){
  QFile old(installed+"/"+name);CHECK(old.open(QIODevice::WriteOnly));
  const QByteArray contents=R"({"window":{"width":1240,"height":650}})";
  CHECK(old.write(contents)==contents.size());
 }
 QApplication app(argc,argv);app.setQuitOnLastWindowClosed(false);
 QList<App> apps;for(int i=0;i<20;++i){App a;a.id=QString("sample%1.desktop").arg(i);a.name=QString("Application %1").arg(i);a.exec=QString("/bin/true %1").arg(i);a.icon="system-file-manager";apps<<a;}
 QList<Group> groups{{"Favorites","Favorites","starred",apps},{"Desktop","Desktop","preferences-desktop",apps}};
 const auto files=QDir(resource()+"/presets").entryList({"*.json"},QDir::Files);CHECK(files.size()==18);
 for(const auto& file:files){
  auto t=theme(file);t["follow_qt_theme"]=true;
  const QImage image(resource()+"/previews/"+QFileInfo(file).completeBaseName()+".png");CHECK(!image.isNull()&&image.width()==412&&image.height()==292);
  auto w=t.value("window").toObject();w["icon_size"]=96;t["window"]=w;
  std::unique_ptr<QWidget> popup(createPopup(groups,t));CHECK(!popup->isVisible());
  auto mode=t.value("layout").toObject().value("mode").toString();
  if(mode=="panorama"){
   auto* sidebar=popup->findChild<QWidget*>("panoramicSidebar");CHECK(sidebar);
   CHECK(sidebar->findChild<QLineEdit*>("panoramicSearch"));CHECK(sidebar->findChild<QLabel*>("panoramicProfile"));CHECK(sidebar->findChild<QLabel*>("panoramicClock"));CHECK(sidebar->findChild<QLabel*>("panoramicDate"));CHECK(sidebar->findChild<QListWidget*>("panoramaPlaces"));
   auto* list=popup->findChild<QListWidget*>("menuApplications");CHECK(list&&list->flow()==QListView::LeftToRight&&list->isWrapping());
   auto* cats=popup->findChild<QListWidget*>("menuCategories");CHECK(cats&&cats->currentRow()==1&&cats->count()==3);
  }
  if(mode=="panorama-grid")CHECK(popup->findChild<QListWidget*>("panoramaPlaces")&&!popup->findChild<QWidget*>("panoramicSidebar"));
  if(mode=="win11"||mode=="luvarek-outline"){auto* tile=popup->findChild<QAbstractButton*>("applicationCard0");CHECK(tile&&tile->iconSize()==QSize(96,96));}
  else if(mode!="cascade"&&mode!="jgmenu"){bool found=false;for(auto* list:popup->findChildren<QListWidget*>())if(list->iconSize()==QSize(96,96))found=true;CHECK(found);}
 }
 for(const auto& file:{QString("06-panorama-smoke.json"),QString("07-panorama-gtk.json")}){
  const auto w=theme(file).value("window").toObject();CHECK(w.value("width").toInt()==1000&&w.value("height").toInt()==520);
 }
 // Explicit resource data must win for bundled presets, but not hide custom presets.
 CHECK(!qEnvironmentVariableIsEmpty("LUVAREK_MENU_DATA"));
 CHECK(theme("global-preview-test.json").value("window").toObject().value("width").toInt()==1240);
 const auto sourceData=qgetenv("LUVAREK_MENU_DATA");
 qunsetenv("LUVAREK_MENU_DATA");
 CHECK(theme("06-panorama-smoke.json").value("window").toObject().value("width").toInt()==1240);
 qputenv("LUVAREK_MENU_DATA",sourceData);
 std::cout<<"PASS: static menu previews, panorama dimensions, scalable application icons\n";
 return 0;
}
