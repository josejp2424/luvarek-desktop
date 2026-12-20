// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../core/dockappearance.hpp"
#include <QPainter>
#include <QPalette>
#include <QRegion>
namespace luvarek::dock {
inline void paintAppearance(QPainter &p,const QRectF &bounds,const QPalette &pal,const DockAppearance &a,bool composite,Qt::Edges seams={}) {
    p.save();p.setCompositionMode(QPainter::CompositionMode_Source);p.fillRect(bounds,Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);p.setRenderHint(QPainter::Antialiasing);
    QColor bg=pal.color(QPalette::Window), edge=pal.color(a.frameColor=="accent"?QPalette::Highlight:QPalette::WindowText);
    bg.setAlpha(composite?qRound(a.backgroundOpacity*255/100.0):255);
    edge.setAlpha(composite?qRound(a.frameOpacity*255/100.0):255);
    const qreal r=std::min<qreal>(a.radius,std::min(bounds.width(),bounds.height())/2);
    const QRectF outline=bounds.adjusted(.5,.5,-.5,-.5);
    if(a.background&&a.backgroundOpacity>0){p.setPen(Qt::NoPen);p.setBrush(bg);p.drawRoundedRect(outline,r,r);}
    if(a.frame&&a.frameOpacity>0){
        // Only suppress shared seams; isolated module outlines stay theme-controlled.
        if(seams){QRegion clip(bounds.toAlignedRect());const QRect b=bounds.toAlignedRect();
            if(seams&Qt::LeftEdge)clip-=QRect(b.left(),b.top(),2,b.height());
            if(seams&Qt::RightEdge)clip-=QRect(b.right()-1,b.top(),2,b.height());
            if(seams&Qt::TopEdge)clip-=QRect(b.left(),b.top(),b.width(),2);
            if(seams&Qt::BottomEdge)clip-=QRect(b.left(),b.bottom()-1,b.width(),2);
            p.setClipRegion(clip,Qt::IntersectClip);
        }
        p.setBrush(Qt::NoBrush);p.setPen(QPen(edge,1));p.drawRoundedRect(outline,r,r);
    }
    p.restore();
}
}
