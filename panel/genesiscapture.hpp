// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QList>
#include <QPainter>
#include <QPixmap>
#include <QRegion>
#include <QToolButton>
#include <QWidget>
#include <cmath>

namespace luvarek::genesis {
struct Sprite { QPixmap image; QPoint pos; bool icon; };
inline QPixmap blank(QWidget *w)
{
    const qreal dpr = w->devicePixelRatioF();
    QPixmap pix(QSize(int(std::ceil(w->width() * dpr)), int(std::ceil(w->height() * dpr))));
    pix.setDevicePixelRatio(dpr);
    pix.fill(Qt::transparent);
    return pix;
}
// Snapshot a real surface with its non-animated contents (clock, metrics, etc.),
// then replace the animated buttons' pixels with the surface-only snapshot.
// No hide/show or reparenting of the live buttons, including native tray hosts.
inline void captureGroup(QWidget *group, const QList<QToolButton *> &buttons,
                         const QPoint &origin, QList<Sprite> &surfaces, QList<Sprite> &icons)
{
    if (!group || !group->isVisible() || group->size().isEmpty()) return;
    const QPoint global = group->mapToGlobal(QPoint());
    QPixmap surface = blank(group), background = blank(group);
    group->render(&surface, QPoint(), QRegion(), QWidget::DrawWindowBackground | QWidget::DrawChildren);
    group->render(&background, QPoint(), QRegion(), QWidget::DrawWindowBackground);
    QRegion holes;
    for (auto *button : buttons) {
        if (!button || !group->isAncestorOf(button) || !button->isVisible() || button->size().isEmpty()) continue;
        const QPoint pos = button->mapToGlobal(QPoint());
        // visibleRegion excludes clipped/scrolled-out buttons; don't animate off-strip icons.
        const QRegion visible = button->visibleRegion().intersected(QRegion(group->rect().translated(global - pos)));
        if (visible.isEmpty()) continue;
        QPixmap pix = blank(button);
        button->render(&pix, QPoint(), QRegion(), QWidget::DrawChildren);
        // Clip partially visible buttons without shifting their real final positions.
        if (visible != QRegion(button->rect())) {
            QPainter p(&pix);
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.setClipRegion(QRegion(button->rect()).subtracted(visible));
            p.fillRect(button->rect(), Qt::transparent);
        }
        icons.append({pix, pos - origin, true});
        holes += visible.translated(pos - global);
    }
    if (!holes.isEmpty()) {
        QPainter p(&surface);
        p.setClipRegion(holes);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawPixmap(QPoint(), background);
    }
    surfaces.append({surface, global - origin, false});
}
}
