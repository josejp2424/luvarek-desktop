// SPDX-License-Identifier: GPL-3.0-or-later
// Native widget, inspired by JWM Essora Desklet's conditional sampling.
#include "core.hpp"
#include "meminfo.hpp"
#include "widgetcolors.hpp"
#include "appearance.hpp"
#include "panelsettings.hpp"
#include <QApplication>
#include <QWidget>
#include <QPainter>
#include <QTimer>
#include <QFileSystemWatcher>
#include <QDateTime>
#include <QLocale>
#include <QFile>
#include <QDir>
#include <QScreen>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrl>
#include <QRegularExpression>
#include <xcb/xcb.h>
#include <cstdlib>
#include <numeric>
namespace {
class Desklet:public QWidget {
 luvarek::WidgetColors colors;
 QTimer minute,sample,weatherTimer,compositorTimer;QFileSystemWatcher watch;QNetworkAccessManager network;QNetworkReply* reply=nullptr;
 bool metrics=false,weather=false,monitor=false,transparent=false,wantsTransparency=false;int interval=2;QString city,weatherText;quint64 total=0,idle=0;int cpu=0,ram=0;bool initialized=false;
 void readMetrics(){if(!metrics)return;QFile stat("/proc/stat");if(stat.open(QIODevice::ReadOnly)){auto parts=QString::fromLatin1(stat.readLine()).simplified().split(' ');if(parts.size()>=9){quint64 t=0;for(int i=1;i<=8;++i)t+=parts[i].toULongLong();auto id=parts[4].toULongLong()+parts[5].toULongLong();if(initialized&&t>total&&id>=idle)cpu=qBound(0,int(100.*(1.-double(id-idle)/double(t-total))),100);total=t;idle=id;initialized=true;}}/* dev26-fix1: the old loop used QFile::atEnd(), which is true at once for /proc files (size 0), so RAM stayed at 0 %. */const int used=luvarek::memoryUsedPercent();if(used>=0)ram=used;update();}
 void fetch(){if(!weather||city.isEmpty()||reply)return;QUrl url(QStringLiteral("https://wttr.in/")+QString::fromUtf8(QUrl::toPercentEncoding(city))+QStringLiteral("?format=%25t%20%25C&m"));QNetworkRequest request(url);request.setTransferTimeout(12000);request.setRawHeader("User-Agent","Luvarek-Widgets/0.1");request.setRawHeader("Accept-Language",QLocale::system().name().left(2).toUtf8());reply=network.get(request);auto* current=reply;connect(current,&QNetworkReply::finished,this,[this,current]{if(current==reply){reply=nullptr;if(weather&&current->error()==QNetworkReply::NoError){weatherText=QString::fromUtf8(current->readAll().left(256)).simplified();update();}}current->deleteLater();});}
 void armClock(){minute.start((60-QTime::currentTime().second())*1000-QTime::currentTime().msec()+30);}
 void reload(){const auto path=luvarek::configDir()+"/desktop.conf";if(QFile::exists(path)&&!watch.files().contains(path))watch.addPath(path);QSettings s(path,QSettings::IniFormat);s.sync();colors=luvarek::WidgetColors::read(s);monitor=s.value("Widgets/Layout","mini").toString()=="monitor";metrics=monitor||s.value("Widgets/Metrics",false).toBool();interval=qBound(2,s.value("Widgets/Interval",2).toInt(),60);bool nextWeather=s.value("Widgets/Weather",false).toBool();QString nextCity=s.value("Widgets/Location").toString().trimmed();bool changed=nextWeather!=weather||nextCity!=city;weather=nextWeather;city=nextCity;if(changed){weatherText.clear();if(reply){auto* old=reply;reply=nullptr;old->abort();}weatherTimer.stop();if(weather){fetch();weatherTimer.start(1800000);}}
  wantsTransparency=s.value("Widgets/Transparent",false).toBool();transparent=wantsTransparency&&compositor();if(wantsTransparency&&!compositorTimer.isActive())compositorTimer.start(3000);else if(!wantsTransparency)compositorTimer.stop();if(metrics){if(!sample.isActive()||sample.interval()!=interval*1000){initialized=false;sample.start(interval*1000);readMetrics();}}else{sample.stop();initialized=false;}
  auto* screen=QGuiApplication::primaryScreen();if(!screen)return;auto r=screen->geometry();int w=qBound(220,s.value("Widgets/Width",510).toInt(),qMax(220,qMin(800,r.width())));int h=metrics?210:145;int x=s.value("Widgets/X",-1).toInt(),y=s.value("Widgets/Y",27).toInt();if(x<0)x=r.width()-w-24;setGeometry(r.x()+qBound(0,x,qMax(0,r.width()-w)),r.y()+qBound(0,y,qMax(0,r.height()-h)),w,h);update();}
 bool compositor(){int screen=0;auto* c=xcb_connect(nullptr,&screen);if(!c||xcb_connection_has_error(c)){if(c)xcb_disconnect(c);return false;}auto name=QByteArray("_NET_WM_CM_S")+QByteArray::number(screen);auto* a=xcb_intern_atom_reply(c,xcb_intern_atom(c,0,name.size(),name.constData()),nullptr);bool yes=false;if(a){auto* r=xcb_get_selection_owner_reply(c,xcb_get_selection_owner(c,a->atom),nullptr);yes=r&&r->owner;std::free(r);std::free(a);}xcb_disconnect(c);return yes;}
 void mark(){
  auto* c=xcb_connect(nullptr,nullptr);
  if(!c||xcb_connection_has_error(c)){if(c)xcb_disconnect(c);return;}
  auto atom=[&](const QByteArray& name){auto* r=xcb_intern_atom_reply(c,xcb_intern_atom(c,0,name.size(),name.constData()),nullptr);xcb_atom_t a=r?r->atom:0;std::free(r);return a;};
  const auto w=xcb_window_t(winId());
  const auto marker=atom("_LUVAREK_DESKLET"),type=atom("_NET_WM_WINDOW_TYPE"),desktop=atom("_NET_WM_WINDOW_TYPE_DESKTOP");
  uint32_t one=1;
  if(marker)xcb_change_property(c,XCB_PROP_MODE_REPLACE,w,marker,XCB_ATOM_CARDINAL,32,1,&one);
  if(type&&desktop)xcb_change_property(c,XCB_PROP_MODE_REPLACE,w,type,XCB_ATOM_ATOM,32,1,&desktop);
  auto* sync=xcb_get_input_focus_reply(c,xcb_get_input_focus(c),nullptr);std::free(sync);xcb_disconnect(c);
 }

protected:
 void paintEvent(QPaintEvent*) override{QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setCompositionMode(QPainter::CompositionMode_Source);p.fillRect(rect(),Qt::transparent);p.setCompositionMode(QPainter::CompositionMode_SourceOver);if(!transparent){p.setPen(Qt::NoPen);p.setBrush(colors.color(6,palette(),transparent));p.drawRect(rect());}QColor fg=colors.color(0,palette(),transparent);auto line=[&](const QRect& r,QString t,int size,QColor color){auto f=font();f.setPixelSize(size);p.setFont(f);if(transparent){p.setPen(QColor(0,0,0,160));p.drawText(r.translated(1,2),Qt::AlignLeft|Qt::AlignVCenter,t);}p.setPen(color);p.drawText(r,Qt::AlignLeft|Qt::AlignVCenter,t);};int pad=19;line(QRect(pad,10,width()-2*pad,25),QLocale::system().language()==QLocale::Spanish?"Hoy":"Today",16,fg);line(QRect(pad,32,width()-2*pad,66),QLocale::system().toString(QTime::currentTime(),"HH:mm"),48,colors.color(1,palette(),transparent));line(QRect(pad,98,width()-2*pad,25),QLocale::system().toString(QDate::currentDate(),"dddd d MMMM"),15,colors.color(2,palette(),transparent));if(weather&&width()>350){int x=width()/2+20;p.setPen(colors.color(7,palette(),transparent));p.drawLine(x-10,22,x-10,120);line(QRect(x,35,width()-x-10,30),weatherText.isEmpty()?QStringLiteral("—"):weatherText,17,colors.color(3,palette(),transparent));line(QRect(x,69,width()-x-10,25),city,13,colors.color(3,palette(),transparent));}if(metrics){auto meter=[&](QString name,int val,int y,int colorIndex){line(QRect(pad,y,100,18),name+"  "+QString::number(val)+"%",13,fg);QRect r(pad+105,y+6,width()-pad*2-105,7);p.setPen(Qt::NoPen);p.setBrush(QColor(fg.red(),fg.green(),fg.blue(),40));p.drawRoundedRect(r,3,3);p.setBrush(colors.color(colorIndex,palette(),transparent));r.setWidth(r.width()*val/100);p.drawRoundedRect(r,3,3);};meter("CPU",cpu,148,4);meter("RAM",ram,175,5);}}
public:
 Desklet():QWidget(nullptr,Qt::Window|Qt::FramelessWindowHint|Qt::WindowDoesNotAcceptFocus){setWindowTitle("Luvarek Widgets");setAttribute(Qt::WA_X11NetWmWindowTypeDesktop);setAttribute(Qt::WA_ShowWithoutActivating);setAttribute(Qt::WA_TranslucentBackground);setAttribute(Qt::WA_TransparentForMouseEvents);minute.setSingleShot(true);connect(&minute,&QTimer::timeout,this,[this]{update();armClock();});connect(&sample,&QTimer::timeout,this,[this]{readMetrics();});connect(&weatherTimer,&QTimer::timeout,this,[this]{fetch();});connect(&compositorTimer,&QTimer::timeout,this,[this]{const bool next=wantsTransparency&&compositor();if(next!=transparent){transparent=next;update();}});QDir().mkpath(luvarek::configDir());watch.addPath(luvarek::configDir());connect(&watch,&QFileSystemWatcher::directoryChanged,this,[this]{reload();});connect(&watch,&QFileSystemWatcher::fileChanged,this,[this]{reload();});connect(QGuiApplication::primaryScreen(),&QScreen::geometryChanged,this,[this]{reload();});reload();QTimer::singleShot(1500,this,[this]{reload();});armClock();winId();QGuiApplication::sync();mark();show();QGuiApplication::sync();mark();}
};
}
int main(int argc,char** argv){QApplication app(argc,argv);luvarek::setupApplication();luvarek::installAppearance(app);Desklet widget;return app.exec();}
