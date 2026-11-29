// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "catalog.hpp"
#include "../core/panelsettings.hpp"
#include "../core/i18n.hpp"
#include <iterator>
#include <QDir>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPointer>
#include <QRegularExpression>
#include <optional>

namespace luvarek::panelLaunchers {
// Shared vocabulary for menu and panel. English is the fallback.
inline QString label(int key)
{
    // dev36: the translations are in translations/luvarek_<lang>.ts.
    static const char* const strings[]{LTR_NOOP("Add to panel"),LTR_NOOP("Remove from panel"),LTR_NOOP("Edit launcher"),LTR_NOOP("Move left"),LTR_NOOP("Move right"),LTR_NOOP("Add launcher"),LTR_NOOP("Name"),LTR_NOOP("Command"),LTR_NOOP("Icon"),LTR_NOOP("Could not save launcher")};
    return key >= 0 && key < int(std::size(strings)) ? luvarek::ltr(strings[key]) : QString();
}
inline QString quote(QString value)
{
    // QProcess::splitCommand uses three consecutive quotes for a literal quote.
    value.replace('"',QStringLiteral("\"\"\""));
    return QStringLiteral("\"")+value+QStringLiteral("\"");
}
inline QString commandFor(const menu::App &a)
{
    auto parts=QProcess::splitCommand(a.exec);
    if(parts.isEmpty())return {};
    QStringList args{parts.takeFirst()};
    for(auto p:parts){
        if(p=="%i"){if(!a.icon.isEmpty())args<<"--icon"<<a.icon;continue;}
        p.replace("%%",QString(QChar(0xe000)));
        p.replace("%c",a.name);p.replace("%k",a.path);
        p.remove(QRegularExpression("%[fFuUdDnNvm]"));
        p.replace(QChar(0xe000),'%');if(!p.isEmpty())args<<p;
    }
    if(a.terminal){args.prepend("-e");args.prepend("x-terminal-emulator");}
    if(!a.working.isEmpty()){args.prepend(a.working);args.prepend("-C");args.prepend("env");}
    QStringList encoded;for(const auto &arg:args)encoded<<quote(arg);
    return encoded.join(' ');
}
inline PanelLauncher fromApp(const menu::App &a){return {a.name,commandFor(a),launcherIconName(a.icon)};}
inline int indexOf(const QList<PanelLauncher>& list,const PanelLauncher& a)
{
    const auto args=QProcess::splitCommand(a.command);
    if(args.isEmpty())return -1;
    for(int i=0;i<list.size();++i)if(QProcess::splitCommand(list[i].command)==args)return i;
    return -1;
}
// Only write launcher-related keys; don't overwrite unrelated preferences from another UI.
inline bool store(const PanelSettings& p,bool enable=false)
{
    if(!QDir().mkpath(configDir()))return false;
    QSettings s(configDir()+"/panel.conf",QSettings::IniFormat);
    QJsonArray items;
    for(const auto& a:p.programs)items.append(QJsonObject{{"name",a.name},{"command",a.command},{"icon",launcherIconName(a.icon)}});
    s.setValue("Panel/LaunchersJson",QJsonDocument(items).toJson(QJsonDocument::Compact));
    if(enable&&!p.layout.contains("launchers")){
        s.setValue("Panel/Layout",pieces::withPiece(p.layout,"launchers").join(','));
        s.setValue("Panel/ShowLaunchers",true);
    }
    s.sync();return s.status()==QSettings::NoError;
}
inline bool add(const PanelLauncher& a,int at=-1)
{
    auto p=PanelSettings::read();
    if(QProcess::splitCommand(a.command).isEmpty())return false;
    if(indexOf(p.programs,a)<0)p.programs.insert(at<0?int(p.programs.size()):std::clamp(at,0,int(p.programs.size())),a);
    return store(p,true);
}
inline bool remove(const PanelLauncher& a)
{
    auto p=PanelSettings::read();int i=indexOf(p.programs,a);if(i<0)return true;
    p.programs.removeAt(i);return store(p);
}
inline void appMenu(QWidget* parent,const menu::App& app,const QPoint& pos)
{
    QPointer<QWidget> guard(parent);
    const auto a=fromApp(app);if(a.command.isEmpty())return;
    const auto settings=PanelSettings::read();
    const bool pinned=indexOf(settings.programs,a)>=0 && settings.launchers;
    QMenu popup;
    auto* action=popup.addAction(QIcon::fromTheme(pinned?"window-unpin":"window-pin"),label(pinned?1:0));
    if(popup.exec(pos)==action && !(pinned?remove(a):add(a)))QMessageBox::warning(guard.data(),"Luvarek",label(9));
}
}
