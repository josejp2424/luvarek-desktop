// SPDX-License-Identifier: GPL-3.0-or-later
#include "../panel/categorydock.hpp"
#include "../panel/dockvisual.hpp"
#include "../panel/magnifier.hpp"
#include <QHBoxLayout>
#include <QCursor>
#include <cmath>
#include <QProcess>
#include <QElapsedTimer>
#include <QThread>
#include <QEventLoop>
#include <QApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QTemporaryDir>
#include <QToolButton>
#include <QScrollBar>
#include <QFile>
#include <QDir>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": " #x "\n";return 1;}}while(0)
int main(int argc,char **argv){
    QTemporaryDir temp;CHECK(temp.isValid());qputenv("XDG_CONFIG_HOME",(temp.path()+"/config").toUtf8());qputenv("XDG_DATA_HOME",(temp.path()+"/data").toUtf8());qputenv("XDG_DATA_DIRS",(temp.path()+"/other").toUtf8());QApplication app(argc,argv);
    const bool glass=argc>1;
    {
        // 0.1.6-dev13: type-to-search ranking (accents and case ignored, all words must match).
        auto app=[](const QString &id,const QString &name,const QString &comment,const QString &exec){luvarek::menu::App a;a.id=id;a.name=name;a.comment=comment;a.exec=exec;return a;};
        const QList<luvarek::menu::App> apps{app("writer","LibreOffice Writer","Word processor","libreoffice --writer"),app("impress","LibreOffice Impress","Presentations","libreoffice --impress"),
            app("calc","Calc","Calculator","gnome-calculator"),app("config","Configuración de Luvarek","Preferencias","luvarek-config"),app("ff","Navegador","Web browser","firefox %u")};
        auto names=[](const QList<luvarek::menu::App> &list){QStringList n;for(const auto &a:list)n<<a.name;return n;};
        CHECK(names(luvarek::searchApps(apps,"cal")).value(0)=="Calc");
        CHECK(names(luvarek::searchApps(apps,"libre i")).value(0)=="LibreOffice Impress");
        CHECK(names(luvarek::searchApps(apps,"CONFIGURACION"))==QStringList{"Configuración de Luvarek"});
        CHECK(names(luvarek::searchApps(apps,"firefox"))==QStringList{"Navegador"}); // by the command
        CHECK(luvarek::searchApps(apps,"zzz").isEmpty()&&luvarek::searchApps(apps,"  ").isEmpty());
    }
    QProcess compositor;
    if(glass){
        compositor.start(QString::fromLocal8Bit(argv[1]),{"--backend","xrender","--no-shadow"});
        CHECK(compositor.waitForStarted());QElapsedTimer elapsed;elapsed.start();
        while(!luvarek::dockvisual::composited()&&elapsed.elapsed()<4000)QThread::msleep(40);
        CHECK(luvarek::dockvisual::composited());
    }
    auto p=luvarek::PanelSettings::read();CHECK(p.dock.mode=="panel");QDir().mkpath(luvarek::configDir());QSettings ini(luvarek::configDir()+"/panel.conf",QSettings::IniFormat);
    luvarek::DockSettings d;d.mode="dock";d.zoom=170;d.left="integrated";d.tray="hidden";d.menu=false;d.workspaces=false;d.cpu=false;d.ram=false;d.temperature=false;d.write(ini);p.write();CHECK(luvarek::PanelSettings::read().dock==d);ini.setValue("Dock/Zoom",999);ini.setValue("Dock/Layout","invalid");ini.sync();CHECK(luvarek::DockSettings::read(ini).zoom==200&&luvarek::DockSettings::read(ini).layout=="fan");
    QDir().mkpath(temp.path()+"/data/applications");QFile desktop(temp.path()+"/data/applications/dock-fixture.desktop");CHECK(desktop.open(QIODevice::WriteOnly));desktop.write("[Desktop Entry]\nType=Application\nName=Dock Fixture\nExec=/bin/true\nIcon=preferences-desktop\nCategories=DesktopSettings;\n");desktop.close();
    luvarek::CategoryDock dock;dock.show();
    for(const QString &layout:QStringList{"fan","grid","stack","arc"}){d.layout=layout;dock.configure(d,44,380,false);auto *button=dock.findChild<QToolButton*>("dockCategory_Desktop");CHECK(button);button->click();QApplication::processEvents();auto *popup=dock.findChild<QWidget*>("luvarekDockPopup");CHECK(popup&&popup->isVisible());CHECK(popup->findChild<QToolButton*>("dockApp_dock-fixture.desktop"));CHECK(popup->testAttribute(Qt::WA_TranslucentBackground)==glass);CHECK(glass?popup->mask().isEmpty():!popup->mask().isEmpty());popup->close();QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);}
    {
        // 0.1.6-dev14: opening a category uses the list and the icons kept in memory: the
        // same application keeps the very same icon from one popup to the next.
        auto open=[&]{auto *b=dock.findChild<QToolButton*>("dockCategory_Desktop");b->click();QApplication::processEvents();QWidget *p=nullptr;for(auto *w:dock.findChildren<QWidget*>("luvarekDockPopup"))if(w->isVisible())p=w;return p;};
        d.layout="grid";d.iconShape="marbles";dock.configure(d,44,380,false);
        auto *first=open();CHECK(first);auto *app=first->findChild<QToolButton*>("dockApp_dock-fixture.desktop");CHECK(app);const auto key=app->icon().cacheKey();first->close();QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        auto *second=open();CHECK(second);app=second->findChild<QToolButton*>("dockApp_dock-fixture.desktop");CHECK(app&&app->icon().cacheKey()==key);second->close();QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        // A .desktop added while the dock is hidden is picked up when it shows again.
        dock.hide();QFile later(temp.path()+"/data/applications/dock-later.desktop");CHECK(later.open(QIODevice::WriteOnly));later.write("[Desktop Entry]\nType=Application\nName=Dock Later\nExec=/bin/false\nIcon=preferences-desktop\nCategories=DesktopSettings;\n");later.close();
        QEventLoop wait;QTimer::singleShot(900,&wait,&QEventLoop::quit);wait.exec();
        dock.show();QApplication::processEvents();QEventLoop settle;QTimer::singleShot(50,&settle,&QEventLoop::quit);settle.exec();
        auto *third=open();CHECK(third&&third->findChild<QToolButton*>("dockApp_dock-later.desktop"));third->close();QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        QFile::remove(later.fileName());d.iconShape="native";
    }
    {
        // 0.1.6-dev13: search results popup; typing filters, Backspace widens, Escape closes.
        d.layout="fan";dock.configure(d,44,380,false);dock.openSearch("dock");QApplication::processEvents();
        QWidget *search=nullptr;for(auto *w:dock.findChildren<QWidget*>("luvarekDockPopup"))if(w->property("search").toBool()&&w->isVisible())search=w;
        CHECK(search&&search->findChild<QToolButton*>("dockApp_dock-fixture.desktop"));
        auto key=[&](int k,const QString &text){QKeyEvent e(QEvent::KeyPress,k,Qt::NoModifier,text);QCoreApplication::sendEvent(search,&e);QApplication::processEvents();};
        key(Qt::Key_Z,"z");CHECK(!search->findChild<QToolButton*>("dockApp_dock-fixture.desktop"));
        key(Qt::Key_Backspace,{});CHECK(search->findChild<QToolButton*>("dockApp_dock-fixture.desktop"));
        key(Qt::Key_Escape,{});QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        for(auto *w:dock.findChildren<QWidget*>("luvarekDockPopup"))CHECK(!w->isVisible());
    }
    // dev18: side column and an enlarged free-layout category grid, then back to a row.
    {
        d.animate=false;d.names=false;d.overflow="carousel";
        dock.configure(d,36,100,false,-1,40);QApplication::processEvents();
        CHECK(dock.width()<dock.height());CHECK(dock.verticalScrollBar()->maximum()>0);
        auto b=dock.buttons();CHECK(b.size()>1);CHECK(b[0]->x()==b[1]->x()&&b[0]->y()<b[1]->y());
        dock.configure(d,36,200,false,1,100);QApplication::processEvents();
        b=dock.buttons();CHECK(b.size()>1);CHECK(b[0]->y()==b[1]->y()&&b[0]->x()<b[1]->x());
        dock.configure(d,36,380,false);QApplication::processEvents();
        b=dock.buttons();CHECK(b[0]->y()==b[1]->y()&&b[0]->x()<b[1]->x());
    }
    // Force overflow on a narrow dock, then exercise all three modes and settings persistence.
    d.animate=false;d.names=false;
    for(const QString &mode:QStringList{"carousel","expand","nova"}){
        d.overflow=mode;d.write(ini);CHECK(luvarek::DockSettings::read(ini).overflow==mode);
        dock.configure(d,44,100,false);QApplication::processEvents();
        CHECK(dock.horizontalScrollBar()->maximum()>0);
        if(mode=="carousel"){
            auto *next=dock.findChild<QToolButton*>("dockOverflowForward");CHECK(next&&next->isVisible());
            dock.horizontalScrollBar()->setValue(0);next->click();CHECK(dock.horizontalScrollBar()->value()>0);
        }else{
            auto *more=dock.findChild<QToolButton*>("dockOverflowMore");CHECK(more&&more->isVisible());more->click();QApplication::processEvents();
            auto *expanded=dock.findChild<QWidget*>("luvarekDockOverflow");CHECK(expanded&&expanded->isVisible());
            CHECK(expanded->findChild<QToolButton*>("dockOverflow_Desktop"));
            expanded->close();QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        }
    }
    ini.setValue("Dock/Overflow","invalid");ini.sync();CHECK(luvarek::DockSettings::read(ini).overflow=="carousel");
    if(glass){
        d.overflow="nova";d.animate=true;dock.configure(d,44,100,false);QApplication::processEvents();
        dock.findChild<QToolButton*>("dockOverflowMore")->click();QApplication::processEvents();
        auto *nova=dock.findChild<QWidget*>("luvarekDockOverflow");CHECK(nova&&nova->testAttribute(Qt::WA_TranslucentBackground));
        auto *icon=nova->findChild<QToolButton*>("dockOverflow_Desktop");CHECK(icon&&icon->property("nova").toBool());
        QEventLoop falling;QTimer::singleShot(200,&falling,&QEventLoop::quit);falling.exec();nova->close();QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        // 0.1.6-dev3: one magnifier layer for a whole row, continuous zoom.
        QWidget bar;auto *h=new QHBoxLayout(&bar);h->setContentsMargins(4,4,4,4);h->setSpacing(4);QList<QToolButton*> row;
        for(int i=0;i<6;++i){auto *b=new QToolButton(&bar);b->setIconSize(QSize(28,28));QPixmap pix(28,28);pix.fill(QColor::fromHsv(i*50,200,220));b->setIcon(QIcon(pix));b->setFixedSize(36,36);b->setToolTip(QString("App %1").arg(i));h->addWidget(b);row<<b;}
        bar.move(200,500);bar.show();QApplication::processEvents();
        luvarek::dockvisual::Magnifier zoom;zoom.setButtons(row);zoom.setOptions(true,180,false);
        const QPoint hot=row[2]->mapToGlobal(row[2]->rect().center());QCursor::setPos(hot);QApplication::processEvents();zoom.pointerAt(hot);
        QEventLoop loop;QTimer::singleShot(400,&loop,&QEventLoop::quit);loop.exec();
        CHECK(zoom.isActive()&&zoom.layerWidget()&&zoom.layerWidget()->isVisible());
        CHECK(luvarek::dockvisual::Magnifier::magnified(row[2]));CHECK(zoom.intensity()>0.95);
        CHECK(zoom.layerWidget()->height()>row[2]->height()+20);
        QCursor::setPos(QPoint(5,5));QEventLoop away;QTimer::singleShot(450,&away,&QEventLoop::quit);away.exec();CHECK(!zoom.isActive()&&!luvarek::dockvisual::Magnifier::magnified(row[2]));
        QCursor::setPos(hot);QApplication::processEvents();zoom.pointerAt(hot);CHECK(zoom.isActive());
        QCursor::setPos(QPoint(5,5));QApplication::processEvents();zoom.reset();CHECK(!zoom.isActive()&&!luvarek::dockvisual::Magnifier::magnified(row[2]));
        QEventLoop settle;QTimer::singleShot(80,&settle,&QEventLoop::quit);settle.exec();CHECK(!zoom.layerWidget()->isVisible());
        // 0.1.6-dev13: a button never stays blank when the layer is gone (hidden by anyone):
        // the mark is ignored at once and the magnifier gives the row back on its next tick.
        QCursor::setPos(hot);QApplication::processEvents();zoom.pointerAt(hot);
        QEventLoop again;QTimer::singleShot(400,&again,&QEventLoop::quit);again.exec();CHECK(luvarek::dockvisual::Magnifier::magnified(row[2]));
        zoom.layerWidget()->hide();CHECK(!luvarek::dockvisual::Magnifier::magnified(row[2]));
        QEventLoop healed;QTimer::singleShot(150,&healed,&QEventLoop::quit);healed.exec();CHECK(!zoom.isActive()&&!row[2]->property("luvarekMagnified").isValid());
        QCursor::setPos(QPoint(5,5));QApplication::processEvents();zoom.reset();
        compositor.terminate();if(!compositor.waitForFinished(2000)){compositor.kill();compositor.waitForFinished();}
    }
    {
        // Layout: point under the pointer fixed, no overlap, symmetric falloff, rest = base.
        QVector<double> c,b;for(int i=0;i<9;++i){c<<20+i*40;b<<32;}
        for(double cursor:{20.,95.,180.,181.5,250.,340.}){
            QVector<double> s;auto x=luvarek::dockvisual::magnifiedCenters(c,b,cursor,1.8,1.,3.,&s);
            for(int i=0;i+1<9;++i)CHECK(x[i+1]-s[i+1]/2>=x[i]+s[i]/2+8-1e-6);
            int under=-1;for(int i=0;i<9;++i)if(std::abs(cursor-c[i])<=20)under=i;
            if(under>=0)CHECK(std::abs(cursor-x[under])<=s[under]/2+4);
        }
        QVector<double> s;auto x=luvarek::dockvisual::magnifiedCenters(c,b,180,1.8,1.,3.,&s);CHECK(std::abs(s[4]-57.6)<1e-6&&std::abs(s[3]-s[5])<1e-6&&std::abs(x[4]-180)<1e-6);
        x=luvarek::dockvisual::magnifiedCenters(c,b,180,1.8,0.,3.,&s);for(int i=0;i<9;++i)CHECK(std::abs(x[i]-c[i])<1e-9&&s[i]==32);
    }
    return 0;
}
