// SPDX-License-Identifier: GPL-3.0-or-later
#include "widgetcolors.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " #x "\n"; return 1; } } while (0)
int main(int argc,char** argv) {
 QCoreApplication app(argc,argv); QTemporaryDir tmp; CHECK(tmp.isValid());
 QSettings s(tmp.filePath("desktop.conf"),QSettings::IniFormat);
 QPalette p;p.setColor(QPalette::WindowText,QColor("#123456"));p.setColor(QPalette::Highlight,QColor("#abcdef"));
 auto c=luvarek::WidgetColors::read(s);
 CHECK(c.color(0,p,false)==QColor("#123456")); CHECK(c.color(1,p,true)==QColor("#eef3f9")); CHECK(c.color(4,p,true)==QColor("#a1c124"));
 c.custom[0]=QColor("#998877");c.custom[1]=QColor("#ff0000");c.custom[4]=QColor("#00ff00");c.custom[5]=QColor("#0000ff");c.save(s);s.sync();
 QSettings reopened(tmp.filePath("desktop.conf"),QSettings::IniFormat);c=luvarek::WidgetColors::read(reopened);
 CHECK(c.color(2,p,true)==QColor("#998877"));CHECK(c.color(1,p,false)==QColor("#ff0000"));CHECK(c.color(4,p,false)==QColor("#00ff00"));CHECK(c.color(5,p,false)==QColor("#0000ff"));
 reopened.setValue("Widgets/DateColor","invalid");CHECK(luvarek::WidgetColors::read(reopened).color(2,p,false)==QColor("#998877"));
 luvarek::WidgetColors{}.save(reopened);reopened.sync();CHECK(!reopened.contains("Widgets/ClockColor"));CHECK(luvarek::WidgetColors::read(reopened).color(1,p,false)==QColor("#123456"));
 return 0;
}
