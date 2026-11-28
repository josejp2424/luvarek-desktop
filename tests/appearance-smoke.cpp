// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.hpp"
#include <QApplication>
#include <QStyleFactory>
#include <QStyle>
#include <memory>
#include "qtthemes.hpp"
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
int main(int argc,char** argv){QTemporaryDir temp;if(!temp.isValid())return 10;qputenv("XDG_DATA_HOME",temp.path().toUtf8());qputenv("XDG_CONFIG_HOME",temp.path().toUtf8());QApplication app(argc,argv);auto p=luvarek::steelPalette();if(p.color(QPalette::Window)!=QColor("#112333")||p.color(QPalette::Highlight)!=QColor("#1f7a52"))return 1;app.addLibraryPath(QCoreApplication::applicationDirPath()+"/test-plugins");std::unique_ptr<QStyle> style(QStyleFactory::create("Luvarek-Steel-Green"));if(!style)return 2;if(style->standardPalette().color(QPalette::Highlight)!=QColor("#1f7a52"))return 3;std::unique_ptr<QStyle> outline(QStyleFactory::create("Luvarek-Outline"));if(!outline||outline->standardPalette().color(QPalette::Highlight)!=QColor("#a1c124"))return 4;
 // dev24: Tokyo Night is gone. The old style key (still in session environments started
 // before the upgrade) must give Outline, and a saved "tokyo-night" must read as "outline".
 std::unique_ptr<QStyle> legacy(QStyleFactory::create("Luvarek-Tokyo-Night"));if(!legacy||legacy->standardPalette().color(QPalette::Window)!=QColor("#1b202c"))return 5;
 luvarek::setAppearance("tokyo-night");if(luvarek::appearance()!="outline")return 12;
 const auto dir=temp.path()+"/luvarek/themes/qt";if(!QDir().mkpath(dir))return 6;
 QFile f(dir+"/test.json");if(!f.open(QIODevice::WriteOnly))return 7;f.write(R"({"format":1,"id":"test-dark","name":"Test Dark","palette":{"Window":"#112233","WindowText":"#ffffff","Base":"#102030","Text":"#eeeeee","Button":"#223344","ButtonText":"#dddddd","Highlight":"#448877","HighlightedText":"#ffffff"}})");f.close();
 if(!luvarek::externalQtThemes().contains("external:test-dark"))return 8;luvarek::setAppearance("external:test-dark");std::unique_ptr<QStyle> external(QStyleFactory::create("Luvarek-External"));if(!external||external->standardPalette().color(QPalette::Window)!=QColor("#112233"))return 9;luvarek::installAppearance(app);return app.palette().color(QPalette::Highlight)==QColor("#448877")?0:11;}
