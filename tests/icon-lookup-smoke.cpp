// SPDX-License-Identifier: GPL-3.0-or-later
#include "../core/iconpaths.hpp"
#include "../menu/catalog.hpp"
#include <QApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QImage>
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " << #x << '\n'; return 1; } } while (0)
int main(int argc,char** argv) {
 QTemporaryDir temp; CHECK(temp.isValid());
 qputenv("XDG_DATA_HOME",temp.path().toUtf8());
 qputenv("XDG_DATA_DIRS",temp.path().toUtf8());
 QApplication app(argc,argv);
 const auto base=temp.path()+"/icons/hicolor";
 CHECK(QDir().mkpath(base+"/48x48/apps")); CHECK(QDir().mkpath(temp.path()+"/pixmaps"));
 QFile index(base+"/index.theme"); CHECK(index.open(QIODevice::WriteOnly));
 index.write("[Icon Theme]\nName=Hicolor\nDirectories=48x48/apps\n[48x48/apps]\nSize=48\nType=Fixed\nContext=Applications\n"); index.close();
 QImage image(48,48,QImage::Format_ARGB32); image.fill(Qt::green);
 CHECK(image.save(base+"/48x48/apps/org.essora.IconTest.png"));
 CHECK(image.save(temp.path()+"/pixmaps/essora-icon-test-flat.png"));
 luvarek::configureIconPaths(); QIcon::setThemeName("nonexistent-luvarek-test-theme");
 for(const auto& name:QStringList{"org.essora.IconTest","essora-icon-test-flat","essora-icon-test-flat.png",temp.path()+"/pixmaps/essora-icon-test-flat.png"}) {
  auto icon=luvarek::menu::findIcon(name); CHECK(!icon.isNull()); CHECK(!icon.pixmap(32,32).isNull());
 }
 CHECK(luvarek::menu::findIcon("essora-missing-icon-for-test").isNull());
 return 0;
}
