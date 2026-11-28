// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QStringList>
namespace luvarek {
void setupApplication();
int desktopCount();
QString roxExecutable();
QString sibling(const QString& name);
QString localized(const QString& key);
QStringList commandLine(const QString& command);
}
