// SPDX-License-Identifier: GPL-3.0-or-later
// The on/off switch used in Luvarek Config (moved out of main.cpp in dev26).
#pragma once
#include <QCheckBox>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOption>

class Switch final : public QCheckBox {
public:
 // dev36: the text wraps when there is no room for it on one line (translations are often
 // longer than English, and the page used to scroll sideways).
 explicit Switch(const QString& text,QWidget* parent=nullptr):QCheckBox(text,parent){setMinimumHeight(28);setCursor(Qt::PointingHandCursor);QSizePolicy sp(QSizePolicy::Preferred,QSizePolicy::Minimum);sp.setHeightForWidth(true);setSizePolicy(sp);}
 QSize sizeHint() const override {const int w=fontMetrics().horizontalAdvance(text())+66;return QSize(w,heightForWidth(w));}
 QSize minimumSizeHint() const override {int word=0;for(const auto& part:text().split(' ',Qt::SkipEmptyParts))word=qMax(word,fontMetrics().horizontalAdvance(part));return QSize(qMin(word,200)+66,30);}
 bool hasHeightForWidth() const override {return true;}
 int heightForWidth(int w) const override {const QRect r=fontMetrics().boundingRect(QRect(0,0,qMax(1,w-55),100000),Qt::TextWordWrap,text());return qMax(30,r.height()+8);}
protected:
 bool hitButton(const QPoint& p) const override {return rect().contains(p);}
 void paintEvent(QPaintEvent*) override {
     QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setFont(font());
     const auto pal=palette();const auto group=isEnabled()?QPalette::Active:QPalette::Disabled;
     const QColor fg=pal.color(group,QPalette::WindowText),bg=pal.color(group,QPalette::Window),accent=pal.color(group,QPalette::Highlight);
     const bool on=isChecked();const bool rtl=layoutDirection()==Qt::RightToLeft;
     QRectF track(rtl?width()-46:2,(height()-24)/2.,44,24);
     QColor edge=fg;edge.setAlpha(170);QColor off=bg.lighter(bg.lightness()<128?150:85);
     p.setPen(QPen(on?accent:edge,1.3));p.setBrush(on?accent:off);p.drawRoundedRect(track,12,12);
     const bool right=on!=rtl;const QRectF thumb(track.x()+(right?23:3),track.y()+3,18,18);
     const QColor knob=on?(accent.lightness()>145?QColor("#172018"):Qt::white):fg;
     p.setPen(Qt::NoPen);p.setBrush(knob);p.drawEllipse(thumb);
     p.setPen(fg);const QRect label=rtl?rect().adjusted(0,0,-55,0):rect().adjusted(55,0,0,0);
     p.drawText(label,Qt::AlignVCenter|Qt::TextWordWrap|(rtl?Qt::AlignRight:Qt::AlignLeft),text());
     if(hasFocus()){p.setPen(QPen(fg,1,Qt::DashLine));p.setBrush(Qt::NoBrush);p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),5,5);}
 }
};
