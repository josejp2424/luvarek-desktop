// SPDX-License-Identifier: GPL-3.0-or-later
#include "statusnotifier.hpp"
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusError>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusArgument>
#include <QDBusVariant>
#include <QDBusObjectPath>
#include <QDateTime>
#include <QMenu>
#include <QToolButton>
#include <QToolTip>
#include <QEvent>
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
const QString menuInterface="com.canonical.dbusmenu";

// Qt shows tooltips only over the active window and the panel never takes focus,
// so the tray button shows its own after a short rest.
class HoverTip final : public QObject {
public:
 explicit HoverTip(QToolButton* b):QObject(b),button(b){
  rest.setSingleShot(true);rest.setInterval(500);
  connect(&rest,&QTimer::timeout,this,[this]{
   if(button->underMouse()&&!button->toolTip().isEmpty())
    QToolTip::showText(QCursor::pos(),button->toolTip(),button,button->rect());
  });
 }
 bool eventFilter(QObject*,QEvent* e) override{
  if(e->type()==QEvent::Enter)rest.start();
  else if(e->type()==QEvent::Leave||e->type()==QEvent::MouseButtonPress){rest.stop();QToolTip::hideText();}
  return e->type()==QEvent::ToolTip; // ours replaces Qt's
 }
private:
 QToolButton* button;QTimer rest;
};

// dbusmenu marks the mnemonic with "_" ("__" is a literal underscore); Qt uses "&".
QString menuLabel(QString text){
 text.replace('&',"&&");
 QString out;
 for(int i=0;i<text.size();++i){
  if(text[i]!='_'){out+=text[i];continue;}
  if(i+1<text.size()&&text[i+1]=='_'){out+='_';++i;}else out+='&';
 }
 return out;
}

