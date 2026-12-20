// SPDX-License-Identifier: GPL-3.0-or-later
#include "../core/effectsettings.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <iostream>
int main(int argc,char**argv){QCoreApplication app(argc,argv);QTemporaryDir dir;if(!dir.isValid())return 1;const auto path=dir.filePath("desktop.conf");using namespace luvarek::effects;
    {QSettings s(path,QSettings::IniFormat);s.setValue("Compositor/Orbit",true);s.setValue("Compositor/OrbitDrag",true);s.setValue("Compositor/Panorama",true);s.setValue("Compositor/Dust",true);s.setValue("Compositor/Animations",true);s.setValue("Compositor/MotionClose","fold");s.setValue("Compositor/MotionOpen","zoom");s.setValue("Compositor/Elastic",true);s.setValue("Compositor/Frost",true);s.setValue("Windows/Desktops",4);s.sync();if(repair(s)!=(Panorama|MotionClose))return 2;if(s.contains("Compositor/UnredirectFullscreen"))return 5;}
    {QSettings s(path,QSettings::IniFormat);if(read(s)!=(Orbit|Dust)||!s.value("Compositor/OrbitDrag").toBool()||!s.value("Compositor/Animations").toBool()||s.value("Compositor/MotionClose").toString()!="fade"||s.value("Compositor/MotionOpen").toString()!="zoom"||!s.value("Compositor/Elastic").toBool()||!s.value("Compositor/Frost").toBool()||s.value("Windows/Desktops").toInt()!=4)return 3;
    if(s.value("Compositor/CompatibilityNotice").toStringList().size()!=2||repair(s)!=0||s.value("Compositor/CompatibilityNotice").toStringList().size()!=2)return 4;}
    // Untouched default: Orbit off -> direct full-screen on; Orbit on -> yields without a notice.
    {QTemporaryDir d2;QSettings s(d2.filePath("a.conf"),QSettings::IniFormat);if(!(read(s)&Direct))return 6;s.setValue("Compositor/Orbit",true);if(read(s)&Direct||repair(s)!=0||s.contains("Compositor/CompatibilityNotice"))return 7;
     s.setValue("Compositor/Orbit",false);if(!(read(s)&Direct))return 8;}
    // An explicit choice still follows the exclusive policy (Orbit wins, notice persisted).
    {QTemporaryDir d3;QSettings s(d3.filePath("b.conf"),QSettings::IniFormat);s.setValue("Compositor/Orbit",true);s.setValue("Compositor/UnredirectFullscreen",true);
     if(repair(s)!=Direct||s.value("Compositor/UnredirectFullscreen").toBool()||s.value("Compositor/CompatibilityNotice").toStringList()!=QStringList{"direct"})return 9;}
    std::cout<<"Legacy effect repair persists, preserves compatible preferences and is idempotent\n";
}
