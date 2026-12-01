// SPDX-License-Identifier: GPL-3.0-or-later
#include "catalog.hpp"
#include "popupfactory.hpp"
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
        popup.reset(createPopup(groups,t,themePath,xml));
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
        showPopup(popup.get(),mode,p,r.above);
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
