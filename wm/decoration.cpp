// SPDX-License-Identifier: GPL-3.0-or-later
#include "decoration.hpp"
#include <QApplication>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QString>
namespace luvarek {
std::vector<uint32_t> renderDecoration(const Engine::Decoration& d){
    const int height=d.height;
    QImage image(d.width,height,QImage::Format_RGB32);
    if(image.isNull())return {};
    const QColor bg=QColor::fromRgb(d.background), fg=QColor::fromRgb(d.foreground), edge=QColor::fromRgb(d.outline);
    image.fill(bg);
    QPainter p(&image);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::TextAntialiasing);
    // A restrained hairline and a subtle separator, not a saturated focus stripe.
    const qreal thickness=std::max(1,d.borderWidth), inset=thickness/2.0+0.5;
    const qreal r=std::clamp(qreal(d.radius),0.,std::min(qreal(height-3),d.width/2.-2));
    if(r>inset && !d.maximized){
        // Follow Picom's upper clipping arc inside the frame, rather than drawing
        // straight hairlines through the removed corners.
        QPainterPath line;line.moveTo(inset,height);line.lineTo(inset,r);
        line.cubicTo(inset,r-(r-inset)*.55228475,r-(r-inset)*.55228475,inset,r,inset);line.lineTo(d.width-r,inset);
        line.cubicTo(d.width-r+(r-inset)*.55228475,inset,d.width-inset,r-(r-inset)*.55228475,d.width-inset,r);line.lineTo(d.width-inset,height);
        p.setPen(QPen(edge,thickness));p.setBrush(Qt::NoBrush);p.drawPath(line);
    }else{p.fillRect(0,0,d.width,1,edge);p.fillRect(0,0,1,height,edge);p.fillRect(d.width-1,0,1,height,edge);}
    QColor separator=edge;separator.setAlpha(120);p.fillRect(1,height-1,d.width-2,1,separator);
    QFont font=QApplication::font();font.setWeight(QFont::Medium);p.setFont(font);p.setPen(fg);
    int reserved=3*d.buttonWidth()+8;
    QRect titleRect(reserved,1,std::max(0,d.width-2*reserved),height-2);
    // Narrow windows keep the label left-aligned, with no overlap with controls.
    const bool centered=titleRect.width()>=90;
    if(!centered)titleRect=d.buttonsLeft?QRect(reserved,1,std::max(0,d.width-reserved-10),height-2):QRect(10,1,std::max(0,d.width-reserved-10),height-2);
    const auto caption=QString::fromUtf8(d.caption.data(),qsizetype(d.caption.size())).simplified();
    p.drawText(titleRect,(centered?Qt::AlignHCenter:Qt::AlignLeft)|Qt::AlignVCenter|Qt::TextSingleLine,QFontMetrics(font).elidedText(caption,Qt::ElideRight,titleRect.width()));
    for(int i=0;i<3;++i){
        const QPointF center(d.buttonCenter(i),height/2.0);
        const bool hovered=d.hover==i, pressed=d.pressed==i&&hovered;
        QColor ink=fg;
        if(hovered){QColor fill=i==0?QColor(199,65,72):fg;if(i!=0)fill.setAlpha(pressed?58:33);else if(pressed)fill=fill.darker(125);p.setPen(Qt::NoPen);p.setBrush(fill);p.drawEllipse(center,12,12);if(i==0)ink=Qt::white;}
        p.setBrush(Qt::NoBrush);p.setPen(QPen(ink,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.save();p.translate(center);
        if(i==0){p.drawLine(QPointF(-5,-5),QPointF(5,5));p.drawLine(QPointF(-5,5),QPointF(5,-5));}
        else if(i==1){const qreal dy=d.maximized?1:-1;p.drawLine(QPointF(-5,-dy*3),QPointF(0,dy*2));p.drawLine(QPointF(0,dy*2),QPointF(5,-dy*3));}
        else {p.drawLine(QPointF(-5,4),QPointF(5,4));}
        p.restore();
    }
    p.end();std::vector<uint32_t> result(size_t(d.width)*height);
    for(int y=0;y<height;++y){const auto* row=reinterpret_cast<const QRgb*>(image.constScanLine(y));for(int x=0;x<d.width;++x)result[size_t(y)*d.width+x]=row[x]&0xffffffu;}
    return result;
}
}
