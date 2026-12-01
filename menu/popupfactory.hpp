// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "catalog.hpp"
#include <QPoint>
class QWidget;
namespace luvarek::menu {
QWidget* createPopup(const QList<Group>& groups,const QJsonObject& theme,const QString& themePath={},const QString& xml={});
void showPopup(QWidget* popup,const QString& mode,QPoint anchor,bool above);
}
