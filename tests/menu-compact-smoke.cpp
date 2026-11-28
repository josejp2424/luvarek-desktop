// SPDX-License-Identifier: GPL-3.0-or-later
#include "compactpopup.hpp"
#include <QApplication>
#include <QAbstractButton>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QSlider>
#include <QScrollBar>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QWidget>
#include <memory>
#include <iostream>
using namespace luvarek::menu;
#define CHECK(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<'\n';return 1;} } while(0)
static void wheel(QWidget* w,int d){QWheelEvent e(QPointF(2,2),QPointF(2,2),QPoint(),QPoint(0,d),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(w,&e);}
int main(int argc,char** argv){
 QApplication app(argc,argv);app.setQuitOnLastWindowClosed(false);
 QList<App> many;for(int i=0;i<21;++i){App a;a.id=QString("test%1.desktop").arg(i);a.name=QString("Test program %1").arg(i,2,10,QChar('0'));a.exec=QString("/bin/true %1").arg(i);many<<a;}
 QList<Group> groups{{"Desktop","Desktop","",many},{"System","System","",{many.first()}},{"Accessories","Utilities","",{many.first()}},{"Graphics","Graphics","",{many.last()}}};
 std::unique_ptr<QWidget> popup(createCompactPopup(groups,QJsonObject{},app.palette()));
 auto* heading=popup->findChild<QLabel*>("compactHeading");auto* search=popup->findChild<QLineEdit*>("menuSearch");auto* third=popup->findChild<QToolButton*>("compactTab2");
 auto* left=popup->findChild<QToolButton*>("categoryPrev");auto* right=popup->findChild<QToolButton*>("categoryNext");auto* scroll=popup->findChild<QSlider*>("categoryScroll");auto* pages=popup->findChild<QScrollBar*>("applicationScroll");
 auto* card=popup->findChild<QAbstractButton*>("applicationCard0");auto* prev=popup->findChild<QToolButton*>("applicationPrev");auto* next=popup->findChild<QToolButton*>("applicationNext");
 CHECK(heading&&search&&third&&left&&right&&scroll&&pages&&card&&prev&&next);
 showCompactPopup(popup.get(),QPoint(0,0),false);app.processEvents();
 auto initial=heading->text();wheel(scroll,-60);CHECK(heading->text()==initial);wheel(scroll,-60);CHECK(heading->text()==tr("desktop"));
 CHECK(pages->isVisible()&&pages->maximum()==2&&pages->value()==0&&scroll->value()==1);
 CHECK(card->text()=="Test program 00");wheel(card,-60);CHECK(pages->value()==0);wheel(card,-60);CHECK(pages->value()==1&&card->text()=="Test program 08");
 wheel(card,-120);CHECK(pages->value()==2&&card->text()=="Test program 16");wheel(card,-120);CHECK(pages->value()==2&&scroll->value()==1&&heading->text()==tr("desktop"));
 prev->click();CHECK(pages->value()==1);next->click();CHECK(pages->value()==2);pages->setValue(0);CHECK(card->text()=="Test program 00");
 wheel(scroll,-120);CHECK(scroll->value()==2);CHECK(heading->text()==tr("system"));CHECK(pages->maximum()==0&&!pages->isVisible());wheel(card,-120);CHECK(scroll->value()==2&&heading->text()==tr("system")&&pages->value()==0);right->click();CHECK(heading->text()=="Utilities");right->click();CHECK(heading->text()=="Graphics");left->click();CHECK(heading->text()=="Utilities");
 search->setText("Test program");CHECK(heading->text()==tr("apps")&&pages->maximum()==2);wheel(card,-120);CHECK(pages->value()==1&&scroll->value()==3);search->clear();CHECK(heading->text()=="Utilities");
 popup->hide();showCompactPopup(popup.get(),QPoint(0,0),false);CHECK(scroll->value()==0&&heading->text()==initial);
 return 0;
}