// Reads one layout node, (ia{sv}av), and adds its children to the menu.
void fillMenu(QMenu* menu,const QDBusArgument& node,const QDBusConnection& bus,
              const QString& service,const QString& path,int depth){
 int id=0;QVariantMap properties;
 node.beginStructure();node>>id>>properties;node.beginArray();
 while(!node.atEnd()){
  QDBusVariant wrapped;node>>wrapped;
  const auto child=qvariant_cast<QDBusArgument>(wrapped.variant());
  // The child is read twice: once for its properties, then for its own children.
  const QDBusArgument peek=child;
  int childId=0;QVariantMap p;
  peek.beginStructure();peek>>childId>>p;
  peek.beginArray();const bool hasChildren=!peek.atEnd();
  while(!peek.atEnd()){QDBusVariant skip;peek>>skip;}
  peek.endArray();peek.endStructure();
  if(!p.value("visible",true).toBool())continue;
  if(p.value("type").toString()=="separator"){menu->addSeparator();continue;}
  const auto label=menuLabel(p.value("label").toString());
  auto icon=QIcon::fromTheme(p.value("icon-name").toString());
  if(icon.isNull()){QPixmap pixmap;if(pixmap.loadFromData(p.value("icon-data").toByteArray()))icon=QIcon(pixmap);}
  const bool enabled=p.value("enabled",true).toBool();
  if(depth<8&&(hasChildren||p.value("children-display").toString()=="submenu")){
   auto* sub=menu->addMenu(icon,label);sub->setEnabled(enabled);
   const QDBusArgument again=qvariant_cast<QDBusArgument>(wrapped.variant());
   fillMenu(sub,again,bus,service,path,depth+1);
   continue;
  }
  auto* action=menu->addAction(icon,label);action->setEnabled(enabled);
  if(!p.value("toggle-type").toString().isEmpty()){
   action->setCheckable(true);action->setChecked(p.value("toggle-state").toInt()==1);
  }
  QObject::connect(action,&QAction::triggered,menu,[bus,service,path,childId]{
   auto msg=QDBusMessage::createMethodCall(service,path,menuInterface,"Event");
   msg<<childId<<QString("clicked")<<QVariant::fromValue(QDBusVariant(0))
      <<uint(QDateTime::currentSecsSinceEpoch());
   QDBusConnection(bus).asyncCall(msg,1000);
  });
 }
 node.endArray();node.endStructure();
}
}
StatusTray::StatusTray(QWidget* parent):QWidget(parent),bus(QDBusConnection::sessionBus()),row(new QHBoxLayout(this)),timer(new QTimer(this)){row->setContentsMargins(0,0,0,0);row->setSpacing(6);hide();connect(timer,&QTimer::timeout,this,&StatusTray::refresh);}
StatusTray::~StatusTray(){if(watching){bus.unregisterObject("/StatusNotifierWatcher");bus.unregisterService(watcher);}}
void StatusTray::start(){if(!bus.isConnected()){qWarning()<<"Luvarek: D-Bus session unavailable";return;}if(!bus.registerService(watcher)){qWarning()<<"Luvarek: another StatusNotifierWatcher is active";return;}if(!bus.registerObject("/StatusNotifierWatcher",this,QDBusConnection::ExportAllSlots|QDBusConnection::ExportAllSignals|QDBusConnection::ExportAllProperties)){bus.unregisterService(watcher);return;}watching=true;emit StatusNotifierHostRegistered();timer->start(1800);}
void StatusTray::RegisterStatusNotifierHost(const QString& service){Q_UNUSED(service);if(watching)emit StatusNotifierHostRegistered();}
void StatusTray::RegisterStatusNotifierItem(const QString& arg){if(!watching||!calledFromDBus())return;QString service=arg,path="/StatusNotifierItem";if(arg.startsWith('/')){service=message().service();path=arg;}if(service.isEmpty()||service.contains('/'))return;addItem(service,path);}
void StatusTray::addItem(const QString& service,const QString& path){auto key=service+path;if(items.contains(key))return;auto* button=new QToolButton(this);button->setAutoRaise(true);button->setProperty("panelControl",true);button->setProperty("panelRole",QStringLiteral("tray"));button->setIconSize(QSize(extent,extent));button->setFixedSize(extent+4,extent+4);button->setFocusPolicy(Qt::NoFocus);button->installEventFilter(new HoverTip(button));button->setIcon(QIcon::fromTheme("application-x-executable"));button->setContextMenuPolicy(Qt::CustomContextMenu);row->addWidget(button,0,vertical?Qt::AlignHCenter:Qt::AlignVCenter);items.insert(key,{service,path,button,false});connect(button,&QToolButton::clicked,this,[this,key]{auto p=QCursor::pos();if(items.value(key).itemIsMenu)showMenu(key,p);else call(key,"Activate",p.x(),p.y());});connect(button,&QWidget::customContextMenuRequested,this,[this,key](const QPoint&){auto p=QCursor::pos();showMenu(key,p);});show();emit StatusNotifierItemRegistered(key);fetch(key);}
void StatusTray::removeItem(const QString& key){if(!items.contains(key))return;auto item=items.take(key);delete item.button;emit StatusNotifierItemUnregistered(key);if(items.isEmpty())hide();}
void StatusTray::call(const QString& key,const QString& method,int x,int y){if(!items.contains(key))return;auto i=items.value(key);auto msg=QDBusMessage::createMethodCall(i.service,i.path,itemInterface,method);msg<<x<<y;bus.asyncCall(msg,1000);}
// The ToolTip property is (icon name, icon pixmaps, title, text).
static QString toolTipText(const QVariant& value){
 if(value.metaType()!=QMetaType::fromType<QDBusArgument>())return {};
 const auto a=qvariant_cast<QDBusArgument>(value);
 QString iconName,title,text;
 a.beginStructure();a>>iconName;
 a.beginArray();while(!a.atEnd()){int w=0,h=0;QByteArray bytes;a.beginStructure();a>>w>>h>>bytes;a.endStructure();}a.endArray();
 a>>title>>text;a.endStructure();
 if(text.isEmpty())return title;
 return title.isEmpty()?text:title+"\n"+text;
}
void StatusTray::showMenu(const QString& key,const QPoint& position){
 if(!items.contains(key))return;
 const auto item=items.value(key);
 if(item.menu.isEmpty()||item.menu=="/NO_DBUSMENU"){call(key,"ContextMenu",position.x(),position.y());return;}
 // Lets the application update its menu first. The reply is not needed.
 auto about=QDBusMessage::createMethodCall(item.service,item.menu,menuInterface,"AboutToShow");
 about<<0;bus.asyncCall(about,1000);
 auto msg=QDBusMessage::createMethodCall(item.service,item.menu,menuInterface,"GetLayout");
 msg<<0<<-1<<QStringList();
 auto* watcher=new QDBusPendingCallWatcher(bus.asyncCall(msg,1500),this);
 connect(watcher,&QDBusPendingCallWatcher::finished,this,[this,key,position](QDBusPendingCallWatcher* w){
  const auto reply=w->reply();w->deleteLater();
  if(!items.contains(key))return;
  const auto item=items.value(key);
  if(reply.type()!=QDBusMessage::ReplyMessage||reply.arguments().size()<2){
   call(key,"ContextMenu",position.x(),position.y());return;
  }
  auto* menu=new QMenu(item.button);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  fillMenu(menu,qvariant_cast<QDBusArgument>(reply.arguments().at(1)),bus,item.service,item.menu,0);
  if(menu->isEmpty()){delete menu;return;}
  menu->popup(position);
 });
}
void StatusTray::refresh(){for(const auto& k:items.keys())fetch(k);}
void StatusTray::fetch(const QString& key){auto i=items.find(key);if(i==items.end()||i->pending)return;i->pending=true;auto msg=QDBusMessage::createMethodCall(i->service,i->path,"org.freedesktop.DBus.Properties","GetAll");msg<<itemInterface;auto* pending=new QDBusPendingCallWatcher(bus.asyncCall(msg,1300),this);connect(pending,&QDBusPendingCallWatcher::finished,this,[this,key](QDBusPendingCallWatcher* w){QDBusPendingReply<QVariantMap> reply=*w;w->deleteLater();auto i=items.find(key);if(i==items.end())return;i->pending=false;if(reply.isError()){if(reply.error().name()=="org.freedesktop.DBus.Error.ServiceUnknown"||reply.error().name()=="org.freedesktop.DBus.Error.NameHasNoOwner"||reply.error().name()=="org.freedesktop.DBus.Error.UnknownObject")removeItem(key);return;}auto props=reply.value();i->menu=qvariant_cast<QDBusObjectPath>(props.value("Menu")).path();i->itemIsMenu=props.value("ItemIsMenu").toBool();auto status=props.value("Status").toString();auto name=props.value(status=="NeedsAttention"?"AttentionIconName":"IconName").toString();auto icon=name.isEmpty()?QIcon():QIcon::fromTheme(name);if(icon.isNull())icon=pixmapIcon(props.value(status=="NeedsAttention"?"AttentionIconPixmap":"IconPixmap"));if(icon.isNull())icon=QIcon::fromTheme("application-x-executable");i->button->setIcon(icon);auto tip=toolTipText(props.value("ToolTip"));if(tip.isEmpty())tip=props.value("Title").toString();if(tip.isEmpty())tip=props.value("Id").toString();i->button->setToolTip(tip);i->button->setVisible(status!="Passive");});}

void StatusTray::setExtent(int size){extent=size;for(auto& item:items){item.button->setIconSize(QSize(size,size));item.button->setFixedSize(size+4,size+4);}}

void StatusTray::setVertical(bool on){vertical=on;row->setDirection(on?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight);for(int i=0;i<row->count();++i)row->itemAt(i)->setAlignment(on?Qt::AlignHCenter:Qt::AlignVCenter);}
