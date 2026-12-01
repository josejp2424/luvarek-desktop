// SPDX-License-Identifier: GPL-3.0-or-later
#include "catalog.hpp"
#include "../core/i18n.hpp"
#include <QCoreApplication>
#include <QStandardPaths>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QJsonDocument>
#include <QJsonArray>
#include <QProcess>
#include <QLocale>
#include <QSet>
#include <QHash>
#include <QRegularExpression>
#include <algorithm>
namespace luvarek::menu {
QString resource(){auto p=qEnvironmentVariable("LUVAREK_MENU_DATA");return p.isEmpty()?QCoreApplication::applicationDirPath()+"/../share/luvarek/menu":p;}
QString config(){return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)+"/luvarek";}
QString cache(){return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)+"/luvarek";}
using Fields=QHash<QString,QString>;
static Fields fields(const QString& path){QFile f(path);Fields r;if(!f.open(QIODevice::ReadOnly))return r;QTextStream in(&f);bool group=false;while(!in.atEnd()){auto l=in.readLine().trimmed();if(l.startsWith('[')){group=l=="[Desktop Entry]";continue;}if(!group||l.startsWith('#'))continue;auto i=l.indexOf('=');if(i>0)r.insert(l.left(i),l.mid(i+1));}return r;}
static QString localized(const Fields& f,const QString& k){auto lang=QLocale::system().name();auto s=f.value(k+"["+lang+"]");if(s.isEmpty())s=f.value(k+"["+lang.section('_',0,0)+"]");return s.isEmpty()?f.value(k):s;}
static QStringList split(const QString& s){return s.split(';',Qt::SkipEmptyParts);}
static bool truth(const QString& s){return s.compare("true",Qt::CaseInsensitive)==0;}
static QStringList appDirs(){auto dirs=QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);dirs<<QDir::homePath()+"/.local/share/flatpak/exports/share"<<"/var/lib/flatpak/exports/share";dirs.removeDuplicates();return dirs;}
App readDesktopFile(const QString& path){auto f=fields(path);if(f.value("Type")!="Application"||truth(f.value("Hidden")))return {};return App{QFileInfo(path).fileName(),localized(f,"Name"),f.value("Icon"),f.value("Exec"),localized(f,"Comment"),path,f.value("Path"),split(f.value("Categories")),truth(f.value("Terminal"))};}
QList<App> scan(bool includeNonMenu){QList<App> out;QSet<QString> seen;auto desktop=qEnvironmentVariable("XDG_CURRENT_DESKTOP","Luvarek").split(':',Qt::SkipEmptyParts);for(const auto& root:appDirs()){QDir base(root+"/applications");QDirIterator it(base.path(),{"*.desktop"},QDir::Files,QDirIterator::Subdirectories);while(it.hasNext()){auto p=it.next();auto id=base.relativeFilePath(p);id.replace('/','-');if(seen.contains(id))continue;seen.insert(id);auto f=fields(p);if(f.value("Type")!="Application"||truth(f.value("Hidden"))||(!includeNonMenu&&truth(f.value("NoDisplay"))))continue;auto only=split(f.value("OnlyShowIn")),notIn=split(f.value("NotShowIn"));bool allowed=only.isEmpty(),blocked=false;for(const auto& d:desktop){allowed|=only.contains(d);blocked|=notIn.contains(d);}if(!includeNonMenu&&(!allowed||blocked))continue;auto tryExec=f.value("TryExec");if(!includeNonMenu&&!tryExec.isEmpty()&&QStandardPaths::findExecutable(tryExec).isEmpty())continue;App a{id,localized(f,"Name"),f.value("Icon"),f.value("Exec"),localized(f,"Comment"),p,f.value("Path"),split(f.value("Categories")),truth(f.value("Terminal"))};if(!a.name.isEmpty()&&!a.exec.isEmpty())out<<a;}}std::sort(out.begin(),out.end(),[](const App& a,const App& b){return QString::localeAwareCompare(a.name,b.name)<0;});return out;}
struct Node{QString tag,value;QList<Node> children;};
static Node node(QXmlStreamReader& x){Node n{x.name().toString(),{}, {}};while(!x.atEnd()){auto t=x.readNext();if(t==QXmlStreamReader::StartElement)n.children<<node(x);else if(t==QXmlStreamReader::Characters)n.value+=x.text().toString();else if(t==QXmlStreamReader::EndElement)break;}n.value=n.value.trimmed();return n;}
static bool matches(const Node& n,const App& a){if(n.tag=="Category")return a.categories.contains(n.value);if(n.tag=="Filename")return a.id==n.value;if(n.tag=="All")return true;if(n.tag=="And")return !n.children.isEmpty()&&std::all_of(n.children.begin(),n.children.end(),[&](const Node& c){return matches(c,a);});if(n.tag=="Not")return !std::any_of(n.children.begin(),n.children.end(),[&](const Node& c){return matches(c,a);});if(n.tag=="Or"||n.tag=="Include"||n.tag=="Exclude")return std::any_of(n.children.begin(),n.children.end(),[&](const Node& c){return matches(c,a);});return false;}
static QString child(const Node& n,const QString& k){for(const auto& c:n.children)if(c.tag==k)return c.value;return {};}
static bool has(const Node& n,const QString& k){for(const auto& c:n.children)if(c.tag==k)return true;return false;}
static void collect(const Node& n,QList<Node>& rules){for(const auto& c:n.children)if(c.tag=="Menu"){rules<<c;collect(c,rules);}}
QList<Group> generate(const QList<App>& apps,const QString& path){QFile f(path);QList<Node> rules;if(f.open(QIODevice::ReadOnly)){QXmlStreamReader x(&f);if(x.readNextStartElement()){auto root=node(x);if(!x.hasError())collect(root,rules);}}QList<Group> groups;QSet<QString> allocated;for(bool unallocated:{false,true})for(const auto& r:rules){if(has(r,"OnlyUnallocated")!=unallocated||has(r,"Deleted"))continue;auto id=child(r,"Name");auto dir=child(r,"Directory");auto d=fields(resource()+"/xdg/desktop-directories/"+dir);Group g{id,localized(d,"Name"),d.value("Icon"),{}};if(g.name.isEmpty())g.name=id;for(const auto& a:apps){if(unallocated&&allocated.contains(a.id))continue;bool inc=false,exc=false;for(const auto& c:r.children){if(c.tag=="Include")inc|=matches(c,a);if(c.tag=="Exclude")exc|=matches(c,a);}if(inc&&!exc){g.apps<<a;allocated.insert(a.id);}}if(!g.apps.isEmpty())groups<<g;}
// Preserve special export categories and retain unallocated applications.
for(const auto& id:QStringList{"AppImage","Wine","Flatpak","Other"}){Group g{id,id,"applications-other",{}};auto d=fields(resource()+"/xdg/desktop-directories/essora-"+id.toLower()+".directory");if(!localized(d,"Name").isEmpty())g.name=localized(d,"Name");if(!d.value("Icon").isEmpty())g.icon=d.value("Icon");for(const auto& a:apps){bool found=id=="Other"?!allocated.contains(a.id):id=="Flatpak"?a.path.contains("/flatpak/")||a.exec.contains("flatpak run"):id=="Wine"?a.categories.contains("Wine")||a.exec.contains("wine",Qt::CaseInsensitive):a.categories.contains("AppImage")||a.exec.contains(".appimage",Qt::CaseInsensitive);if(found){g.apps<<a;allocated.insert(a.id);}}if(!g.apps.isEmpty()){auto it=std::find_if(groups.begin(),groups.end(),[&](const Group& b){return b.id==id;});if(it==groups.end())groups<<g;else for(const auto& a:g.apps)if(std::none_of(it->apps.begin(),it->apps.end(),[&](const App& b){return b.id==a.id;}))it->apps<<a;}}return groups;}
QList<Group> readXml(const QString& path){QFile f(path);QList<Group> out;if(!f.open(QIODevice::ReadOnly))return out;QXmlStreamReader x(&f);while(!x.atEnd()){x.readNext();if(!x.isStartElement())continue;if(x.name()==QStringLiteral("Category")){auto p=x.attributes();Group g{p.value("id").toString(),p.value("label").toString(),p.value("icon").toString(),{}};if(g.id.isEmpty())g.id=g.name;while(x.readNextStartElement()){if(x.name()==QStringLiteral("App")){auto a=x.attributes();g.apps<<App{a.value("id").toString(),a.value("label").toString(),a.value("icon").toString(),a.value("exec").toString(),a.value("comment").toString(),a.value("desktop").toString(),a.value("path").toString(),{},a.value("terminal")==QStringLiteral("true")};}x.skipCurrentElement();}out<<g;}}return x.hasError()?QList<Group>{}:out;}
bool writeXml(const QString& path,const QList<Group>& groups){if(!QDir().mkpath(QFileInfo(path).absolutePath()))return false;QSaveFile f(path);if(!f.open(QIODevice::WriteOnly))return false;QXmlStreamWriter x(&f);x.setAutoFormatting(true);x.writeStartDocument();x.writeStartElement("EssoraMenu");for(const auto& g:groups){x.writeStartElement("Category");x.writeAttribute("id",g.id);x.writeAttribute("label",g.name);x.writeAttribute("icon",g.icon);for(const auto& a:g.apps){x.writeEmptyElement("App");x.writeAttribute("id",a.id);x.writeAttribute("label",a.name);x.writeAttribute("icon",a.icon);x.writeAttribute("exec",a.exec);x.writeAttribute("comment",a.comment);x.writeAttribute("desktop",a.path);x.writeAttribute("path",a.working);x.writeAttribute("terminal",a.terminal?"true":"false");}x.writeEndElement();}x.writeEndElement();x.writeEndDocument();return f.commit();}
static QJsonObject load(const QString& p){QFile f(p);return f.open(QIODevice::ReadOnly)?QJsonDocument::fromJson(f.readAll()).object():QJsonObject{};}
static QJsonObject merge(QJsonObject a,const QJsonObject& b){for(auto i=b.begin();i!=b.end();++i){auto v=i.value();a.insert(i.key(),v.isObject()&&a.value(i.key()).isObject()?QJsonValue(merge(a.value(i.key()).toObject(),v.toObject())):v);}return a;}
QJsonObject theme(const QString& p) {
    const auto base = load(resource() + "/defaults/pymenu.json");
    const auto u = load(config() + "/menu.json");
    auto preset = p.isEmpty() ? u.value("preset").toString("16-luvarek-outline.json") : p;
    if (!preset.contains('/')) {
        const auto bundled = resource() + "/presets/" + preset;
        // An explicit resource directory is authoritative for presets it contains.
        // This prevents source-tree tests from loading older installed presets.
        // Normal sessions retain XDG precedence and custom/global-theme support.
        if (!qEnvironmentVariableIsEmpty("LUVAREK_MENU_DATA") && QFileInfo(bundled).isFile()) {
            preset = bundled;
        } else {
            QString found;
            for (const auto& root : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) {
                const auto candidate = root + "/luvarek/menu/presets/" + preset;
                if (QFileInfo(candidate).isFile()) { found = candidate; break; }
            }
            preset = found.isEmpty() ? bundled : found;
        }
    }
    if (!QFileInfo(preset).isFile()) preset = resource() + "/presets/16-luvarek-outline.json";
    return p.isEmpty() ? merge(merge(base, load(preset)), u) : merge(merge(base, u), load(preset));
}
QIcon findIcon(const QString& n) {
    if(n.isEmpty()) return {};
    auto valid=[](const QIcon& i){return !i.isNull()&&!i.pixmap(32,32).isNull();};
    if(QFileInfo(n).isAbsolute()){QIcon i(n);return QFileInfo(n).isFile()&&valid(i)?i:QIcon();}
    if(n.contains('/'))return {};
    const auto file=QFileInfo(n).fileName();
    QStringList names{n};
    if(QStringList{"png","svg","svgz","xpm","ico"}.contains(QFileInfo(file).suffix().toLower()))names<<QFileInfo(file).completeBaseName();
    for(const auto& name:names) {
        if(name.isEmpty()||name.contains('/'))continue;
        auto i=QIcon::fromTheme(name);if(valid(i))return i;
    }
    QStringList dirs{resource()+"/icons","/usr/local/share/pixmaps","/usr/share/pixmaps"};
    for(const auto& root:appDirs())dirs<<root+"/pixmaps"<<root+"/icons";
    dirs.removeDuplicates();
    for(const auto& dir:dirs)for(const auto& ext:QStringList{"",".svg",".svgz",".png",".xpm",".jpg",".jpeg",".webp",".ico",".bmp"}) {
        const auto path=dir+"/"+file+ext;
        if(QFileInfo(path).isFile()){QIcon i(path);if(valid(i))return i;}
    }
    return {};
}
QIcon icon(const QString& n){auto i=findIcon(n);return i.isNull()?QIcon::fromTheme("application-x-executable"):i;}
QString normalize(QString s){s=s.normalized(QString::NormalizationForm_D).toCaseFolded();s.remove(QRegularExpression("\\p{M}+"));return s;}
bool launch(const App& a){auto parts=QProcess::splitCommand(a.exec);if(parts.isEmpty())return false;if(parts.first()=="gtk-launch"&&parts.size()>1){auto id=parts.at(1);if(!id.endsWith(".desktop"))id+=".desktop";for(const auto& b:scan())if(b.id==id&&b.exec!=a.exec)return launch(b);return false;}QStringList args;auto program=parts.takeFirst();for(auto p:parts){if(p=="%i"){if(!a.icon.isEmpty())args<<"--icon"<<a.icon;continue;}p.replace("%%",QString(QChar(0xE000)));p.replace("%c",a.name);p.replace("%k",a.path);p.remove(QRegularExpression("%[fFuUdDnNvm]"));p.replace(QChar(0xE000),'%');if(!p.isEmpty())args<<p;}if(a.terminal){auto terminal=QStandardPaths::findExecutable("x-terminal-emulator");if(terminal.isEmpty())return false;args.prepend(program);args.prepend("-e");program=terminal;}return QProcess::startDetached(program,args,a.working);}
QString tr(const QString& key){
 // dev36: the translations are in translations/luvarek_<lang>.ts.
 static const QStringList keys={"close","top","bottom","browser","terminal","apps","search","favorites","recommended","all","run","logout","menu","empty","error","desktop","refresh","settings","system"};
 static const char* const texts[]={LTR_NOOP("Close window"),LTR_NOOP("Top"),LTR_NOOP("Bottom"),LTR_NOOP("Web browser"),LTR_NOOP("Terminal"),LTR_NOOP("Applications"),LTR_NOOP("Search applications…"),LTR_NOOP("Favorites"),LTR_NOOP("Recommended"),LTR_NOOP("All"),LTR_NOOP("Run"),LTR_NOOP("Log out"),LTR_NOOP("Menu"),LTR_NOOP("No applications found"),LTR_NOOP("Unable to start application"),LTR_NOOP("Desktop"),LTR_NOOP("Refresh"),LTR_NOOP("Settings"),LTR_NOOP("System")};
 int i=keys.indexOf(key);return i<0?key:luvarek::ltr(texts[i]);
}
}
