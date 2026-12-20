// SPDX-License-Identifier: GPL-3.0-or-later
// Native Qt port of configuration behavior from Essora Appearance (see credits).
#include "gtkintegration.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QLibraryInfo>
#include <QPluginLoader>
#include <QJsonObject>
#include <QRegularExpression>
#include <QMap>
#include <QCoreApplication>
namespace luvarek {
namespace {
QString conf(){return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);}
QString readFile(const QString& path){QFile f(path);return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString{};}
QString quoted(QString s){s.replace('\\',"\\\\");s.replace('"',"\\\"");return QStringLiteral("\"")+s+QStringLiteral("\"");}
bool atomic(const QString& path,const QString& data,QString* error){
 if(QFileInfo(path).exists() && readFile(path)==data)return true;
 if(!QDir().mkpath(QFileInfo(path).absolutePath())){if(error)*error=path;return false;}
 QSaveFile f(path);auto bytes=data.toUtf8();if(!f.open(QIODevice::WriteOnly)||f.write(bytes)!=bytes.size()||!f.commit()){if(error)*error=path+": "+f.errorString();return false;}return true;
}
using Fields=QMap<QString,QString>;
// Update only managed entries in the specified section; retain comments and other sections.
QString ini(QString old,const QString& section,const Fields& fields){
 QStringList out;bool in=false,seen=false;auto pending=fields;
 auto flush=[&]{for(auto i=pending.cbegin();i!=pending.cend();++i)out<<i.key()+"="+i.value();pending.clear();};
 for(const auto& line:old.split('\n')){auto t=line.trimmed();if(t.startsWith('[')&&t.endsWith(']')){if(in)flush();in=t=="["+section+"]";seen|=in;out<<line;continue;}
  auto key=t.section('=',0,0).trimmed();if(in&&fields.contains(key)&&t.contains('=')){if(pending.contains(key)){out<<key+"="+pending.take(key);}continue;}out<<line;
 }
 if(in)flush();else if(!seen){out<<"["+section+"]";flush();}
 return out.join('\n').trimmed()+"\n";
}
QString lines(QString old,const Fields& fields,bool gtk2){
 QStringList out;auto pending=fields;
 for(const auto& line:old.split('\n')){const auto t=line.trimmed();auto key=gtk2?t.section('=',0,0).trimmed():t.section(QRegularExpression("\\s+"),0,0);if(fields.contains(key)){if(pending.contains(key))out<<key+(gtk2?" = ":" ")+pending.take(key);continue;}out<<line;}
 for(auto i=pending.cbegin();i!=pending.cend();++i)out<<i.key()+(gtk2?" = ":" ")+i.value();return out.join('\n').trimmed()+"\n";
}
QString safe(QString s){s.remove('\r');s.remove('\n');return s.trimmed();}
}
QStringList gtkThemePaths(){QStringList dirs{QDir::homePath()+"/.themes"};for(const auto& p:QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))dirs<<p+"/themes";dirs<<"/usr/share/themes"<<"/usr/local/share/themes";dirs.removeDuplicates();return dirs;}
QStringList installedGtkThemes(){QStringList out{"Adwaita","Adwaita-dark","HighContrast"};for(const auto& p:gtkThemePaths())for(const auto& n:QDir(p).entryList(QDir::Dirs|QDir::NoDotAndDotDot))if(QFileInfo::exists(p+'/'+n+"/gtk-3.0/gtk.css")||QFileInfo::exists(p+'/'+n+"/gtk-4.0/gtk.css")||QFileInfo::exists(p+'/'+n+"/gtk-2.0/gtkrc"))out<<n;out.removeDuplicates();out.sort(Qt::CaseInsensitive);return out;}
// Match Essora Appearance discovery, including custom XCURSOR_PATH roots.
QStringList cursorThemePaths(){
 QStringList dirs{QDir::homePath()+"/.icons"};
 for(const auto& root:QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))dirs<<root+"/icons";
 for(auto root:qEnvironmentVariable("XCURSOR_PATH").split(':',Qt::SkipEmptyParts)){if(root.startsWith("~/"))root=QDir::homePath()+root.mid(1);dirs<<root;}
 dirs<<"/usr/share/icons"<<"/usr/local/share/icons";dirs.removeDuplicates();return dirs;
}
QStringList installedCursorThemes(){
 QStringList out;for(const auto& root:cursorThemePaths())for(const auto& name:QDir(root).entryList(QDir::Dirs|QDir::NoDotAndDotDot))if(name!="default"&&QFileInfo(root+"/"+name+"/cursors").isDir())out<<name;
 out.removeDuplicates();out.sort(Qt::CaseInsensitive);return out;
}
static QString defaultCursorTheme(){
 for(const auto& root:cursorThemePaths()){QSettings index(root+"/default/index.theme",QSettings::IniFormat);const auto values=index.value("Icon Theme/Inherits").toStringList();for(const auto& value:values){auto name=value.section(QRegularExpression("[,;]"),0,0).trimmed();if(!name.isEmpty()&&name!="default")return name;}}
 return {};
}
GtkPreferences GtkPreferences::read(){
 QSettings old(conf()+"/gtk-3.0/settings.ini",QSettings::IniFormat),s(conf()+"/luvarek/desktop.conf",QSettings::IniFormat);GtkPreferences p;
 p.theme=s.value("Appearance/GtkTheme",old.value("Settings/gtk-theme-name","Adwaita")).toString();
 p.icons=s.value("Appearance/IconTheme",old.value("Settings/gtk-icon-theme-name")).toString();
 // Recover missing project themes without maintaining a list of retired names.
 if(p.icons.startsWith("Luvarek-")){
  QStringList roots{QDir::homePath()+"/.icons","/usr/local/share/icons","/usr/share/icons"};
  for(const auto& root:QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))roots<<root+"/icons";
  bool found=false;for(const auto& root:roots)if(QFileInfo(root+"/"+p.icons+"/index.theme").isFile()){found=true;break;}
  if(!found){p.icons="Neon-Luvarek";p.migrated=true;}
 }
 if(p.theme.startsWith("Luvarek-")&&!installedGtkThemes().contains(p.theme)){p.theme="Luvarek-Outline";p.migrated=true;}
 p.cursor=s.value("Appearance/CursorTheme",old.value("Settings/gtk-cursor-theme-name")).toString();
 // Use the bundled cursor for a fresh Luvarek profile; preserve existing selections.
 if(p.cursor.isEmpty()&&!s.contains("Appearance/CursorTheme")&&!s.contains("Appearance/Theme")&&!s.contains("Appearance/DefaultTheme")&&installedCursorThemes().contains("Luvarek-Essence-Forest"))p.cursor="Luvarek-Essence-Forest";
 if(!s.contains("Appearance/CursorTheme")&&p.cursor.isEmpty()){
  const auto x=readFile(conf()+"/xsettingsd/xsettingsd.conf");const auto match=QRegularExpression(QStringLiteral("(?m)^\\s*Gtk/CursorThemeName\\s+\"([^\"\\r\\n]+)\"\\s*$")).match(x);p.cursor=match.captured(1).trimmed();
  if(p.cursor.isEmpty())p.cursor=qEnvironmentVariable("XCURSOR_THEME");if(p.cursor.isEmpty())p.cursor=defaultCursorTheme();
 }
 p.font=old.value("Settings/gtk-font-name","Sans 10").toString();
 int cursorSize=s.value("Appearance/CursorSize",old.value("Settings/gtk-cursor-theme-size",0)).toInt();
 if(cursorSize<8||cursorSize>128){const auto x=readFile(conf()+"/xsettingsd/xsettingsd.conf");cursorSize=QRegularExpression(QStringLiteral("(?m)^\\s*Gtk/CursorThemeSize\\s+(\\d+)\\s*$")).match(x).captured(1).toInt();}
 if(cursorSize<8||cursorSize>128)cursorSize=qEnvironmentVariableIntValue("XCURSOR_SIZE");
 p.cursorSize=cursorSize>=8&&cursorSize<=128?cursorSize:24;
 p.animations=s.value("Appearance/GtkAnimations",old.value("Settings/gtk-enable-animations",true)).toBool();
 p.sync=s.value("Appearance/SyncGtk",false).toBool();p.xsettings=s.value("Appearance/XSettings",false).toBool();return p;
}
bool GtkPreferences::write(QString* error) const {
 if(!sync)return true;
 if(safe(theme).isEmpty()){if(error)*error="GTK theme name is empty";return false;}
 Fields f{{"gtk-theme-name",safe(theme)},{"gtk-cursor-theme-size",QString::number(cursorSize)},{"gtk-enable-animations",animations?"true":"false"}};
 if(!safe(icons).isEmpty())f["gtk-icon-theme-name"]=safe(icons);
 if(!safe(cursor).isEmpty())f["gtk-cursor-theme-name"]=safe(cursor);
 if(!safe(font).isEmpty())f["gtk-font-name"]=safe(font);
 for(const auto* version:{"gtk-3.0","gtk-4.0"}){auto path=conf()+"/"+version+"/settings.ini";if(!atomic(path,ini(readFile(path),"Settings",f),error))return false;}
 Fields rc;for(auto i=f.cbegin();i!=f.cend();++i)rc[i.key()]=i.key()=="gtk-cursor-theme-size"?i.value():i.key()=="gtk-enable-animations"?(animations?"1":"0"):quoted(i.value());
 auto path=QDir::homePath()+"/.gtkrc-2.0";if(!atomic(path,lines(readFile(path),rc,true),error))return false;
 if(!cursor.isEmpty()&&cursor!="default"){auto path=QDir::homePath()+"/.icons/default/index.theme";if(!atomic(path,ini(readFile(path),"Icon Theme",{{"Inherits",safe(cursor)}}),error))return false;}
 if(xsettings){Fields x{{"Net/ThemeName",quoted(safe(theme))},{"Gtk/CursorThemeSize",QString::number(cursorSize)},{"Gtk/EnableAnimations",animations?"1":"0"}};if(!icons.isEmpty())x["Net/IconThemeName"]=quoted(safe(icons));if(!cursor.isEmpty())x["Gtk/CursorThemeName"]=quoted(safe(cursor));if(!font.isEmpty())x["Gtk/FontName"]=quoted(safe(font));auto file=conf()+"/xsettingsd/xsettingsd.conf";if(!atomic(file,lines(readFile(file),x,false),error))return false;}
 return true;
}
bool gtkPlatformAvailable(){
 // QPA has private ABI: never borrow a plugin from a different Qt prefix.
 QDir d(QLibraryInfo::path(QLibraryInfo::PluginsPath)+"/platformthemes");
 for(const auto& name:d.entryList({"*gtk3*.so"},QDir::Files)){QPluginLoader loader(d.filePath(name));auto m=loader.metaData();int v=m.value("version").toInt();if((v>>8)==(QT_VERSION>>8))return true;}
 return false;
}
}
