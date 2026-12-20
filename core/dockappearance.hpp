// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QSettings>
#include <QString>
#include <array>
#include <algorithm>
namespace luvarek {
inline constexpr std::array<const char*,4> dockModuleIds{"system","categories","tasks","tray"};
struct DockAppearance {
    bool background=false, frame=true, magnify=true, frost=true;
    int backgroundOpacity=58, frameOpacity=25, radius=14, spacing=5;
    QString frameColor="theme"; // theme foreground or highlight, never a fixed RGB color
    bool operator==(const DockAppearance&) const = default;
    static DockAppearance read(QSettings &s,int i,bool defaultBackground=false) {
        DockAppearance a;
        const QString p=QString("Dock/Appearance/%1/").arg(QString::fromLatin1(dockModuleIds.at(i)));
        a.background=s.value(p+"Background",defaultBackground).toBool(); a.frame=s.value(p+"Frame",true).toBool();
        a.magnify=s.value(p+"Magnify",true).toBool(); a.frost=s.value(p+"Frost",true).toBool();
        a.backgroundOpacity=std::clamp(s.value(p+"BackgroundOpacity",58).toInt(),0,100);
        a.frameOpacity=std::clamp(s.value(p+"FrameOpacity",25).toInt(),0,100);
        a.radius=std::clamp(s.value(p+"Radius",14).toInt(),0,40);
        a.spacing=std::clamp(s.value(p+"Spacing",5).toInt(),0,24);
        a.frameColor=s.value(p+"FrameColor","theme").toString(); if(a.frameColor!="accent")a.frameColor="theme";
        return a;
    }
    void write(QSettings &s,int i) const {
        const QString p=QString("Dock/Appearance/%1/").arg(QString::fromLatin1(dockModuleIds.at(i)));
        s.setValue(p+"Background",background);s.setValue(p+"Frame",frame);s.setValue(p+"Magnify",magnify);s.setValue(p+"Frost",frost);
        s.setValue(p+"BackgroundOpacity",backgroundOpacity);s.setValue(p+"FrameOpacity",frameOpacity);s.setValue(p+"Radius",radius);s.setValue(p+"Spacing",spacing);s.setValue(p+"FrameColor",frameColor);
    }
};
}
