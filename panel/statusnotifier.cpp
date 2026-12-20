// SPDX-License-Identifier: GPL-3.0-or-later
#include "statusnotifier.hpp"
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusError>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusArgument>
#include <QDBusVariant>
#include <QToolButton>
#include <QHBoxLayout>
#include <QTimer>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QCursor>
#include <QVariantMap>
#include <QtEndian>
#include <QDebug>
namespace {
const QString watcher="org.kde.StatusNotifierWatcher", itemInterface="org.kde.StatusNotifierItem";
QIcon pixmapIcon(const QVariant& v){QIcon icon;if(v.metaType()!=QMetaType::fromType<QDBusArgument>())return icon;const auto a=qvariant_cast<QDBusArgument>(v);a.beginArray();while(!a.atEnd()){int w=0,h=0;QByteArray bytes;a.beginStructure();a>>w>>h>>bytes;a.endStructure();if(w<=0||h<=0||w>512||h>512||bytes.size()!=qsizetype(w)*h*4)continue;QImage im(w,h,QImage::Format_ARGB32);for(int y=0;y<h;++y){auto* dst=reinterpret_cast<quint32*>(im.scanLine(y));for(int x=0;x<w;++x)dst[x]=qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData())+4*(y*w+x));}icon.addPixmap(QPixmap::fromImage(im));}a.endArray();return icon;}
}
StatusTray::StatusTray(QWidget* parent):QWidget(parent),bus(QDBusConnection::sessionBus()),row(new QHBoxLayout(this)),timer(new QTimer(this)){row->setContentsMargins(0,0,0,0);row->setSpacing(6);hide();connect(timer,&QTimer::timeout,this,&StatusTray::refresh);}
StatusTray::~StatusTray(){if(watching){bus.unregisterObject("/StatusNotifierWatcher");bus.unregisterService(watcher);}}
void StatusTray::start(){if(!bus.isConnected()){qWarning()<<"Luvarek: D-Bus session unavailable";return;}if(!bus.registerService(watcher)){qWarning()<<"Luvarek: another StatusNotifierWatcher is active";return;}if(!bus.registerObject("/StatusNotifierWatcher",this,QDBusConnection::ExportAllSlots|QDBusConnection::ExportAllSignals|QDBusConnection::ExportAllProperties)){bus.unregisterService(watcher);return;}watching=true;emit StatusNotifierHostRegistered();timer->start(1800);}
void StatusTray::RegisterStatusNotifierHost(const QString& service){Q_UNUSED(service);if(watching)emit StatusNotifierHostRegistered();}
void StatusTray::RegisterStatusNotifierItem(const QString& arg){if(!watching||!calledFromDBus())return;QString service=arg,path="/StatusNotifierItem";if(arg.startsWith('/')){service=message().service();path=arg;}if(service.isEmpty()||service.contains('/'))return;addItem(service,path);}
void StatusTray::addItem(const QString& service,const QString& path){auto key=service+path;if(items.contains(key))return;auto* button=new QToolButton(this);button->setAutoRaise(true);button->setProperty("panelControl",true);button->setProperty("panelRole",QStringLiteral("tray"));button->setIconSize(QSize(extent,extent));button->setFixedSize(extent+4,extent+4);button->setFocusPolicy(Qt::NoFocus);button->setIcon(QIcon::fromTheme("application-x-executable"));button->setContextMenuPolicy(Qt::CustomContextMenu);row->addWidget(button,0,vertical?Qt::AlignHCenter:Qt::AlignVCenter);items.insert(key,{service,path,button,false});connect(button,&QToolButton::clicked,this,[this,key]{auto p=QCursor::pos();call(key,"Activate",p.x(),p.y());});connect(button,&QWidget::customContextMenuRequested,this,[this,key](const QPoint&){auto p=QCursor::pos();call(key,"ContextMenu",p.x(),p.y());});show();emit StatusNotifierItemRegistered(key);fetch(key);}
void StatusTray::removeItem(const QString& key){if(!items.contains(key))return;auto item=items.take(key);delete item.button;emit StatusNotifierItemUnregistered(key);if(items.isEmpty())hide();}
void StatusTray::call(const QString& key,const QString& method,int x,int y){if(!items.contains(key))return;auto i=items.value(key);auto msg=QDBusMessage::createMethodCall(i.service,i.path,itemInterface,method);msg<<x<<y;bus.asyncCall(msg,1000);}
void StatusTray::refresh(){for(const auto& k:items.keys())fetch(k);}
void StatusTray::fetch(const QString& key){auto i=items.find(key);if(i==items.end()||i->pending)return;i->pending=true;auto msg=QDBusMessage::createMethodCall(i->service,i->path,"org.freedesktop.DBus.Properties","GetAll");msg<<itemInterface;auto* pending=new QDBusPendingCallWatcher(bus.asyncCall(msg,1300),this);connect(pending,&QDBusPendingCallWatcher::finished,this,[this,key](QDBusPendingCallWatcher* w){QDBusPendingReply<QVariantMap> reply=*w;w->deleteLater();auto i=items.find(key);if(i==items.end())return;i->pending=false;if(reply.isError()){if(reply.error().name()=="org.freedesktop.DBus.Error.ServiceUnknown"||reply.error().name()=="org.freedesktop.DBus.Error.NameHasNoOwner"||reply.error().name()=="org.freedesktop.DBus.Error.UnknownObject")removeItem(key);return;}auto props=reply.value();auto status=props.value("Status").toString();auto name=props.value(status=="NeedsAttention"?"AttentionIconName":"IconName").toString();auto icon=name.isEmpty()?QIcon():QIcon::fromTheme(name);if(icon.isNull())icon=pixmapIcon(props.value(status=="NeedsAttention"?"AttentionIconPixmap":"IconPixmap"));if(icon.isNull())icon=QIcon::fromTheme("application-x-executable");i->button->setIcon(icon);i->button->setToolTip(props.value("Title",props.value("Id")).toString());i->button->setVisible(status!="Passive");});}

void StatusTray::setExtent(int size){extent=size;for(auto& item:items){item.button->setIconSize(QSize(size,size));item.button->setFixedSize(size+4,size+4);}}

void StatusTray::setVertical(bool on){vertical=on;row->setDirection(on?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight);for(int i=0;i<row->count();++i)row->itemAt(i)->setAlignment(on?Qt::AlignHCenter:Qt::AlignVCenter);}
