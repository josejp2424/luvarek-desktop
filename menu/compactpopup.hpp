// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "catalog.hpp"
#include <QPalette>
#include <QPoint>
class QWidget;
namespace luvarek::menu {
QWidget* createCompactPopup(QList<Group> groups, QJsonObject theme, const QPalette& palette);
void showCompactPopup(QWidget* popup, QPoint anchor, bool above);
}
