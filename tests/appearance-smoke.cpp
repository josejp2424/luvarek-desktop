// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.hpp"
#include "appearance-test-env.hpp"
#include <iostream>
static int fail(int code, const char* check) { std::cerr << "appearance smoke: " << check << " (" << code << ")\n"; return code; }
#include <QApplication>
#include <QStyleFactory>
#include <QStyle>
#include <memory>
#include "qtthemes.hpp"
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
int main(int argc,char** argv){QTemporaryDir temp;if(!temp.isValid())return fail(10, "temporary directory");isolateAppearanceTest(temp);QApplication app(argc,argv);useBuiltAppearancePlugin();auto p=luvarek::steelPalette();if(p.color(QPalette::Window)!=QColor("#112333")||p.color(QPalette::Highlight)!=QColor("#1f7a52"))return fail(1, "default steel palette");std::unique_ptr<QStyle> style(QStyleFactory::create("Luvarek-Steel-Green"));if(!style)return fail(2, "steel style plugin");if(style->standardPalette().color(QPalette::Highlight)!=QColor("#1f7a52"))return fail(3, "steel highlight");std::unique_ptr<QStyle> outline(QStyleFactory::create("Luvarek-Outline"));if(!outline||outline->standardPalette().color(QPalette::Highlight)!=QColor("#a1c124"))return fail(4, "outline style palette");
 // Unknown styles must not be advertised; unknown saved built-in names recover to Outline.
 std::unique_ptr<QStyle> legacy(QStyleFactory::create("Luvarek-Unavailable-Test"));if(legacy)return fail(5, "unknown style exposed");
 luvarek::setAppearance("unavailable-test");if(luvarek::appearance()!="outline")return fail(12, "unknown theme recovery");
 const auto dir=temp.path()+"/luvarek/themes/qt";if(!QDir().mkpath(dir))return fail(6, "external theme directory");
 QFile f(dir+"/test.json");if(!f.open(QIODevice::WriteOnly))return fail(7, "external theme file");f.write(R"({"format":1,"id":"test-dark","name":"Test Dark","palette":{"Window":"#112233","WindowText":"#ffffff","Base":"#102030","Text":"#eeeeee","Button":"#223344","ButtonText":"#dddddd","Highlight":"#448877","HighlightedText":"#ffffff"}})");f.close();
 if(!luvarek::externalQtThemes().contains("external:test-dark"))return fail(8, "external theme discovery");luvarek::setAppearance("external:test-dark");std::unique_ptr<QStyle> external(QStyleFactory::create("Luvarek-External"));if(!external||external->standardPalette().color(QPalette::Window)!=QColor("#112233"))return fail(9, "external style palette");luvarek::installAppearance(app);return app.palette().color(QPalette::Highlight)==QColor("#448877")?0:fail(11,"external application highlight");}
