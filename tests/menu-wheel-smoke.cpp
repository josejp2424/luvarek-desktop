// SPDX-License-Identifier: GPL-3.0-or-later
#include "startpopup.hpp"
#include <QApplication>
#include <QWidget>
#include <QAbstractButton>
#include <QLabel>
#include <QLineEdit>
#include <QScrollBar>
#include <QWheelEvent>
#include <QJsonObject>
#include <memory>
#include <iostream>
using namespace luvarek::menu;
#define CHECK(x) do { if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<": "<<#x<<'\n';return 1;} } while(0)
static void wheel(QWidget* child,int delta){QWheelEvent event(QPointF(2,2),QPointF(2,2),QPoint(),QPoint(0,delta),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(child,&event);}
int main(int argc,char** argv){
 QApplication app(argc,argv);app.setQuitOnLastWindowClosed(false);
 QList<App> many;for(int i=0;i<40;++i){App a;a.id=QString("test%1.desktop").arg(i);a.name=QString("Test %1").arg(i,2,10,QChar('0'));a.exec=QString("/bin/true %1").arg(i);many<<a;}
 QList<Group> groups{{"Favorites","Favorites","",{many.first()}},{"One","Utilities","",many},{"Two","Graphics","",{many.last()}}};
 std::unique_ptr<QWidget> popup(createStartPopup(groups,QJsonObject{},app.palette(),{},{}));
 auto* label=popup->findChild<QLabel*>("categoryHeading");auto* search=popup->findChild<QLineEdit*>("menuSearch");auto* bar=popup->findChild<QScrollBar*>("applicationScroll");auto* card=popup->findChild<QAbstractButton*>("applicationCard0");
 CHECK(label&&search&&bar&&card);showStartPopup(popup.get(),QPoint(10,10),false);app.processEvents();
 auto initial=label->text();wheel(label,-60);CHECK(label->text()==initial);wheel(label,-60);CHECK(label->text()=="Utilities"&&bar->maximum()==2);
 wheel(card,-120);CHECK(bar->value()==1&&card->text()=="Test 18");wheel(card,-120);CHECK(bar->value()==2&&card->text()=="Test 36");wheel(card,-120);CHECK(label->text()=="Utilities"&&bar->value()==2);
 bar->setValue(0);CHECK(card->text()=="Test 00");wheel(label,-120);CHECK(label->text()=="Graphics"&&!bar->isVisible());wheel(label,120);CHECK(label->text()=="Utilities");
 search->setText("Test");CHECK(bar->maximum()==1);wheel(card,-120);CHECK(bar->value()==1);search->clear();CHECK(label->text()=="Utilities");
 popup->close();showStartPopup(popup.get(),QPoint(10,10),false);CHECK(label->text()==initial);wheel(label,-120);CHECK(label->text()=="Utilities");
 std::cout<<"Wheel stays in application pages; category controls remain independent\n";
}
