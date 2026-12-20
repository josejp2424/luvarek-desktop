// SPDX-License-Identifier: GPL-3.0-or-later
// 0.1.6-dev9: room for a window's client area inside the work area. availableGeometry() is
// the work area (panel and dock struts excluded), but the Luvarek WM adds a title bar and
// borders around the client, so a window sized to the whole work area ended up taller than
// it and covered the bottom panel by the title-bar height.
#pragma once
#include "../core/panelsettings.hpp"
#include <QRect>
#include <QSettings>
#include <algorithm>
namespace luvarek {
inline QRect clientAreaFor(const QRect &available)
{
    QSettings desktop(configDir() + "/desktop.conf", QSettings::IniFormat);
    const int border = std::clamp(desktop.value("Windows/Border", 2).toInt(), 0, 16);
    const int title = std::clamp(desktop.value("Windows/TitleHeight", 36).toInt(), 0, 96);
    return available.adjusted(border, title + border, -border, -border);
}
// Shrinks a window to fit and centres it (its frame included) in the work area.
template <class W> inline void fitInWorkArea(W &window, const QRect &available)
{
    const QRect room = clientAreaFor(available);
    window.resize(std::min(window.width(), room.width()), std::min(window.height(), room.height()));
    window.move(room.center() - window.rect().center());
}
} // namespace luvarek
