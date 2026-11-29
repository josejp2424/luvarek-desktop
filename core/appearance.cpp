// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.hpp"
#include "inheritedpalette.hpp"
#include "iconpaths.hpp"
#include "i18n.hpp"
#include "qtthemes.hpp"
#include "gtkintegration.hpp"
#include "colorschemes.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QApplication>
#include <QIcon>
#include <QFont>
#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QStyle>
#include <QPalette>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QLocale>
#include <QHash>
#include <QStringList>
#include <QCryptographicHash>
#include <QFileSystemWatcher>
#include <QPointer>
#include <QTimer>
#include <QWidget>
namespace luvarek {
static QString path(){return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)+"/luvarek/desktop.conf";}
QString appearance(){QSettings s(path(),QSettings::IniFormat);auto name=s.value("Appearance/Theme","steel-green").toString();
 if(name!="steel-green"&&name!="outline"&&name!="gtk3"&&!name.startsWith("external:"))name="outline";
 return name;}
void setAppearance(const QString& name){QDir().mkpath(QFileInfo(path()).absolutePath());QSettings s(path(),QSettings::IniFormat);s.setValue("Appearance/Theme",name);s.sync();}
QString appearanceText(int index){
 static const char* const texts[]={LTR_NOOP("Appearance"),LTR_NOOP("System theme"),LTR_NOOP("Log out and sign in again to apply the theme.")};
 return index>=0&&index<3?luvarek::ltr(texts[index]):QString();
}
// Both built-in palettes come from core/colorschemes.cpp, like the GTK3 themes.
QPalette steelPalette(){return paletteFor(*colorScheme("steel-green"));}
QPalette outlinePalette(){return paletteFor(*colorScheme("outline"));}
QPalette gtkPalette(){
 const auto pref=GtkPreferences::read();
 const auto o=QJsonDocument::fromJson(qgetenv("LUVAREK_GTK_PALETTE")).object();
 const bool dark=pref.theme.contains("dark",Qt::CaseInsensitive)||pref.theme.contains("night",Qt::CaseInsensitive)||pref.theme.contains("steel",Qt::CaseInsensitive);
 QPalette p=dark?outlinePalette():QPalette();
 auto set=[&](QPalette::ColorRole role,const char* name){QColor c(o.value(QLatin1String(name)).toString());if(c.isValid())p.setColor(role,c);};
 set(QPalette::Window,"theme_bg_color");set(QPalette::Button,"theme_bg_color");set(QPalette::WindowText,"theme_fg_color");set(QPalette::ButtonText,"theme_fg_color");set(QPalette::Base,"theme_base_color");set(QPalette::Text,"theme_text_color");set(QPalette::Highlight,"theme_selected_bg_color");set(QPalette::HighlightedText,"theme_selected_fg_color");set(QPalette::Mid,"borders");set(QPalette::Link,"link_color");
 p.setColor(QPalette::AlternateBase,p.color(QPalette::Base).lighter(p.color(QPalette::Base).lightness()<128?115:95));p.setColor(QPalette::ToolTipBase,p.color(QPalette::Window));p.setColor(QPalette::ToolTipText,p.color(QPalette::WindowText));
 for(auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText}){auto c=p.color(role);c.setAlpha(150);p.setColor(QPalette::Disabled,role,c);}
 return p;
}
void applyUserAppearance(){if(hasInheritedRootPalette())return;configureIconPaths();QSettings s(path(),QSettings::IniFormat);auto icon=GtkPreferences::read().icons;if(!icon.isEmpty())QIcon::setThemeName(icon);auto font=s.value("Appearance/Font").toString();QFont f;if(!font.isEmpty()&&f.fromString(font))QApplication::setFont(f);else {const auto pref=GtkPreferences::read();if(pref.sync||appearance()=="gtk3"){auto match=QRegularExpression("^(.+?)\\s+([0-9]+(?:\\.[0-9]+)?)$").match(pref.font);if(match.hasMatch()){auto family=match.captured(1);bool bold=family.endsWith(" Bold")||family.contains(" Bold ");bool italic=family.endsWith(" Italic");if(italic)family.chop(7);if(bold&&family.endsWith(" Bold"))family.chop(5);QFont g(family);g.setPointSizeF(match.captured(2).toDouble());g.setBold(bold);g.setItalic(italic);QApplication::setFont(g);}}}}
QPalette externalPalette(const QString& name){
 const auto obj=externalQtTheme(name).value("palette").toObject();QPalette p=steelPalette();if(obj.isEmpty())return p;
 auto set=[&](QPalette::ColorRole role,const char* key){const QColor c(obj.value(key).toString());if(c.isValid())p.setColor(role,c);};
 set(QPalette::Window,"Window");set(QPalette::WindowText,"WindowText");set(QPalette::Base,"Base");set(QPalette::AlternateBase,"AlternateBase");set(QPalette::Text,"Text");set(QPalette::Button,"Button");set(QPalette::ButtonText,"ButtonText");set(QPalette::Highlight,"Highlight");set(QPalette::HighlightedText,"HighlightedText");set(QPalette::ToolTipBase,"ToolTipBase");set(QPalette::ToolTipText,"ToolTipText");set(QPalette::Link,"Link");set(QPalette::LinkVisited,"LinkVisited");set(QPalette::BrightText,"BrightText");set(QPalette::Light,"Light");set(QPalette::Midlight,"Midlight");set(QPalette::Mid,"Mid");set(QPalette::Dark,"Dark");set(QPalette::Shadow,"Shadow");set(QPalette::PlaceholderText,"PlaceholderText");
#if QT_VERSION >= QT_VERSION_CHECK(6,6,0)
 p.setColor(QPalette::Accent,p.color(QPalette::Highlight));
#endif
 QColor disabled(obj.value("DisabledText").toString());if(!disabled.isValid())disabled=p.color(QPalette::WindowText).darker(150);
 for(auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText})p.setColor(QPalette::Disabled,role,disabled);
 p.setColor(QPalette::Disabled,QPalette::Highlight,p.color(QPalette::Mid));p.setColor(QPalette::Disabled,QPalette::HighlightedText,p.color(QPalette::WindowText));return p;
}
QPalette currentPalette(){QPalette inherited;if(inheritedRootPalette(inherited))return inherited;const auto name=appearance();if(const auto* scheme=colorScheme(name))return paletteFor(*scheme);if(name=="gtk3")return gtkPalette();if(name.startsWith("external:"))return externalPalette(name);return steelPalette();}
namespace {
// Watches desktop.conf (and the files a theme is made of) and re-applies the appearance.
// Files are written atomically (rename), which drops a file watch: directories are watched
// too, and every path is added again after each change.
class AppearanceFollower final : public QObject {
public:
 explicit AppearanceFollower(QObject* parent):QObject(parent){
  debounce.setSingleShot(true);debounce.setInterval(250);
  connect(&debounce,&QTimer::timeout,this,[this]{check();});
  auto kick=[this]{debounce.start();};
  connect(&watch,&QFileSystemWatcher::fileChanged,this,kick);connect(&watch,&QFileSystemWatcher::directoryChanged,this,kick);
  last=signature();rewatch();
 }
private:
 QFileSystemWatcher watch;QTimer debounce;QByteArray last;
 static QString config(){return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);}
 static QString themesDir(){return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)+"/luvarek/themes/qt";}
 QByteArray signature() const {
  // What the appearance depends on: theme key, its colours, icons and font.
  QSettings s(path(),QSettings::IniFormat);const auto name=appearance();
  QCryptographicHash h(QCryptographicHash::Sha1);
  h.addData(name.toUtf8());h.addData(QJsonDocument(externalQtTheme(name).value("palette").toObject()).toJson(QJsonDocument::Compact));
  h.addData(s.value("Appearance/IconTheme").toString().toUtf8());h.addData(s.value("Appearance/Font").toString().toUtf8());
  h.addData(GtkPreferences::read().icons.toUtf8());h.addData(GtkPreferences::read().font.toUtf8());return h.result();
 }
 void rewatch(){
  QStringList want{config()+"/luvarek",path(),config()+"/gtk-3.0/settings.ini"};
  if(QFileInfo(themesDir()).isDir())want<<themesDir();
  for(const auto& p:want)if(QFileInfo::exists(p)&&!watch.files().contains(p)&&!watch.directories().contains(p))watch.addPath(p);
 }
 void check(){
  rewatch();
  // A follower may already exist when ROX supplies its validated root snapshot.
  // Never let a config notification replace that snapshot.
  QPalette inherited;
  if(inheritedRootPalette(inherited)){
   if(qApp->palette()!=inherited)qApp->setPalette(inherited);
   return;
  }
  const auto now=signature();if(now==last)return;last=now;
  applyUserAppearance();
  qApp->setPalette(currentPalette());
  // Widgets that cache icons or colours repaint with the new ones.
  for(auto* w:QApplication::allWidgets())w->update();
 }
};
QPointer<AppearanceFollower> follower;
}
void followAppearance(){if(!qApp||follower||hasInheritedRootPalette())return;follower=new AppearanceFollower(qApp);}
void installAppearance(QApplication& app){QPalette inherited;if(inheritedRootPalette(inherited)){app.setPalette(inherited);return;}auto name=appearance();if(const auto* scheme=colorScheme(name)){app.setStyle("Fusion");app.setPalette(paletteFor(*scheme));}else if(name=="gtk3"){app.setStyle("Fusion");app.setPalette(gtkPalette());}else if(name.startsWith("external:")){app.setStyle("Fusion");app.setPalette(externalPalette(name));}applyUserAppearance();followAppearance();}
}
