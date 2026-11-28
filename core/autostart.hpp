// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QStringList>
#include <QList>
namespace luvarek {
struct StartupEntry {QString file,name,program,working,reason;QStringList args;};
QList<StartupEntry> startupEntries();
}
