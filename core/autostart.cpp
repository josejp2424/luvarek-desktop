// SPDX-License-Identifier: GPL-3.0-or-later
// Behavior based on the freedesktop XDG Autostart specification and the supplied
// openbox-xdg-autostart reference (Dana Jansens, 2008, GPL-2.0-or-later).
#include "autostart.hpp"
#include <QDir>
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStandardPaths>
#include <QProcess>
#include <QRegularExpression>
namespace luvarek {
static QString unescape(QString s){QString out;for(qsizetype i=0;i<s.size();++i){auto c=s[i];if(c=='\\'&&i+1<s.size()){auto n=s[++i];if(n=='s')out+=' ';else if(n=='n')out+='\n';else if(n=='t')out+='\t';else if(n=='r')out+='\r';else if(n=='\\')out+='\\';else {out+='\\';out+=n;}}else out+=c;}return out;}
static QHash<QString,QString> read(const QString& path){QFile f(path);QHash<QString,QString> map;if(!f.open(QIODevice::ReadOnly|QIODevice::Text))return map;bool in=false;while(!f.atEnd()){auto line=QString::fromUtf8(f.readLine()).trimmed();if(line.startsWith('[')){in=line=="[Desktop Entry]";continue;}if(!in||line.startsWith('#'))continue;auto i=line.indexOf('=');if(i>0)map.insert(line.left(i),unescape(line.mid(i+1)));}return map;}
static bool yes(const QString& s){return s.compare("true",Qt::CaseInsensitive)==0;}
static QStringList splitExec(const QString& cmd,bool& ok){QStringList result;QString word;bool quote=false,have=false;ok=true;for(qsizetype i=0;i<cmd.size();++i){auto c=cmd[i];if(c=='"'){quote=!quote;have=true;continue;}if(c=='\\'&&i+1<cmd.size()){word+=cmd[++i];have=true;continue;}if(c.isSpace()&&!quote){if(have){result<<word;word.clear();have=false;}continue;}word+=c;have=true;}if(have)result<<word;ok=!quote;return result;}
QList<StartupEntry> startupEntries(){
 auto home=qEnvironmentVariable("XDG_CONFIG_HOME");if(!QDir::isAbsolutePath(home))home=QDir::homePath()+"/.config";
 auto dirs=qEnvironmentVariable("XDG_CONFIG_DIRS");if(dirs.isEmpty())dirs="/etc/xdg";
 QStringList roots{home};for(auto d:dirs.split(':',Qt::SkipEmptyParts))if(QDir::isAbsolutePath(d))roots<<d;
 auto desktops=qEnvironmentVariable("XDG_CURRENT_DESKTOP","Luvarek").split(':',Qt::SkipEmptyParts);
 QSettings appearance(home+"/luvarek/desktop.conf",QSettings::IniFormat);
 const bool manageXs=appearance.value("Appearance/SyncGtk",false).toBool()&&appearance.value("Appearance/XSettings",false).toBool()&&!QStandardPaths::findExecutable("xsettingsd").isEmpty();
 QSet<QString> seen;QList<StartupEntry> out;
 for(auto root:roots){QDir dir(root+"/autostart");for(auto file:dir.entryList({"*.desktop"},QDir::Files,QDir::Name)){
  if(seen.contains(file))continue;seen.insert(file);StartupEntry e;e.file=dir.absoluteFilePath(file);auto d=read(e.file);e.name=d.value("Name",file);e.working=d.value("Path");
  auto match=[&](const QString& s){for(auto n:s.split(';',Qt::SkipEmptyParts))if(desktops.contains(n))return true;return false;};
  if(d.value("Type")!="Application")e.reason="Not an application";
  else if(yes(d.value("Hidden")))e.reason="Hidden";
  else if(d.contains("X-GNOME-Autostart-enabled")&&!yes(d.value("X-GNOME-Autostart-enabled")))e.reason="Disabled";
  else if(!d.value("OnlyShowIn").isEmpty()&&!match(d.value("OnlyShowIn")))e.reason="OnlyShowIn";
  else if(match(d.value("NotShowIn")))e.reason="NotShowIn";
  else if(file=="picom.desktop" || d.value("Exec").contains(QRegularExpression(QStringLiteral("(?:^|[^A-Za-z0-9_.-])(?:picom|picom-start|picom\\.sh|fluxbox2-gtk-picom)(?:$|[^A-Za-z0-9_.-])"))))e.reason="Managed by desktop";
  else if(manageXs&&(file=="xsettingsd.desktop"||d.value("Exec").contains(QRegularExpression(QStringLiteral("(?:^|[/\\s])xsettingsd(?:$|\\s)")))))e.reason="Managed by desktop";
  else if(!d.value("TryExec").isEmpty()&&QStandardPaths::findExecutable(d.value("TryExec")).isEmpty())e.reason="TryExec missing";
  else if(!e.working.isEmpty()&&!QFileInfo(e.working).isDir())e.reason="Working directory missing";
  else {bool ok=false;auto parts=splitExec(d.value("Exec"),ok);if(!ok||parts.isEmpty())e.reason="Invalid or missing Exec";else{
   e.program=parts.takeFirst();auto base=QFileInfo(e.program).fileName();if(QStringList{"luvarek-session","startluvarek","luvarek-wm","luvarek-panel","luvarek-autostart","luvarek-polkit","luvarek-notifications","luvarek-widgets","luvarek-settingsd"}.contains(base)||(base=="rox-filer2-qt"&&parts.contains("--desktop")))e.reason="Managed by desktop";
   else if(QStandardPaths::findExecutable(e.program).isEmpty())e.reason="Executable missing";
   for(auto arg:parts){if(arg=="%i"){if(!d.value("Icon").isEmpty())e.args<<"--icon"<<d.value("Icon");continue;}QString expanded;bool valid=true;for(qsizetype i=0;i<arg.size();++i){auto c=arg[i];if(c!='%'){expanded+=c;continue;}if(++i>=arg.size()){valid=false;break;}auto code=arg[i];if(code=='%')expanded+='%';else if(code=='c')expanded+=e.name;else if(code=='k')expanded+=e.file;else if(QString("fFuUdDnNvm").contains(code)){}else {valid=false;break;}}if(!valid){e.reason="Unsupported Exec field code";break;}if(!expanded.isEmpty()||arg.isEmpty())e.args<<expanded;}
   if(yes(d.value("Terminal"))&&e.reason.isEmpty()){e.args.prepend(e.program);e.args.prepend("-e");e.program=QStandardPaths::findExecutable("x-terminal-emulator");if(e.program.isEmpty())e.reason="Terminal missing";}
  }}out<<e;
 }}return out;
}
}
