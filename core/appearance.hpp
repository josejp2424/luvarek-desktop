// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QPalette>
class QApplication;
namespace luvarek {
QPalette steelPalette();
QPalette outlinePalette();
QPalette gtkPalette();
QPalette externalPalette(const QString& name);
void applyUserAppearance();
QString appearance();
QString appearanceText(int index);
void installAppearance(QApplication& app);
// dev27-fix2: palette of the theme in desktop.conf now (built-in, GTK or external/global).
QPalette currentPalette();
// dev27-fix2: keep the running application in step with desktop.conf: palette, icon theme
// and font change live when the theme changes, without restarting the session.
void followAppearance();
void setAppearance(const QString& name);
}
