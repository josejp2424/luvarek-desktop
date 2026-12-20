// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QIcon>
#include <QPalette>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
namespace luvarek {
// 0.1.6-dev14: the sizes are a parameter. Category buttons (magnified) keep the six
// sizes; application icons in popups only need the sizes they are drawn at.
inline QIcon shapedIcon(const QIcon &icon, const QString &shape, const QPalette &palette,
                        const QList<int> &sizes = {24,32,48,64,96,128}) {
    if (shape == "native" || icon.isNull()) return icon;
    QIcon result;
    for (int size : sizes) {
        const QString key=QStringLiteral("lvshape:%1:%2:%3:%4").arg(icon.cacheKey()).arg(shape).arg(size).arg(palette.color(QPalette::Highlight).name());
        QPixmap pm;
        if (!QPixmapCache::find(key,&pm)) {
            pm=QPixmap(size,size);pm.fill(Qt::transparent);
            QPainter p(&pm);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::SmoothPixmapTransform);
            QRectF r(1,1,size-2,size-2); QPainterPath path;
            if(shape=="marbles") path.addEllipse(r); else path.addRoundedRect(r,shape=="rounded"?size*.22:0,shape=="rounded"?size*.22:0);
            p.setClipPath(path);p.fillPath(path,palette.color(QPalette::Highlight).darker(140));
            const int inner=int(size*.72);p.drawPixmap((size-inner)/2,(size-inner)/2,icon.pixmap(inner,inner));
            if(shape=="marbles") { QRadialGradient g(size*.30,size*.18,size*.85);g.setColorAt(0,QColor(255,255,255,105));g.setColorAt(.48,QColor(255,255,255,0));g.setColorAt(1,QColor(0,0,0,105));p.fillPath(path,g); }
            p.end();QPixmapCache::insert(key,pm);
        }
        result.addPixmap(pm);
    }
    return result;
}
}
