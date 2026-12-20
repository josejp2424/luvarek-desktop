// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPalette>
#include <QList>
#include <QString>
#include <algorithm>
namespace luvarek::dock {
struct Indicator {QString label,value; double fraction;};
inline QPixmap indicatorPixmap(const QList<Indicator>& items,int extent,qreal dpr,const QPalette &pal,bool marbles,bool vertical=false){
    const int width=extent*int(items.size());
    QPixmap pix(qRound((vertical?extent:width)*dpr),qRound((vertical?width:extent)*dpr));pix.setDevicePixelRatio(dpr);pix.fill(Qt::transparent);
    QPainter p(&pix);p.setRenderHint(QPainter::Antialiasing);
    const QColor fg=pal.color(QPalette::WindowText), accent=pal.color(QPalette::Highlight);
    int i=0;
    for(const auto &item:items){
        p.save();p.translate(vertical?0:i*extent,vertical?i*extent:0);++i;
        const QRectF r(3,2,extent-6,extent-8);
        const double fraction=std::clamp(item.fraction,0.0,1.0);
        QColor track=fg;track.setAlpha(45);p.setPen(QPen(track,2));p.setBrush(Qt::NoBrush);p.drawEllipse(r);
        if(item.fraction>=0){
            if(marbles){
                p.save();QPainterPath clip;clip.addEllipse(r);p.setClipPath(clip);
                QColor fill=accent;fill.setAlpha(115);p.fillRect(QRectF(r.left(),r.bottom()-r.height()*fraction,r.width(),r.height()*fraction),fill);p.restore();
            }else{p.setPen(QPen(accent,2,Qt::SolidLine,Qt::RoundCap));p.drawArc(r,90*16,-int(fraction*5760));}
        }
        QFont f=p.font();f.setPixelSize(std::max(7,extent/4));p.setFont(f);p.setPen(fg);p.drawText(r,Qt::AlignCenter,item.value);
        f.setPixelSize(std::max(7,extent/6));p.setFont(f);p.drawText(QRectF(r.x(),extent-9,r.width(),9),Qt::AlignCenter,item.label);p.restore();
    }
    p.end();return pix;
}
}
