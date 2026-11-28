// SPDX-License-Identifier: GPL-3.0-or-later
#include "catalog.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<'\n';return 1;}}while(0)
using namespace luvarek::menu;
static bool put(const QString& p,const QByteArray& data){QFile f(p);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size();}
int main(int argc,char** argv){QCoreApplication app(argc,argv);QTemporaryDir t;CHECK(t.isValid());auto home=t.path()+"/user",system=t.path()+"/system";CHECK(QDir().mkpath(home+"/applications"));CHECK(QDir().mkpath(system+"/applications"));qputenv("XDG_DATA_HOME",home.toUtf8());qputenv("XDG_DATA_DIRS",system.toUtf8());qputenv("XDG_CONFIG_HOME",(t.path()+"/config").toUtf8());qputenv("XDG_CURRENT_DESKTOP","Luvarek");
 CHECK(put(system+"/applications/luvarek-test.desktop","[Desktop Entry]\nType=Application\nName=Test System\nExec=/bin/true\nCategories=Utility;\n"));
 CHECK(put(home+"/applications/luvarek-test.desktop","[Desktop Entry]\nType=Application\nName=Test User\nExec=/bin/true %U\nCategories=Utility;\n"));
 CHECK(put(system+"/applications/luvarek-hidden.desktop","[Desktop Entry]\nType=Application\nName=Hidden System\nExec=/bin/true\nCategories=Utility;\n"));CHECK(put(home+"/applications/luvarek-hidden.desktop","[Desktop Entry]\nHidden=true\n"));
 CHECK(put(home+"/applications/luvarek-incompatible.desktop","[Desktop Entry]\nType=Application\nName=Incompatible\nOnlyShowIn=GNOME;\nExec=/bin/true\n"));
 auto apps=scan();int found=0;for(const auto& a:apps){if(a.id=="luvarek-test.desktop"){CHECK(a.name=="Test User");++found;}CHECK(a.id!="luvarek-hidden.desktop"&&a.id!="luvarek-incompatible.desktop");}CHECK(found==1);
 auto groups=generate(apps,resource()+"/xdg/menus/essora-applications.menu");bool categorized=false;for(const auto& g:groups)if(g.id=="Accessories")for(const auto& a:g.apps)if(a.id=="luvarek-test.desktop")categorized=true;CHECK(categorized);
 auto output=t.path()+"/essora-menu.xml";CHECK(writeXml(output,groups));auto back=readXml(output);CHECK(back.size()==groups.size());CHECK(!back.isEmpty());CHECK(back.first().apps.size()==groups.first().apps.size());CHECK(normalize(QString::fromUtf8("ÁRBOL"))=="arbol");CHECK(tr("system")=="System");
 CHECK(theme("04-windows11-dark.json").value("layout").toObject().value("mode").toString()=="win11");CHECK(theme("03-jgmenu-gtk.json").value("layout").toObject().value("mode").toString()=="cascade");std::cout<<"PASS: XDG precedence/hidden/OnlyShowIn, original category rules, XML roundtrip, search normalization and JSON presets\n";return 0;}
