// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QSettings>
#include "dockappearance.hpp"
#include <QStringList>
#include <algorithm>
namespace luvarek {
struct DockSettings {
    QString mode="panel", layout="stack", overflow="nova";
    QString iconShape="rounded", presentation="modular", metricsStyle="marbles", logoutIcon;
    QString left="independent", tray="integrated", modularEdge="default";
    bool locked=true;
    bool menu=true, workspaces=false, cpu=true, ram=true, temperature=true;
    int zoom=150;
    bool genesis=true, genesisRotation=true;
    int genesisDuration=3, genesisGravity=65, genesisBounce=45;
    bool names=true, animate=true;
    // 0.1.6-dev13: typing while the pointer rests on the categories searches applications.
    bool typeToSearch=true;
    // 0.1.6-dev16: the open applications module without applications ("show" keeps it,
    // "hide" removes it); category popups close only by click/Escape ("click") or also a
    // moment after the pointer leaves them ("auto", popupDelay ms).
    QString tasksWhenEmpty="hide", popupClose="click";
    int popupDelay=500;
    std::array<DockAppearance,4> appearance{};
    bool operator==(const DockSettings&) const = default;
    static DockSettings read(QSettings &s) {
        DockSettings d;
        d.mode=s.value("Dock/Mode",d.mode).toString();
        if(!QStringList{"panel","dock","both"}.contains(d.mode)) d.mode="panel";
        const bool legacy=d.mode=="both" || s.value("Dock/Presentation",d.presentation).toString()=="complete";
        d.layout=s.value("Dock/Layout",legacy?QStringLiteral("fan"):d.layout).toString();
        if(!QStringList{"fan","grid","stack","arc"}.contains(d.layout)) d.layout="fan";
        d.overflow=s.value("Dock/Overflow",legacy?QStringLiteral("carousel"):d.overflow).toString();
        if(!QStringList{"carousel","expand","nova"}.contains(d.overflow)) d.overflow="carousel";
        d.presentation=s.value("Dock/Presentation",d.presentation).toString();
        if(d.presentation!="complete"&&d.presentation!="free") d.presentation="modular";
        d.modularEdge=s.value("Dock/ModularEdge",d.modularEdge).toString();
        if(!QStringList{"default","top","bottom","left","right"}.contains(d.modularEdge))d.modularEdge="default";
        d.locked=s.value("Dock/Locked",true).toBool();
        d.metricsStyle=s.value("Dock/MetricsStyle",legacy?QStringLiteral("circular"):d.metricsStyle).toString();
        if(d.metricsStyle!="text"&&d.metricsStyle!="marbles") d.metricsStyle="circular";
        d.logoutIcon=s.value("Dock/LogoutIcon").toString();
        d.iconShape=s.value("Dock/IconShape",legacy?QStringLiteral("native"):d.iconShape).toString();
        if(!QStringList{"native","square","rounded","marbles"}.contains(d.iconShape)) d.iconShape="native";
        d.left=s.value("Dock/Left",d.left).toString();
        d.tray=s.value("Dock/Tray",legacy?QStringLiteral("independent"):d.tray).toString();
        if(!QStringList{"integrated","independent","hidden"}.contains(d.left)) d.left="independent";
        if(!QStringList{"integrated","independent","hidden"}.contains(d.tray)) d.tray="independent";
        d.menu=s.value("Dock/Menu",true).toBool(); d.workspaces=s.value("Dock/Workspaces",legacy).toBool();
        d.cpu=s.value("Dock/CPU",true).toBool(); d.ram=s.value("Dock/RAM",true).toBool(); d.temperature=s.value("Dock/Temperature",true).toBool();
        d.zoom=std::clamp(s.value("Dock/Zoom",d.zoom).toInt(),100,200);
        d.names=s.value("Dock/Names",true).toBool();
        d.animate=s.value("Dock/Animate",true).toBool();
        d.typeToSearch=s.value("Dock/TypeToSearch",true).toBool();
        d.tasksWhenEmpty=s.value("Dock/TasksWhenEmpty",d.tasksWhenEmpty).toString();
        if(d.tasksWhenEmpty!="show") d.tasksWhenEmpty="hide";
        d.popupClose=s.value("Dock/PopupClose",d.popupClose).toString();
        if(d.popupClose!="auto") d.popupClose="click";
        d.popupDelay=std::clamp(s.value("Dock/PopupDelay",d.popupDelay).toInt(),150,3000);
        d.genesis=s.value("Dock/Genesis",!legacy).toBool(); d.genesisRotation=s.value("Dock/GenesisRotation",true).toBool();
        d.genesisDuration=std::clamp(s.value("Dock/GenesisDuration",3).toInt(),2,5); d.genesisGravity=std::clamp(s.value("Dock/GenesisGravity",65).toInt(),10,100); d.genesisBounce=std::clamp(s.value("Dock/GenesisBounce",45).toInt(),0,100);
        for(int i=0;i<4;++i)d.appearance[i]=DockAppearance::read(s,i,legacy);
        return d;
    }
    void write(QSettings &s) const {
        s.setValue("Dock/Genesis",genesis);s.setValue("Dock/GenesisRotation",genesisRotation);s.setValue("Dock/GenesisDuration",genesisDuration);s.setValue("Dock/GenesisGravity",genesisGravity);s.setValue("Dock/GenesisBounce",genesisBounce);
        s.setValue("Dock/ModularEdge",modularEdge);s.setValue("Dock/Locked",locked);s.setValue("Dock/Presentation",presentation);s.setValue("Dock/MetricsStyle",metricsStyle);s.setValue("Dock/LogoutIcon",logoutIcon);
        s.setValue("Dock/IconShape",iconShape);s.setValue("Dock/Left",left);s.setValue("Dock/Tray",tray);s.setValue("Dock/Menu",menu);s.setValue("Dock/Workspaces",workspaces);s.setValue("Dock/CPU",cpu);s.setValue("Dock/RAM",ram);s.setValue("Dock/Temperature",temperature);
        s.setValue("Dock/Mode",mode);s.setValue("Dock/Layout",layout);
        s.setValue("Dock/Overflow",overflow);s.setValue("Dock/Zoom",zoom);s.setValue("Dock/Names",names);s.setValue("Dock/Animate",animate);s.setValue("Dock/TypeToSearch",typeToSearch);
        for(int i=0;i<4;++i)appearance[i].write(s,i);
        s.setValue("Dock/TasksWhenEmpty",tasksWhenEmpty);s.setValue("Dock/PopupClose",popupClose);s.setValue("Dock/PopupDelay",popupDelay);s.sync();
    }
};
}
