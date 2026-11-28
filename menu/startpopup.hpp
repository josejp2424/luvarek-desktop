// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "catalog.hpp"
#include <QPalette>
#include <QPoint>
class QWidget;
namespace luvarek::menu {
QWidget* createStartPopup(QList<Group> groups, QJsonObject theme, const QPalette& palette, QString themePath, QString xml);
void showStartPopup(QWidget* popup, QPoint anchor, bool above);
void openStartPopup(QList<Group> groups, QJsonObject theme, const QPalette& palette,
                    QPoint anchor, bool above, QString themePath, QString xml);
}
