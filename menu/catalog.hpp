// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QStringList>
#include <QList>
#include <QIcon>
#include <QJsonObject>
namespace luvarek::menu {
struct App { QString id,name,icon,exec,comment,path,working; QStringList categories; bool terminal=false; };
struct Group { QString id,name,icon; QList<App> apps; };
QString resource(); QString config(); QString cache();
App readDesktopFile(const QString& path);
QList<App> scan(bool includeNonMenu=false); QList<Group> generate(const QList<App>& apps, const QString& rules);
QList<Group> readXml(const QString& path); bool writeXml(const QString& path,const QList<Group>& groups);
QJsonObject theme(const QString& overridePath={}); QIcon icon(const QString& name); QIcon findIcon(const QString& name); bool launch(const App& a); QString normalize(QString text);
QString tr(const QString& key);
}
