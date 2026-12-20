// SPDX-License-Identifier: GPL-3.0-or-later
#include "decoration.hpp"
#include "decorations.hpp"
#include <QApplication>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QString>
#include <cmath>
namespace luvarek {
namespace {
// A restrained hairline and a subtle separator, not a saturated focus stripe.
void drawEdges(QPainter& p,const Engine::Decoration& d,bool outline,bool separatorLine){
    const int height=d.height;
    const QColor edge=QColor::fromRgb(d.outline);
    if(outline){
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
    }else{
        // The frame sides still need their edge colour next to the client borders.
        p.fillRect(0,0,1,height,edge);p.fillRect(d.width-1,0,1,height,edge);
    }
    if(separatorLine){QColor separator=edge;separator.setAlpha(120);p.fillRect(1,height-1,d.width-2,1,separator);}
}
void drawCaption(QPainter& p,const Engine::Decoration& d,int weight,bool center){
    const int height=d.height;
    QFont font=QApplication::font();font.setWeight(QFont::Weight(weight));p.setFont(font);p.setPen(QColor::fromRgb(d.foreground));
    const int reserved=d.buttonArea()+8;
    QRect titleRect(reserved,1,std::max(0,d.width-2*reserved),height-2);
    // Narrow windows keep the label left-aligned, with no overlap with controls.
    const bool centered=center&&titleRect.width()>=90;
    if(!centered)titleRect=d.buttonsLeft?QRect(reserved,1,std::max(0,d.width-reserved-10),height-2):QRect(10,1,std::max(0,d.width-reserved-10),height-2);
    const auto caption=QString::fromUtf8(d.caption.data(),qsizetype(d.caption.size())).simplified();
    p.drawText(titleRect,(centered?Qt::AlignHCenter:Qt::AlignLeft)|Qt::AlignVCenter|Qt::TextSingleLine,QFontMetrics(font).elidedText(caption,Qt::ElideRight,titleRect.width()));
}
std::vector<uint32_t> pixels(const QImage& image){
    std::vector<uint32_t> result(size_t(image.width())*image.height());
    for(int y=0;y<image.height();++y){const auto* row=reinterpret_cast<const QRgb*>(image.constScanLine(y));for(int x=0;x<image.width();++x)result[size_t(y)*image.width()+x]=row[x]&0xffffffu;}
    return result;
}
DecorationColors colorsOf(const Engine::Decoration& d){
    DecorationColors c;
    c.text=d.foreground&0xffffffu;c.background=d.background&0xffffffu;c.highlight=d.accent&0xffffffu;
    if(!d.active){ // a quieter accent in inactive windows
        const QColor a=QColor::fromRgb(c.highlight),b=QColor::fromRgb(c.background);
        c.highlight=QColor((a.red()+b.red())/2,(a.green()+b.green())/2,(a.blue()+b.blue())/2).rgb()&0xffffffu;
    }
    const QColor a=QColor::fromRgb(c.highlight);
    c.highlightedText=(0.2126*a.redF()+0.7152*a.greenF()+0.0722*a.blueF())>0.5?0x111111u:0xffffffu;
    return c;
}
// The title background, 3-slice: the caps keep their aspect, the middle stretches.
void drawTitleBackground(QPainter& p,const Engine::Decoration& d,const DecorationTheme& t,const DecorationColors& c,bool mirrored){
    const auto& a=(!d.active && t.inactiveTitle.valid()) ? t.inactiveTitle : t.title;
    if(!a.valid())return;
    const double scale=d.height/a.height;
    const int full=std::max(1,int(std::lround(a.width*scale)));
    const QImage img=t.image(a,QSize(full,d.height),c);
    if(img.isNull())return;
    int l=int(std::lround(t.sliceLeft*scale)),r=int(std::lround(t.sliceRight*scale));
    const int srcMid=std::max(1,full-l-r);
    int dl=l,dr=r;
    if(dl+dr>d.width){const double k=double(d.width)/(dl+dr);dl=int(dl*k);dr=d.width-dl;}
    p.save();
    if(mirrored){p.translate(d.width,0);p.scale(-1,1);}
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRect(0,0,dl,d.height),img,QRect(0,0,l,d.height));
    p.drawImage(QRect(d.width-dr,0,dr,d.height),img,QRect(full-r,0,r,d.height));
    if(d.width-dl-dr>0)p.drawImage(QRect(dl,0,d.width-dl-dr,d.height),img,QRect(l,0,srcMid,d.height));
    p.restore();
}
}

void applyDecorationGeometry(Engine::Decoration& d,const DecorationTheme* t){
    if(!t){d.slot=32;d.margin=0;d.rank={0,1,2};return;}
    d.slot=t->buttonWidth;d.margin=t->buttonMargin;
    for(int i=0;i<3;++i)d.rank[size_t(i)]=uint8_t(t->rank[size_t(i)]);
}

std::vector<uint32_t> renderDecoration(const Engine::Decoration& d){
    const int height=d.height;
    QImage image(d.width,height,QImage::Format_RGB32);
    if(image.isNull())return {};
    const QColor bg=QColor::fromRgb(d.background), fg=QColor::fromRgb(d.foreground);
    image.fill(bg);
    QPainter p(&image);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::TextAntialiasing);
    drawEdges(p,d,true,true);
    drawCaption(p,d,QFont::Medium,true);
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
    p.end();
    return pixels(image);
}

std::vector<uint32_t> renderDecoration(const Engine::Decoration& d,const DecorationTheme* t){
    if(!t)return renderDecoration(d);
    const int height=d.height;
    QImage image(d.width,height,QImage::Format_RGB32);
    if(image.isNull())return {};
    image.fill(QColor::fromRgb(d.background));
    const DecorationColors colors=colorsOf(d);
    const bool mirrored=t->mirror&&d.buttonsLeft!=t->layoutLeft;
    QPainter p(&image);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::TextAntialiasing);
    drawTitleBackground(p,d,*t,colors,mirrored);
    drawEdges(p,d,t->outline,t->separator);
    auto caption = d;
    const QString text = d.active ? t->activeText : t->inactiveText;
    if (!text.isEmpty()) caption.foreground = QColor(text).rgb() & 0xffffffu;
    drawCaption(p,caption,t->weight,t->alignCenter);
    const int bw=d.buttonWidth(),side=std::min(bw,height);
    for(int i=0;i<3&&side>0;++i){
        const DecorationAsset* a=&t->buttons[size_t(i)];
        if(i==DecorationTheme::Maximize&&d.maximized&&t->buttons[DecorationTheme::Restore].valid())a=&t->buttons[DecorationTheme::Restore];
        if(!a->valid())continue;
        const QImage strip=t->image(*a,QSize(side*a->frames,side),colors);
        if(strip.isNull())continue;
        const bool hovered=d.hover==i, pressed=d.pressed==i&&hovered;
        const int frame=(a->frames==6&&!d.active?3:0)+(pressed?2:hovered?1:0);
        const QPoint at(d.buttonCenter(i)-side/2,(height-side)/2);
        p.drawImage(at,strip,QRect(frame*side,0,side,side));
    }
    p.end();
    return pixels(image);
}
}
