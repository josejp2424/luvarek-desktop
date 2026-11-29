// SPDX-License-Identifier: GPL-3.0-or-later
#include "catalog.hpp"
#include "startpopup.hpp"
#include "compactpopup.hpp"
#include "core.hpp"
#include "panellaunchers.hpp"
#include "appearance.hpp"
#include <QApplication>
#include <QPalette>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QFileSystemWatcher>
#include <QDateTime>
#include <QJsonArray>
#include <QDirIterator>
#include <QJsonDocument>
#include <QPointer>
#include <memory>
#include <iostream>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLabel>
#include <QToolButton>
#include <QPushButton>
#include <QMenu>
#include <QScreen>
#include <QCursor>
#include <QProcess>
#include <QStandardPaths>
#include <QMessageBox>
#include <QJsonArray>
#include <QFileInfo>
#include <QColor>
#include <QPalette>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QScrollBar>
#include <utility>
#include <QTimer>
#include <QSet>
#include <QDir>
#include <algorithm>
using namespace luvarek::menu;
namespace {
QColor color(QString s){if(s.startsWith("rgba(")){auto v=s.mid(5,s.size()-6).split(',');if(v.size()==4){QColor c(v[0].toInt(),v[1].toInt(),v[2].toInt());c.setAlphaF(std::clamp(v[3].toDouble(),0.,1.));return c;}}return QColor(s);}
void applyColors(QWidget& w,const QJsonObject& t){auto c=t.value("colors").toObject();if(c.value("use_gtk_theme").toBool(true))return;auto p=w.palette();for(auto pair: {std::pair{QPalette::Window,"background"},std::pair{QPalette::Base,"categories_background"},std::pair{QPalette::WindowText,"text_normal"},std::pair{QPalette::Text,"text_normal"},std::pair{QPalette::Button,"button_normal_background"},std::pair{QPalette::ButtonText,"button_text"},std::pair{QPalette::Highlight,"selected_background"},std::pair{QPalette::HighlightedText,"selected_text"}}){auto v=color(c.value(pair.second).toString());if(v.isValid()){v.setAlpha(255);p.setColor(pair.first,v);}}w.setPalette(p);}
class Popup final: public QWidget{
 QLineEdit* search; QListWidget *categories,*apps,*recommended=nullptr; QLabel* heading; QList<Group> groups; QList<App> all,favs,shown,recs; QJsonObject cfg; QString mode; bool grid=false,windows=false;
 void activate(const App& a){if(!isVisible())return;if(launch(a))close();else QMessageBox::warning(this,"Luvarek",luvarek::menu::tr("error")+"\n"+a.name);}
 void fill(QListWidget* list,const QList<App>& items){list->clear();for(const auto& a:items){auto* item=new QListWidgetItem(icon(a.icon),a.name,list);item->setToolTip(a.comment);}}
 void refresh(){auto s=normalize(search->text().trimmed());shown.clear();int index=categories->currentRow();QList<App> source=!s.isEmpty()||index==0?all:index==1?favs:groups.value(index-2).apps;for(const auto& a:source)if(s.isEmpty()||normalize(a.name+" "+a.comment).contains(s))shown<<a;heading->setText(!s.isEmpty()?luvarek::menu::tr("apps"):categories->currentItem()?categories->currentItem()->text():luvarek::menu::tr("all"));fill(apps,shown);if(!shown.isEmpty())apps->setCurrentRow(0);}
 void action(const QString& executable){if(QProcess::startDetached(executable,{}))close();else QMessageBox::warning(this,"Luvarek",luvarek::menu::tr("error"));}
protected:
 bool eventFilter(QObject* o,QEvent* e) override {if(windows&&o==categories->viewport()&&e->type()==QEvent::Wheel){auto* wheel=static_cast<QWheelEvent*>(e);auto* scroll=categories->horizontalScrollBar();scroll->setValue(scroll->value()-wheel->angleDelta().y()/2-wheel->angleDelta().x()/2);return true;}return QWidget::eventFilter(o,e);}
 void keyPressEvent(QKeyEvent* e) override{if(e->key()==Qt::Key_Escape)close();else QWidget::keyPressEvent(e);}
public:
 Popup(QList<Group> g,QJsonObject t):QWidget(nullptr,Qt::Popup|Qt::FramelessWindowHint),groups(std::move(g)),cfg(std::move(t)){
  setAutoFillBackground(true);applyColors(*this,cfg);auto win=cfg.value("window").toObject();mode=cfg.value("layout").toObject().value("mode").toString("grid");windows=mode=="win11"||mode=="windows10"||mode=="win10"||mode=="windows";grid=windows||mode=="grid"||mode=="panorama";
  QSet<QString> ids;for(const auto& group:groups)for(const auto& a:group.apps){auto id=a.id.isEmpty()?a.exec:a.id;if(!ids.contains(id)){ids.insert(id);all<<a;}}std::sort(all.begin(),all.end(),[](const App& a,const App& b){return QString::localeAwareCompare(a.name,b.name)<0;});
  for(auto v:cfg.value("favorites").toArray()){auto f=v.toObject();auto exec=f.value("exec").toString(),n=f.value("name").toString();bool found=false;for(const auto& a:all)if(a.id==n+".desktop"||a.id==n||a.exec==exec){favs<<a;found=true;break;}if(!found&&!exec.isEmpty()&& !exec.startsWith("gtk-launch"))favs<<App{{},n,f.value("icon").toString(),exec,{},{},{},{},false};}
  for(const auto& a:all)if(a.categories.contains("Favorites")&&!std::any_of(favs.begin(),favs.end(),[&](const App& b){return b.exec==a.exec;}))favs<<a;
  if(favs.isEmpty())for(const auto& a:all){if(a.id.contains("firefox")||a.id.contains("rox-filer")||a.id.contains("terminal"))favs<<a;if(favs.size()>=6)break;}
  auto* outer=new QVBoxLayout(this);outer->setContentsMargins(12,12,12,10);outer->setSpacing(8);search=new QLineEdit;search->setPlaceholderText(luvarek::menu::tr("search"));search->setClearButtonEnabled(true);search->setMinimumHeight(34);if(win.value("search_bar_position").toString()!="bottom")outer->addWidget(search);
  if(!win.value("hide_header").toBool()){auto* brand=new QLabel("L U V A R E K");auto f=brand->font();f.setBold(true);brand->setFont(f);outer->addWidget(brand);}
  auto* body=new QHBoxLayout;categories=new QListWidget;categories->setSpacing(2);categories->setIconSize(QSize(20,20));categories->addItem(new QListWidgetItem(icon("view-app-grid"),luvarek::menu::tr("all")));categories->addItem(new QListWidgetItem(icon("starred"),luvarek::menu::tr("favorites")));for(const auto& g:groups)categories->addItem(new QListWidgetItem(icon(g.icon),g.name));
  if(windows){categories->setViewMode(QListView::IconMode);categories->setFlow(QListView::LeftToRight);categories->setWrapping(false);categories->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);categories->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);categories->setFixedHeight(66);categories->setGridSize(QSize(104,46));categories->viewport()->installEventFilter(this);outer->addWidget(categories);}else{categories->setMinimumWidth(132);categories->setMaximumWidth(mode=="compact"?145:190);body->addWidget(categories);}
  auto* column=new QVBoxLayout;heading=new QLabel;auto hf=heading->font();hf.setBold(true);heading->setFont(hf);column->addWidget(heading);apps=new QListWidget;apps->setSpacing(3);int is=std::clamp(win.value("icon_size").toInt(32),16,64);apps->setIconSize(QSize(is,is));apps->setUniformItemSizes(true);apps->setWordWrap(true);if(grid){apps->setViewMode(QListView::IconMode);apps->setResizeMode(QListView::Adjust);apps->setMovement(QListView::Static);apps->setGridSize(QSize(std::max(92,is+40),is+44));}column->addWidget(apps,1);body->addLayout(column,1);outer->addLayout(body,1);
  if(windows&&!win.value("hide_favorites").toBool()){auto* label=new QLabel(luvarek::menu::tr("recommended"));label->setFont(hf);outer->addWidget(label);recommended=new QListWidget;recommended->setViewMode(QListView::IconMode);recommended->setFlow(QListView::LeftToRight);recommended->setWrapping(false);recommended->setGridSize(QSize(126,45));recommended->setIconSize(QSize(23,23));recommended->setFixedHeight(60);for(const auto& token:QStringList{"firefox","terminal","rox-filer","settings"})for(const auto& a:all)if(a.id.contains(token,Qt::CaseInsensitive)){recs<<a;break;}fill(recommended,recs);outer->addWidget(recommended);connect(recommended,&QListWidget::itemClicked,this,[&](QListWidgetItem* i){activate(recs.at(recommended->row(i)));});}
  if(win.value("search_bar_position").toString()=="bottom")outer->addWidget(search);
  auto* footer=new QHBoxLayout;auto* run=new QPushButton(icon("system-run"),luvarek::menu::tr("run"));auto* logout=new QPushButton(icon("system-log-out"),luvarek::menu::tr("logout"));auto* refreshButton=new QPushButton(icon("view-refresh"),luvarek::menu::tr("refresh"));footer->addWidget(run);footer->addWidget(refreshButton);footer->addStretch();footer->addWidget(logout);outer->addLayout(footer);connect(run,&QPushButton::clicked,this,[&]{action(luvarek::sibling("luvarek-run"));});connect(logout,&QPushButton::clicked,this,[&]{action("luvarek-logout");});connect(refreshButton,&QPushButton::clicked,this,[&]{auto p=pos();QProcess::startDetached(luvarek::sibling("luvarek-menu"),{"--refresh","--at",QString::number(p.x()),QString::number(p.y())});close();});
  connect(categories,&QListWidget::currentRowChanged,this,[&]{refresh();});connect(search,&QLineEdit::textChanged,this,[&]{refresh();});connect(search,&QLineEdit::returnPressed,this,[&]{if(!shown.isEmpty())activate(shown.at(std::max(0,apps->currentRow())));});connect(apps,&QListWidget::itemClicked,this,[&](QListWidgetItem* i){activate(shown.at(apps->row(i)));});connect(apps,&QListWidget::itemActivated,this,[&](QListWidgetItem* i){if(isVisible())activate(shown.at(apps->row(i)));});apps->setContextMenuPolicy(Qt::CustomContextMenu);connect(apps,&QWidget::customContextMenuRequested,this,[this](const QPoint& pos){auto* item=apps->itemAt(pos);if(item)luvarek::panelLaunchers::appMenu(this,shown.at(apps->row(item)),apps->viewport()->mapToGlobal(pos));});if(recommended){recommended->setContextMenuPolicy(Qt::CustomContextMenu);connect(recommended,&QWidget::customContextMenuRequested,this,[this](const QPoint& pos){auto* item=recommended->itemAt(pos);if(item)luvarek::panelLaunchers::appMenu(this,recs.at(recommended->row(item)),recommended->viewport()->mapToGlobal(pos));});}categories->setCurrentRow(windows&&!favs.isEmpty()?1:0);resize(std::clamp(win.value("width").toInt(650),300,1500),std::clamp(win.value("height").toInt(550),250,1200));
 }
 void openAt(QPoint p,bool above){auto* screen=QGuiApplication::screenAt(p);if(!screen)screen=QGuiApplication::primaryScreen();auto r=screen->geometry();resize(std::min(width(),r.width()),std::min(height(),r.height()));if(above)p.ry()-=height();p.setX(std::clamp(p.x(),r.left(),std::max(r.left(),r.right()-width()+1)));p.setY(std::clamp(p.y(),r.top(),std::max(r.top(),r.bottom()-height()+1)));move(p);show();search->setFocus();}
};
}
namespace {
struct Request {
    QPoint anchor;
    bool above=false, hasAnchor=false, refresh=false, update=false;
    QString themePath, xml;
};
Request parse(const QStringList& args) {
    Request r;
    for(int i=1;i<args.size();++i) {
        if(args[i]=="--theme"&&i+1<args.size())r.themePath=args[++i];
        else if(args[i]=="--xml"&&i+1<args.size())r.xml=args[++i];
        else if(args[i]=="--refresh")r.refresh=true;
        else if(args[i]=="--update")r.update=true;
        else if((args[i]=="--at"||args[i]=="--above")&&i+2<args.size()) {
            r.above=args[i]=="--above";r.hasAnchor=true;
            int x=args[++i].toInt();int y=args[++i].toInt();r.anchor=QPoint(x,y);
        }
    }
    return r;
}
QString socketName(){return qEnvironmentVariable("LUVAREK_MENU_SOCKET");}
// dev26-fix2: touched by the APT hook (/etc/apt/apt.conf.d/99luvarek-menu) after every
// install or removal; every user's menu watches it and rebuilds without opening.
QString updateStamp(){auto p=qEnvironmentVariable("LUVAREK_MENU_STAMP");return p.isEmpty()?QStringLiteral("/var/lib/luvarek/menu-update"):p;}
// "luvarek-menu --update" outside a session (root from APT, a terminal without the
// session's environment): mark the stamp, which reaches every running menu.
int touchStamp(){
    QFile f(updateStamp());
    if(!f.open(QIODevice::WriteOnly|QIODevice::Truncate)){std::cerr<<"luvarek-menu: cannot write "<<updateStamp().toStdString()<<" (run it as root, or inside the Luvarek session)\n";return 1;}
    f.write(QByteArray::number(QDateTime::currentSecsSinceEpoch())+"\n");return 0;
}
// The ordinary invocation is a small QtCore client; it does not initialize the GUI or scan XDG.
int sendRequest(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    QLocalSocket socket;socket.connectToServer(socketName());
    if(socket.waitForConnected(120)) {
        auto data=QJsonDocument(QJsonArray::fromStringList(app.arguments())).toJson(QJsonDocument::Compact)+"\n";
        if(socket.write(data)==data.size() && (socket.bytesToWrite()==0||socket.waitForBytesWritten(150))) {
            // A successfully sent request must not start a second popup if the ACK is delayed.
            if(!socket.bytesAvailable())socket.waitForReadyRead(200);
            return 0;
        }
    }
    // Standalone fallback for an unavailable service; don't recursively invoke the client.
    auto args=app.arguments().mid(1);args.prepend("--standalone");
    return QProcess::startDetached(QCoreApplication::applicationFilePath(),args)?0:1;
}
class MenuHost final: public QObject {
    QFileSystemWatcher watcher;
    QTimer debounce;
    QList<Group> groups;
    std::unique_ptr<QWidget> popup;
    QString mode,themePath,xml,iconTheme;
    QStringList iconPaths;
    QPalette cachedPalette;
    bool dirty=true;
    void watchPaths() {
        QStringList roots=QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
        roots<<QDir::homePath()+"/.local/share/flatpak/exports/share"<<"/var/lib/flatpak/exports/share";
        QStringList paths;
        // Watch existing ancestors too: new user/Flatpak application directories may not exist yet.
        auto watchAncestor=[&](QString p){while(!QFileInfo::exists(p)){auto parent=QFileInfo(p).absolutePath();if(parent==p)return;p=parent;}paths<<p;};
        for(const auto& root:roots) {
            auto dir=root+"/applications";watchAncestor(dir);
            QDirIterator it(dir,QDir::Dirs|QDir::Files|QDir::NoDotAndDotDot,QDirIterator::Subdirectories);
            while(it.hasNext()){auto path=it.next();if(it.fileInfo().isDir()||path.endsWith(".desktop"))paths<<path;}
        }
        watchAncestor(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)+"/gtk-3.0/settings.ini");watchAncestor(config()+"/desktop.conf");watchAncestor(updateStamp());watchAncestor(config()+"/menu.json");watchAncestor(config());watchAncestor(resource()+"/xdg/menus/essora-applications.menu");
        watchAncestor(resource()+"/presets");watchAncestor(resource()+"/defaults/pymenu.json");
        paths.removeDuplicates();auto old=watcher.files()+watcher.directories();QStringList add,remove;
        for(const auto& p:paths)if(!old.contains(p))add<<p;
        for(const auto& p:old)if(!paths.contains(p))remove<<p;
        if(!remove.isEmpty())watcher.removePaths(remove);
        if(!add.isEmpty())watcher.addPaths(add);
    }
    void build(const Request& r) {
        popup.reset();themePath=r.themePath;xml=r.xml;
        groups=xml.isEmpty()?generate(scan(),resource()+"/xdg/menus/essora-applications.menu"):readXml(xml);
        if(xml.isEmpty())writeXml(cache()+"/essora-menu.xml",groups);
        auto t=theme(themePath);mode=t.value("layout").toObject().value("mode").toString();
        if(mode=="cascade"||mode=="jgmenu") {
            auto menu=std::make_unique<QMenu>();applyColors(*menu,t);
            for(const auto& g:groups){auto* sub=menu->addMenu(icon(g.icon),g.name);QHash<QAction*,App> entries;for(const auto& a:g.apps){auto* action=sub->addAction(icon(a.icon),a.name,[a]{if(!launch(a))QMessageBox::warning(nullptr,"Luvarek",luvarek::menu::tr("error"));});entries.insert(action,a);}sub->setContextMenuPolicy(Qt::CustomContextMenu);QObject::connect(sub,&QWidget::customContextMenuRequested,sub,[sub,entries](const QPoint& pos){auto* action=sub->actionAt(pos);if(entries.contains(action))luvarek::panelLaunchers::appMenu(sub,entries.value(action),sub->mapToGlobal(pos));});}
            menu->addSeparator();menu->addAction(luvarek::menu::tr("run"),[]{QProcess::startDetached(luvarek::sibling("luvarek-run"),{});});menu->addAction(luvarek::menu::tr("logout"),[]{QProcess::startDetached("luvarek-logout",{});});popup=std::move(menu);
        }else if(mode=="luvarek-outline") {
            QWidget sample;applyColors(sample,t);popup.reset(createCompactPopup(groups,t,sample.palette()));
        }else if(mode=="win11") {
            QWidget sample;applyColors(sample,t);popup.reset(createStartPopup(groups,t,sample.palette(),themePath,xml));
        }else popup=std::make_unique<Popup>(groups,t);
        iconTheme=QIcon::themeName();iconPaths=QIcon::themeSearchPaths();cachedPalette=qApp->palette();
        dirty=false;
    }
public:
    explicit MenuHost(bool resident) {
        if(!resident)return;
        debounce.setSingleShot(true);debounce.setInterval(650);
        auto change=[this](const QString&){dirty=true;debounce.start();};
        connect(&watcher,&QFileSystemWatcher::directoryChanged,this,change);
        connect(&watcher,&QFileSystemWatcher::fileChanged,this,change);
        connect(&debounce,&QTimer::timeout,this,[this]{watchPaths();if(!popup||!popup->isVisible())prepare();});
        watchPaths();prepare();
    }
    void prepare(){build(Request{});}
    // Rebuild now without showing anything; an open menu is rebuilt when next opened.
    void update(){watchPaths();if(popup&&popup->isVisible())dirty=true;else prepare();}
    bool visible()const{return popup&&popup->isVisible();}
    void showRequest(const Request& r,bool toggle=true) {
        if(popup&&popup->isVisible()){
            popup->hide();
            if(toggle&&!r.refresh&&r.themePath==themePath&&r.xml==xml)return;
        }
        if(!popup||dirty||r.refresh||r.themePath!=themePath||r.xml!=xml||iconTheme!=QIcon::themeName()||iconPaths!=QIcon::themeSearchPaths()||cachedPalette!=qApp->palette())build(r);
        QPoint p=r.hasAnchor?r.anchor:QCursor::pos();
        if(mode=="cascade"||mode=="jgmenu") {auto* m=static_cast<QMenu*>(popup.get());if(r.above)p.ry()-=m->sizeHint().height();m->popup(p);}
        else if(mode=="luvarek-outline")showCompactPopup(popup.get(),p,r.above);
        else if(mode=="win11")showStartPopup(popup.get(),p,r.above);
        else static_cast<Popup*>(popup.get())->openAt(p,r.above);
    }
};
}
int main(int argc,char** argv) {
    bool service=false,standalone=false,explicitSource=false;
    bool update=false;
    for(int i=1;i<argc;++i){QByteArray a(argv[i]);service|=a=="--service";standalone|=a=="--standalone";explicitSource|=a=="--theme"||a=="--xml";update|=a=="--update";}
    // --update never opens the menu: inside the session it asks the running menu to
    // rebuild; anywhere else (APT as root) it touches the stamp the menus watch.
    if(update&&!service){if(!socketName().isEmpty()){QCoreApplication app(argc,argv);QLocalSocket s;s.connectToServer(socketName());if(s.waitForConnected(200)){s.write(QJsonDocument(QJsonArray::fromStringList(app.arguments())).toJson(QJsonDocument::Compact)+"\n");s.waitForBytesWritten(200);s.waitForReadyRead(300);return 0;}}return touchStamp();}
    if(!service&&!standalone&&!explicitSource&&!socketName().isEmpty())return sendRequest(argc,argv);
    QApplication app(argc,argv);luvarek::setupApplication();luvarek::installAppearance(app);app.setQuitOnLastWindowClosed(false);
    if(!service){MenuHost host(false);host.showRequest(parse(app.arguments()),false);QTimer timer;QObject::connect(&timer,&QTimer::timeout,&app,[&]{if(!host.visible())app.quit();});timer.start(100);return app.exec();}
    if(socketName().isEmpty())return 1;
    QLocalServer server;server.setSocketOptions(QLocalServer::UserAccessOption);
    // Session provides a private temporary directory. A previous crashed child can leave a stale socket.
    QLocalSocket probe;probe.connectToServer(socketName());if(probe.waitForConnected(100))return 2;
    QLocalServer::removeServer(socketName());if(!server.listen(socketName()))return 1;
    MenuHost host(true);
    QObject::connect(&server,&QLocalServer::newConnection,&app,[&]{
        while(auto* socket=server.nextPendingConnection()){
            QObject::connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
            QTimer::singleShot(2000,socket,[socket]{socket->disconnectFromServer();});
            auto receive=[socket,&host]{
                if(socket->bytesAvailable()>65536){socket->abort();return;}if(!socket->canReadLine())return;
                auto doc=QJsonDocument::fromJson(socket->readLine());if(!doc.isArray()){socket->abort();return;}
                QStringList args;for(const auto& v:doc.array())args<<v.toString();
                socket->write("OK\n");socket->flush();socket->disconnectFromServer();const auto request=parse(args);if(request.update)host.update();else host.showRequest(request);
            };
            QObject::connect(socket,&QLocalSocket::readyRead,socket,receive);receive();
        }
    });
    std::cout<<"LUVAREK_MENU_READY"<<std::endl;return app.exec();
}
