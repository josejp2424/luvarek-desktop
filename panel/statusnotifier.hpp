// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QWidget>
#include <QDBusContext>
#include <QDBusConnection>
#include <QHash>
#include <QStringList>
class QToolButton;
class QHBoxLayout;
class QTimer;
class StatusTray final : public QWidget, protected QDBusContext {
 Q_OBJECT
 Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
 Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ registeredItems)
 Q_PROPERTY(bool IsStatusNotifierHostRegistered READ hostRegistered)
 Q_PROPERTY(int ProtocolVersion READ protocolVersion)
public:
 explicit StatusTray(QWidget* parent=nullptr);
 ~StatusTray() override;
 void start();
 void setExtent(int size);
 void setVertical(bool on);
 QStringList registeredItems() const { return items.keys(); }
 bool hostRegistered() const {return watching;}
 int protocolVersion() const {return 0;}
public slots:
 void RegisterStatusNotifierItem(const QString& service);
 void RegisterStatusNotifierHost(const QString& service);
signals:
 void StatusNotifierItemRegistered(const QString& service);
 void StatusNotifierItemUnregistered(const QString& service);
 void StatusNotifierHostRegistered();
 void StatusNotifierHostUnregistered();
private:
 struct Item {QString service,path; QToolButton* button=nullptr;bool pending=false;QString menu;bool itemIsMenu=false;};
 QDBusConnection bus;
 QHash<QString,Item> items;
 QHBoxLayout* row;
 QTimer* timer;
 int extent=24;
 bool watching=false, vertical=false;
 void addItem(const QString& service,const QString& path);
 void removeItem(const QString& key);
 void refresh();
 void fetch(const QString& key);
 void call(const QString& key,const QString& method,int x,int y);
 // com.canonical.dbusmenu: the host draws the menu the application exports.
 void showMenu(const QString& key,const QPoint& position);
};
