// SPDX-License-Identifier: GPL-3.0-or-later
#include "iconshape.hpp"
#include "categorydock.hpp"
#include "dockvisual.hpp"
#include "magnifier.hpp"
#include "novaphysics.hpp"
#include <QResizeEvent>
#include <memory>
#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
#include <QRegion>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QPushButton>
#include <QScrollBar>
#include <QScreen>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QVariantAnimation>
#include <QStandardPaths>
#include <QSet>
#include <QProcess>
#include <QCursor>
#include <iostream>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDirIterator>
#include <QHash>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QWindow>
#include <QCloseEvent>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QEasingCurve>
#include <cmath>
namespace luvarek {
namespace {
// 0.1.6-dev8: grid names use two lines, so "LibreOffice Draw" and "LibreOffice Impress"
// no longer both read "LibreOffice…". Breaks at a space when possible; the rest is elided.
QString twoLineLabel(const QFontMetrics &fm,const QString &text,int width)
{
    if(width<=0||fm.horizontalAdvance(text)<=width)return text;
    int cut=0;
    for(int i=text.indexOf(' ');i>0;i=text.indexOf(' ',i+1)){
        if(fm.horizontalAdvance(text.left(i))>width)break;
        cut=i;
    }
    QString first,rest;
    if(cut>0){first=text.left(cut);rest=text.mid(cut+1).trimmed();}
    else{
        int n=text.size();
        while(n>1&&fm.horizontalAdvance(text.left(n))>width)--n;
        first=text.left(n);rest=text.mid(n);
    }
    return rest.isEmpty()?first:first+'\n'+fm.elidedText(rest,Qt::ElideRight,width);
}
void append(QList<menu::App> &list,const menu::App &a) {
    if(a.exec.isEmpty())return;
    for(const auto &b:list)if((!a.id.isEmpty()&&a.id==b.id)||a.exec==b.exec)return;
    list<<a;
}
QList<menu::Group> categories() {
    auto apps=menu::scan();auto source=menu::generate(apps,menu::resource()+"/xdg/menus/essora-applications.menu");
    menu::Group favorites{"Favorites",menu::tr("favorites"),"emblem-favorite",{}},desktop{"Desktop",menu::tr("desktop"),"preferences-desktop",{}},system{"System",menu::tr("system"),"applications-system",{}},all{"All",menu::tr("all"),"applications-other",{}};
    QList<menu::Group> extra;
    for(const auto &g:source){
        for(const auto &a:g.apps){append(all.apps,a);if(g.id=="Favorites")append(favorites.apps,a);else if(g.id=="DesktopSettings"||g.id=="Desktop")append(desktop.apps,a);else if(g.id=="System")append(system.apps,a);}
        if(!QStringList{"Favorites","DesktopSettings","Desktop","System","All"}.contains(g.id))extra<<g;
    }
    for(const auto &a:apps)append(all.apps,a);
    for(const auto &v:menu::theme().value("favorites").toArray()){
        auto f=v.toObject();auto exec=f.value("exec").toString(),name=f.value("name").toString();auto parts=QProcess::splitCommand(exec);
        QString id=parts.size()>1&&parts.first()=="gtk-launch"?parts.at(1):name;if(!id.endsWith(".desktop"))id+=".desktop";
        bool found=false;for(const auto &a:all.apps)if(a.id==id||a.exec==exec){append(favorites.apps,a);found=true;break;}
        if(!found&&!parts.isEmpty()&&parts.first()!="gtk-launch"&&!QStandardPaths::findExecutable(parts.first()).isEmpty()){menu::App a;a.name=name;a.exec=exec;a.icon=f.value("icon").toString();append(favorites.apps,a);}
    }
    for(const auto &p:PanelSettings::read().programs){menu::App a;a.name=p.name;a.exec=p.command;a.icon=p.icon;append(favorites.apps,a);}
    QList<menu::Group> result{favorites,desktop,system};result+=extra;result<<all;
    return result;
}
QFont labelFont(){QFont f=QApplication::font();f.setWeight(QFont::Medium);return f;}
QColor alpha(QColor c,int a){c.setAlpha(a);return c;}
// A category button in the dock. While the row is magnified the magnifier layer
// draws it, so it draws nothing (clicks still land here).
class DockButton final:public QToolButton {
public:
    using QToolButton::QToolButton;
protected:
    void paintEvent(QPaintEvent *e) override{if(dockvisual::Magnifier::magnified(this))return;QToolButton::paintEvent(e);}
};
// macOS Fan entry: the name in a pill on the left, the icon on the right.
class FanItem final:public QToolButton {
public:
    int iconBox=56,labelRoom=160;
    explicit FanItem(QWidget *parent):QToolButton(parent){setAttribute(Qt::WA_Hover);setAutoRaise(true);setCursor(Qt::PointingHandCursor);}
    QRectF iconRect() const{const double s=iconSize().width();return QRectF(width()-iconBox+(iconBox-s)/2,(height()-s)/2,s,s);}
    QRectF pillRect() const{const QFontMetricsF fm(labelFont());const double w=std::min<double>(labelRoom,std::ceil(fm.horizontalAdvance(text()))+24),h=fm.height()+8;return QRectF(width()-iconBox-4-w,(height()-h)/2,w,h);}
protected:
    bool hitButton(const QPoint &p) const override{return iconRect().contains(p)||pillRect().contains(p);}
    void paintEvent(QPaintEvent *) override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::SmoothPixmapTransform);
        const auto pal=QApplication::palette();const bool hot=underMouse();const QRectF pill=pillRect();
        p.setPen(QPen(alpha(pal.color(QPalette::WindowText),hot?0:42),1));p.setBrush(hot?pal.color(QPalette::Highlight):alpha(pal.color(QPalette::Window),236));
        p.drawRoundedRect(pill.adjusted(.5,.5,-.5,-.5),pill.height()/2,pill.height()/2);
        p.setFont(labelFont());p.setPen(pal.color(hot?QPalette::HighlightedText:QPalette::WindowText));
        p.drawText(pill.adjusted(8,0,-8,0),Qt::AlignCenter,QFontMetricsF(labelFont()).elidedText(text(),Qt::ElideRight,pill.width()-16));
        p.setOpacity(isDown()?.68:1.);icon().paint(&p,iconRect().toRect());
    }
};
// macOS List entry: small icon and name, the whole row highlights.
class ListItem final:public QToolButton {
public:
    explicit ListItem(QWidget *parent):QToolButton(parent){setAttribute(Qt::WA_Hover);setAutoRaise(true);setCursor(Qt::PointingHandCursor);}
protected:
    void paintEvent(QPaintEvent *) override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);const auto pal=QApplication::palette();const bool hot=underMouse();
        if(hot){p.setPen(Qt::NoPen);p.setBrush(pal.color(QPalette::Highlight));p.drawRoundedRect(QRectF(rect()).adjusted(2,1,-2,-1),6,6);}
        const int s=iconSize().width();p.setOpacity(isDown()?.68:1.);icon().paint(&p,QRect(10,(height()-s)/2,s,s));p.setOpacity(1);
        p.setPen(pal.color(hot?QPalette::HighlightedText:QPalette::WindowText));
        p.drawText(QRect(18+s,0,width()-28-s,height()),Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(text(),Qt::ElideRight,width()-28-s));
    }
};
// 0.1.6-dev14: application icons are looked up and shaped once per name, not on every
// popup. QIcon::fromTheme() returns a new icon each time, so the shape cache keyed by
// QIcon::cacheKey() never hit: with Marbles every popup re-rendered each icon at six sizes,
// and menu::icon() rendered each SVG once more to validate it. The cache is dropped when the
// icon theme, the shape, the highlight colour or the screen scale changes.
QHash<QString,QIcon> &appIconCache(){static QHash<QString,QIcon> cache;return cache;}
QString appIconState(const QString &shape,const QPalette &pal){
    return QIcon::themeName()+'|'+shape+'|'+pal.color(QPalette::Highlight).name()+'|'+QString::number(qApp->devicePixelRatio());
}
QIcon appIcon(const QString &name,const QString &shape,const QPalette &pal){
    static QString state;
    const QString now=appIconState(shape,pal);
    auto &cache=appIconCache();
    if(now!=state){state=now;cache.clear();}
    if(auto it=cache.constFind(name);it!=cache.constEnd())return *it;
    const QIcon base=menu::icon(name);
    QIcon result=base;
    if(shape!="native"){
        // Popups draw application icons at 48 px (22 px in the list).
        const double ratio=qApp->devicePixelRatio();QList<int> sizes{22,48};
        if(ratio>1.01)sizes<<qRound(22*ratio)<<qRound(48*ratio);
        result=shapedIcon(base,shape,pal,sizes);
    }else{
        (void)result.pixmap(48,48); // rendered now, kept by this icon's own cache
    }
    if(cache.size()>1500)cache.clear(); // a bound, far above any real menu
    cache.insert(name,result);
    return result;
}
// 0.1.6-dev13: "Search applications…" pill shown while the strip holds the keyboard.
class SearchHint final:public QWidget {
public:
    SearchHint():QWidget(nullptr,Qt::Tool|Qt::FramelessWindowHint|Qt::BypassWindowManagerHint|Qt::WindowTransparentForInput|Qt::WindowDoesNotAcceptFocus|Qt::NoDropShadowWindowHint){
        setObjectName("luvarekDockSearchHint");setWindowTitle("Luvarek Search Hint");
        setAttribute(Qt::WA_TranslucentBackground);setAttribute(Qt::WA_ShowWithoutActivating);setAttribute(Qt::WA_TransparentForMouseEvents);
        setFont(labelFont());text=menu::tr("search");
        const QFontMetrics fm(font());resize(fm.horizontalAdvance(text)+28,fm.height()+12);
    }
    QString text;
protected:
    void paintEvent(QPaintEvent *) override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setCompositionMode(QPainter::CompositionMode_Source);p.fillRect(rect(),Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);const auto pal=QApplication::palette();
        p.setPen(QPen(alpha(pal.color(QPalette::Highlight),200),1));p.setBrush(alpha(pal.color(QPalette::Window),232));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),height()/2.,height()/2.);
        p.setPen(pal.color(QPalette::WindowText));p.drawText(rect(),Qt::AlignCenter,text);
    }
};
class GroupPopup final:public QFrame {
    menu::Group group;DockSettings options;bool top,animated,glass,plate;QString kind;
    // 0.1.6-dev13: search mode (type-to-search results).
    bool searching=false,quiet=false;QString query;QList<menu::App> pool;int current=0;
    int page=0,perPage=8,cell=92,cols=5,rowHeight=30,listWidth=280,fanCurve=28,arrowX=-1;
    static constexpr int arrow=9,corner=14;
    int fanLabel=160,fanIcon=56;
    QWidget *canvas,*footer;QLabel *title=nullptr,*counter;QPushButton *prev,*next;QList<QToolButton*> items;
    QVariantAnimation appear;
    // 0.1.6-dev16: where each item ends its entrance (canvas coordinates). Clicks and the
    // window shape use these, not the position of an item still flying in.
    QList<QRect> targets;
    QString reason;
    // Automatic close: a moment after the pointer leaves the popup, its category and the
    // room between them; never during the entrance.
    QRect anchorArea;QTimer leaveTimer,pointerWatch;QElapsedTimer shown;
    static constexpr int entrance=450;
    int fanItemWidth() const{return fanLabel+4+fanIcon;}
    QPainterPath platePath() const{
        const QRectF body=QRectF(rect()).adjusted(.5,top?arrow+.5:.5,-.5,top?-.5:-arrow-.5);
        QPainterPath path;path.addRoundedRect(body,corner,corner);
        if(arrowX>=0){
            const double x=std::clamp<double>(arrowX,corner+arrow,width()-corner-arrow);QPolygonF tip;
            if(top)tip<<QPointF(x-arrow,body.top()+1)<<QPointF(x,body.top()-arrow+1)<<QPointF(x+arrow,body.top()+1);
            else tip<<QPointF(x-arrow,body.bottom()-1)<<QPointF(x,body.bottom()+arrow-1)<<QPointF(x+arrow,body.bottom()-1);
            QPainterPath t;t.addPolygon(tip);t.closeSubpath();path=path.united(t);
        }
        return path;
    }
    void shapeWindow(){
        if(glass){clearMask();return;}
        if(plate){setMask(QRegion(platePath().toFillPolygon().toPolygon()));return;}
        QRegion shape;
        for(int i=0;i<items.size();++i){
            auto *b=items.at(i);const QRect target=i<targets.size()?targets.at(i):b->geometry();
            const QPoint at=canvas->pos()+target.topLeft();
            if(auto *f=dynamic_cast<FanItem*>(b)){shape+=QRegion(f->pillRect().toAlignedRect().translated(at));shape+=QRegion(f->iconRect().toAlignedRect().translated(at));}
            else shape+=QRegion(target.translated(canvas->pos()));
        }
        if(footer->isVisibleTo(this))shape+=QRegion(footer->geometry());
        if(!shape.isEmpty())setMask(shape);
    }
    void enter(QToolButton *b,const QPoint &from,const QPoint &to,int duration){
        if(!animated||quiet){b->move(to);return;}
        b->move(from);auto *a=new QPropertyAnimation(b,"pos",b);a->setDuration(duration);a->setEasingCurve(QEasingCurve::OutCubic);a->setStartValue(from);a->setEndValue(to);a->start(QAbstractAnimation::DeleteWhenStopped);
    }
    void draw(){
        qDeleteAll(items);items.clear();targets.clear();
        const int start=page*perPage,n=std::max(0,std::min(perPage,int(group.apps.size())-start));
        const int w=canvas->width(),h=canvas->height();
        for(int i=0;i<n;++i){
            const auto app=group.apps.at(start+i);QToolButton *b=nullptr;QRect target;QPoint from;int duration=200;
            if(kind=="fan"){
                // A column rising from the dock icon and bending to the right, nearest first.
                auto *f=new FanItem(canvas);f->labelRoom=fanLabel;f->iconBox=fanIcon;f->setIconSize(QSize(48,48));b=f;
                const double t=n>1?double(i)/(n-1):0.;const int x=int(std::round(fanCurve*t*t));
                target=QRect(x,top?i*cell:h-(i+1)*cell,fanItemWidth(),cell);from=QPoint(0,top?0:h-cell);duration=190+14*i;
            }else if(kind=="grid"){
                b=new QToolButton(canvas);b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);b->setIconSize(QSize(48,48));b->setAutoRaise(true);b->setCursor(Qt::PointingHandCursor);
                const auto pal=QApplication::palette();const QColor hi=alpha(pal.color(QPalette::Highlight),110);
                if(searching&&start+i==current)b->setProperty("current",true);
                b->setStyleSheet(QString("QToolButton{background:transparent;border:0;border-radius:10px;padding:4px;color:%1;} QToolButton:hover,QToolButton[current=\"true\"]{background:rgba(%2,%3,%4,%5);}").arg(pal.color(QPalette::WindowText).name()).arg(hi.red()).arg(hi.green()).arg(hi.blue()).arg(hi.alpha()));
                target=QRect((i%cols)*cell,(i/cols)*cell,cell,cell);from=target.topLeft()+QPoint(0,top?-10:10);duration=170+22*(i/cols);
                b->setText(twoLineLabel(QFontMetrics(b->font()),app.name,cell-10));
            }else if(kind=="stack"){
                b=new ListItem(canvas);b->setIconSize(QSize(22,22));
                target=QRect(0,i*rowHeight,w,rowHeight);from=target.topLeft()+QPoint(0,top?-8:8);duration=150+8*i;
            }else{
                // Arc: Luvarek's own curved row of floating icons, unchanged.
                const int icon=std::clamp(cell-30,28,48);
                b=new QToolButton(canvas);b->setProperty("arcItem",true);b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);b->setIconSize(QSize(icon,icon));b->setAutoRaise(true);b->setCursor(Qt::PointingHandCursor);
                const double t=n==1?.5:double(i)/(n-1);const int span=std::min(w-cell,std::max(0,(n-1)*cell));const double x=w/2.+(t-.5)*span;
                const double lift=std::sin(t*3.141592653589793)*115;const int y=top?int(lift):h-cell-int(lift);
                target=QRect(int(x)-cell/2,std::clamp(y,0,std::max(0,h-cell)),cell,cell);from=QPoint(w/2-cell/2,top?0:h-cell);duration=210;
                b->setText(QFontMetrics(b->font()).elidedText(app.name,Qt::ElideMiddle,cell-8));
                if(glass){auto *shadow=new QGraphicsDropShadowEffect(b);shadow->setBlurRadius(8);shadow->setOffset(0,2);shadow->setColor(QColor(0,0,0,210));b->setGraphicsEffect(shadow);}
            }
            items<<b;b->setObjectName("dockApp_"+app.id);b->setIcon(appIcon(app.icon,options.iconShape,palette()));if(kind!="grid"&&kind!="arc")b->setText(app.name);b->setToolTip(app.name);
            targets<<target;
            b->resize(target.size());connect(b,&QToolButton::clicked,this,[this,app]{finish("launch");menu::launch(app);});b->show();enter(b,from,target.topLeft(),duration);
        }
        if(n==0){auto *b=new QToolButton(canvas);items<<b;b->setText(menu::tr("empty"));b->setEnabled(false);b->setGeometry(QRect(w/2-cell/2,h/2-cell/2,std::min(w,cell),std::min(h,cell)));targets<<b->geometry();b->show();}
        const int pages=std::max(1,(int(group.apps.size())+perPage-1)/perPage);counter->setText(QString("%1 / %2").arg(page+1).arg(pages));prev->setEnabled(page>0);next->setEnabled(page+1<pages);
        shapeWindow();
    }
public:
    GroupPopup(const menu::Group &g,const DockSettings &o,bool t,bool a,const QRect &area,QWidget *parent):QFrame(parent,Qt::Popup|Qt::FramelessWindowHint),group(g),options(o),top(t),animated(a),glass(dockvisual::composited()){
        kind=QStringList{"fan","grid","stack","arc"}.contains(o.layout)?o.layout:"fan";plate=kind=="grid"||kind=="stack";
        animated=animated&&glass;setAttribute(Qt::WA_DeleteOnClose);setFocusPolicy(Qt::StrongFocus);setObjectName("luvarekDockPopup");
        // True ARGB: no QFrame background; the plate is painted, the rest is see-through.
        if(glass)setAttribute(Qt::WA_TranslucentBackground);
        setAutoFillBackground(false);
        const auto pal=QApplication::palette();const QString text=pal.color(QPalette::WindowText).name();
        setStyleSheet(QString("QFrame#luvarekDockPopup{background:transparent;border:0;}"
            "QToolButton[arcItem=\"true\"]{background:%1;color:%2;border:0;border-radius:10px;padding:3px;} QToolButton[arcItem=\"true\"]:hover{background:%3;}"
            "QLabel#dockPopupTitle{color:%4;} QWidget#dockPageControls QLabel{color:%5;} QWidget#dockPageControls QPushButton{background:transparent;color:%5;border:0;padding:2px 10px;} QWidget#dockPageControls QPushButton:hover{background:rgba(127,127,127,60);border-radius:8px;}"
            "QWidget#dockPageControls[floating=\"true\"]{background:rgba(25,35,42,165);border-radius:10px;}")
            .arg(glass?"transparent":"palette(window)",glass?"white":text,glass?"rgba(30,45,52,100)":"palette(highlight)",text,plate||!glass?text:"white"));
        auto *layout=new QVBoxLayout(this);layout->setSpacing(4);
        if(plate)layout->setContentsMargins(10,(top?arrow:0)+8,10,(top?0:arrow)+10);else layout->setContentsMargins(4,4,4,4);
        if(plate){title=new QLabel(group.name,this);title->setObjectName("dockPopupTitle");title->setAlignment(Qt::AlignCenter);title->setFont(labelFont());layout->addWidget(title);}
        const int maxh=std::max(60,area.height()-170-(plate?60:0));int w=0,h=0;
        const int total=std::max(1,int(group.apps.size()));
        if(kind=="fan"){
            cell=56;perPage=std::clamp(maxh/cell,1,12);
            const QFontMetricsF fm(labelFont());double widest=60;for(const auto &app:group.apps)widest=std::max(widest,std::ceil(fm.horizontalAdvance(app.name))+24);
            fanLabel=int(std::min(220.,widest));const int needed=std::min(perPage,total);fanCurve=needed>1?28:0;w=fanItemWidth()+fanCurve;h=needed*cell;
        }else if(kind=="grid"){
            cell=92;const int maxCols=std::clamp((area.width()-80)/cell,1,5),rows=std::clamp(maxh/cell,1,4);perPage=maxCols*rows;
            const int needed=std::min(perPage,total);cols=std::min(maxCols,needed);w=cols*cell;h=((needed+cols-1)/cols)*cell;
        }else if(kind=="stack"){
            perPage=std::clamp(maxh/rowHeight,1,14);w=std::min(listWidth,area.width()-40);h=std::min(perPage,total)*rowHeight;
        }else{
            w=std::max(100,std::min(950,area.width()-24));cell=std::min(92,std::max(48,w/2));perPage=std::max(1,w/cell);h=std::min(maxh,cell+125);if(h<cell)cell=h;
            w=std::max(cell,std::min(w,std::min(perPage,total)*cell));
        }
        canvas=new QWidget(this);canvas->setAutoFillBackground(false);canvas->setFixedSize(w,h);layout->addWidget(canvas,0,Qt::AlignHCenter);
        footer=new QWidget(this);footer->setObjectName("dockPageControls");footer->setProperty("floating",!plate&&glass);auto *row=new QHBoxLayout(footer);row->setContentsMargins(5,1,5,1);
        prev=new QPushButton(QString::fromUtf8("‹"),footer);next=new QPushButton(QString::fromUtf8("›"),footer);counter=new QLabel(footer);row->addWidget(prev);row->addWidget(counter);row->addWidget(next);layout->addWidget(footer,0,Qt::AlignHCenter);footer->setVisible(group.apps.size()>perPage);
        connect(prev,&QPushButton::clicked,this,[this]{if(page>0){--page;draw();}});connect(next,&QPushButton::clicked,this,[this]{if((page+1)*perPage<group.apps.size()){++page;draw();}});
        if(plate)setMinimumWidth(std::max(w+20,title->sizeHint().width()+40));
        adjustSize();layout->activate();
        if(animated){
            setWindowOpacity(0.0);appear.setDuration(140);appear.setEasingCurve(QEasingCurve::OutCubic);appear.setStartValue(0.0);appear.setEndValue(1.0);
            connect(&appear,&QVariantAnimation::valueChanged,this,[this](const QVariant &v){setWindowOpacity(v.toDouble());});
        }
        leaveTimer.setSingleShot(true);leaveTimer.setInterval(options.popupDelay);
        connect(&leaveTimer,&QTimer::timeout,this,[this]{finish("auto");});
        pointerWatch.setInterval(60);
        connect(&pointerWatch,&QTimer::timeout,this,[this]{watchPointer();});
        draw();
    }
    // Closes the popup and says why (LUVAREK_PANEL_TRACE=1 prints it).
    void finish(const char *why){if(reason.isEmpty())reason=QString::fromLatin1(why);close();}
    // The category button on screen, for the automatic close.
    void setAnchorArea(const QRect &global){anchorArea=global;}
    void watchPointer(){
        if(options.popupClose!="auto"||!isVisible())return;
        const QRect safe=(geometry()|anchorArea).adjusted(-8,-8,8,8);
        if(safe.contains(QCursor::pos())){leaveTimer.stop();return;}
        if(shown.elapsed()>=entrance&&!leaveTimer.isActive())leaveTimer.start();
    }
    // Search mode: the popup was sized for every application of the pool; it keeps that
    // size while the results narrow down, so it does not jump at each key.
    void startSearch(const QList<menu::App> &apps,const QString &text){
        searching=true;pool=apps;query=text;
        // As many results per page as the canvas holds; the pager is always there so the
        // popup keeps its size while the results change.
        perPage=std::max(1,cols*std::max(1,canvas->height()/std::max(1,cell)));
        footer->setVisible(true);adjustSize();
        refilter();
    }
    void refilter(){
        group.apps=searchApps(pool,query);page=0;current=0;
        if(title){QFont f=labelFont();f.setBold(true);f.setPointSizeF(f.pointSizeF()+1);title->setFont(f);title->setText(query+QString::fromUtf8("\u258f"));}
        draw();quiet=true; // only the first results fly in
    }
    void moveCurrent(int delta){
        if(group.apps.isEmpty())return;
        current=std::clamp(current+delta,0,int(group.apps.size())-1);
        const int wanted=current/std::max(1,perPage);if(wanted!=page)page=wanted;
        draw();
    }
    // x inside the popup that sits over the dock icon.
    int anchorOffset() const{return kind=="fan"?canvas->x()+fanLabel+4+fanIcon/2:width()/2;}
    void setAnchor(int globalX){arrowX=globalX-x();shapeWindow();update();}
protected:
    void showEvent(QShowEvent *e) override{QFrame::showEvent(e);if(glass)dockvisual::markBare(this);if(animated)appear.start();shown.start();if(options.popupClose=="auto")pointerWatch.start();}
    void closeEvent(QCloseEvent *e) override{
        static const bool trace=qEnvironmentVariableIsSet("LUVAREK_PANEL_TRACE");
        if(trace)std::cout<<"LUVAREK_DOCK_POPUP_CLOSE reason="<<(reason.isEmpty()?QStringLiteral("qt"):reason).toStdString()<<" after="<<shown.elapsed()<<std::endl;
        pointerWatch.stop();leaveTimer.stop();QFrame::closeEvent(e);
    }
    void paintEvent(QPaintEvent *) override{
        if(!plate)return;
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);const auto pal=QApplication::palette();
        p.setPen(QPen(alpha(pal.color(QPalette::WindowText),glass?50:90),1));p.setBrush(alpha(pal.color(QPalette::Window),glass?226:255));p.drawPath(platePath());
    }
    void keyPressEvent(QKeyEvent *e) override{
        if(e->key()==Qt::Key_Escape){finish("escape");return;}
        if(!searching){QFrame::keyPressEvent(e);return;}
        switch(e->key()){
        case Qt::Key_Backspace: query.chop(1);if(query.isEmpty())finish("search-empty");else refilter();return;
        case Qt::Key_Return: case Qt::Key_Enter: if(current>=0&&current<group.apps.size()){const auto app=group.apps.at(current);finish("launch");menu::launch(app);}return;
        case Qt::Key_Left: moveCurrent(-1);return;
        case Qt::Key_Right: moveCurrent(1);return;
        case Qt::Key_Up: moveCurrent(-cols);return;
        case Qt::Key_Down: moveCurrent(cols);return;
        case Qt::Key_PageUp: moveCurrent(-perPage);return;
        case Qt::Key_PageDown: moveCurrent(perPage);return;
        default: break;
        }
        const QString text=e->text();
        if(!(e->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))&&!text.isEmpty()&&text.at(0).isPrint()){query+=text;refilter();return;}
        QFrame::keyPressEvent(e);
    }
    // A press that no item took. 0.1.6-dev16: where an application is arriving (it may
    // still be flying in) it launches that application; anywhere else inside the popup,
    // gaps between items included, it is ignored; only outside the popup it closes.
    void mousePressEvent(QMouseEvent *e) override{
        const QPoint at=e->position().toPoint();
        if(e->button()==Qt::LeftButton)
            for(int i=0;i<items.size()&&i<targets.size();++i){
                auto *b=items.at(i);if(!b->isEnabled())continue;
                const QPoint origin=canvas->pos()+targets.at(i).topLeft();
                // A fan entry is its name pill and its icon, as for a resting click.
                const bool hit=dynamic_cast<FanItem*>(b)
                    ?(static_cast<FanItem*>(b)->pillRect().adjusted(-4,-4,4,4).translated(origin).contains(at)||static_cast<FanItem*>(b)->iconRect().adjusted(-4,-4,4,4).translated(origin).contains(at))
                    :targets.at(i).translated(canvas->pos()).contains(at);
                if(hit){e->accept();b->click();return;}
            }
        if(rect().contains(at)){e->accept();return;}
        finish("outside");
    }
    void wheelEvent(QWheelEvent *e) override{const int delta=e->angleDelta().y();if(delta>0&&page>0){--page;current=page*perPage;draw();}else if(delta<0&&(page+1)*perPage<group.apps.size()){++page;current=page*perPage;draw();}e->accept();}
};
// Overflow is separate from GroupPopup: it presents categories, not their apps.
// Keep the panel strut and tray unchanged; the extra rows float over the desktop.
class OverflowItem final : public QToolButton {
public:
    using QToolButton::QToolButton;
    double angle=0;
    void paintEvent(QPaintEvent *event) override {
        if(!property("nova").toBool()){QToolButton::paintEvent(event);return;}
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::SmoothPixmapTransform);
        if(underMouse()){p.setPen(Qt::NoPen);p.setBrush(alpha(palette().color(QPalette::Highlight),110));p.drawEllipse(rect().adjusted(1,1,-1,-1));}
        const int n=iconSize().width();p.translate(width()/2.,height()/2.);p.rotate(angle);
        icon().paint(&p,QRect(-n/2,-n/2,n,n));
    }
};
class OverflowPopup final : public QWidget {
public:
    OverflowPopup(const QList<menu::Group> &g, const DockSettings &o, int extent,
                  const QRect &area, bool top, bool animate, QWidget *parent,
                  std::function<void(QString)> selected)
        : QWidget(parent,Qt::Popup|Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint),
          groups(g),options(o),choose(std::move(selected)),glass(dockvisual::composited()),
          nova(o.overflow=="nova"&&animate&&glass) {
        setObjectName("luvarekDockOverflow");setAttribute(Qt::WA_DeleteOnClose);
        if(glass)setAttribute(Qt::WA_TranslucentBackground);
        setAutoFillBackground(false);setFocusPolicy(Qt::StrongFocus);
        cell=std::clamp(extent+14,42,82);
        cols=std::max(1,std::min(12,(area.width()-24)/cell));
        rows=std::max(1,std::min(nova?5:2,(area.height()-100)/cell));
        capacity=cols*rows;
        const int needed=std::min(capacity,std::max(1,int(groups.size())));
        cols=std::min(cols,needed);capacity=cols*rows;
        const int usedRows=std::max(1,(needed+cols-1)/cols);
        // Leave room above the final pile so icons can fall into the tray.
        const int canvasHeight=nova?std::max(cell*usedRows,std::min(area.height()-80,cell*(usedRows+3))):usedRows*cell;
        const bool paged=groups.size()>capacity;
        setFixedSize(cols*cell+12,canvasHeight+12+(paged?30:0));
        canvas=new QWidget(this);canvas->setGeometry(6,6,cols*cell,canvasHeight);
        if(paged){
            footer=new QWidget(this);footer->setGeometry(6,canvasHeight+6,width()-12,28);
            auto *l=new QHBoxLayout(footer);l->setContentsMargins(0,0,0,0);
            prev=new QToolButton(footer);prev->setText(QString::fromUtf8("◀"));prev->setToolTip(ltr("Previous categories"));
            next=new QToolButton(footer);next->setText(QString::fromUtf8("▶"));next->setToolTip(ltr("Next categories"));
            count=new QLabel(footer);count->setAlignment(Qt::AlignCenter);l->addWidget(prev);l->addWidget(count,1);l->addWidget(next);
            connect(prev,&QToolButton::clicked,this,[this]{if(page>0){--page;draw();}});
            connect(next,&QToolButton::clicked,this,[this]{if((page+1)*capacity<groups.size()){++page;draw();}});
        }
        // For a top dock, Expand opens downwards. Nova always uses real downward gravity.
        atTop=top;timer.setInterval(16);connect(&timer,&QTimer::timeout,this,[this]{tick();});draw();
    }
protected:
    void showEvent(QShowEvent *e) override {QWidget::showEvent(e);if(glass)dockvisual::markBare(this);}
    void hideEvent(QHideEvent *e) override {timer.stop();QWidget::hideEvent(e);}
    void keyPressEvent(QKeyEvent *e) override {if(e->key()==Qt::Key_Escape){close();return;}QWidget::keyPressEvent(e);}
    void mousePressEvent(QMouseEvent *e) override {e->accept();close();}
    void wheelEvent(QWheelEvent *e) override {
        const int delta=e->angleDelta().y();if(delta>0&&page>0){--page;draw();}else if(delta<0&&(page+1)*capacity<groups.size()){++page;draw();}e->accept();
    }
    void paintEvent(QPaintEvent *) override {
        if(!glass)return;
        // No rectangular backdrop. Only the optional Nova tray and page controls.
        if(nova){QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(alpha(palette().color(QPalette::WindowText),65),1));p.setBrush(alpha(palette().color(QPalette::Window),95));
            p.drawRoundedRect(QRectF(canvas->geometry()).adjusted(.5,canvas->height()-cell-.5,-.5,-.5),12,12);}
    }
private:
    QList<menu::Group> groups;DockSettings options;std::function<void(QString)> choose;
    bool glass,nova,atTop=false;int cell=54,cols=1,rows=2,capacity=2,page=0;
    QWidget *canvas=nullptr,*footer=nullptr;QLabel *count=nullptr;QToolButton *prev=nullptr,*next=nullptr;
    QList<OverflowItem*> items;QTimer timer;std::unique_ptr<dockvisual::NovaPhysics> physics;
    void draw(){
        timer.stop();physics.reset();qDeleteAll(items);items.clear();
        const int n=std::min(capacity,int(groups.size())-page*capacity);
        QRegion region;
        for(int i=0;i<n;++i){
            const auto &g=groups.at(page*capacity+i);auto *b=new OverflowItem(canvas);items<<b;
            b->setObjectName("dockOverflow_"+g.id);b->setProperty("nova",nova);b->setIcon(shapedIcon(menu::icon(g.icon),options.iconShape,palette()));b->setText(g.name);b->setToolTip(g.name);b->setCursor(Qt::PointingHandCursor);b->setAutoRaise(true);
            b->setIconSize(QSize(cell-20,cell-20));b->setToolButtonStyle(Qt::ToolButtonIconOnly);
            b->setStyleSheet("QToolButton{border:0;background:transparent;border-radius:10px;} QToolButton:hover{background:rgba(125,145,155,70);}");
            const int row=i/cols, inRow=std::min(cols,n-row*cols);const int x=(canvas->width()-inRow*cell)/2+(i%cols)*cell;
            const int y=atTop?row*cell:canvas->height()-(row+1)*cell;
            b->setGeometry(x+3,y+3,cell-6,cell-6);b->show();
            connect(b,&QToolButton::clicked,this,[this,id=g.id]{timer.stop();choose(id);});
            region+=QRegion(b->geometry().translated(canvas->pos()));
        }
        if(footer){const int pages=(int(groups.size())+capacity-1)/capacity;count->setText(QString("%1 / %2").arg(page+1).arg(pages));prev->setEnabled(page>0);next->setEnabled(page+1<pages);region+=QRegion(footer->geometry());}
        if(!glass&&!region.isEmpty())setMask(region);
        if(nova&&n){physics=std::make_unique<dockvisual::NovaPhysics>(n,canvas->width(),canvas->height(),cell*.48);tick();timer.start();}
    }
    void tick(){
        if(!physics)return;const bool running=physics->step();
        for(int i=0;i<items.size();++i){auto *b=items.at(i);const auto &body=physics->bodies[std::size_t(i)];b->angle=body.angle;b->move(int(body.x-b->width()/2.),int(body.y-b->height()/2.));b->update();}
        if(!running)timer.stop();
    }
};
}
CategoryDock::CategoryDock(QWidget *parent):QScrollArea(parent){
    setFrameShape(QFrame::NoFrame);setWidgetResizable(false);setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);setStyleSheet("QScrollArea{background:transparent;border:0;} QWidget#dockStrip{background:transparent;}");
    strip=new QWidget;strip->setObjectName("dockStrip");row=new QGridLayout(strip);row->setContentsMargins(2,0,2,0);row->setSpacing(3);setWidget(strip);viewport()->setAutoFillBackground(false);strip->setAutoFillBackground(false);debounce.setSingleShot(true);debounce.setInterval(400);
    own=new dockvisual::Magnifier(this);
    warmTimer.setSingleShot(true);connect(&warmTimer,&QTimer::timeout,this,[this]{warmIcons();});
    // 0.1.6-dev13: type-to-search. The strip takes the keyboard only after the pointer has
    // rested on it, and gives it back as soon as the pointer leaves.
    hoverDelay.setSingleShot(true);hoverDelay.setInterval(350);connect(&hoverDelay,&QTimer::timeout,this,[this]{takeKeys();});
    hoverWatch.setInterval(120);connect(&hoverWatch,&QTimer::timeout,this,[this]{if(!pointerInside()&&!(keyGrab&&popup&&popup->property("search").toBool()))endHover();});
    viewport()->installEventFilter(this);strip->installEventFilter(this);
    scrollAnimation=new QPropertyAnimation(horizontalScrollBar(),"value",this);
    scrollAnimation->setDuration(220);scrollAnimation->setEasingCurve(QEasingCurve::OutCubic);
    auto control=[this](const QString &name,const QString &symbol){auto *b=new QToolButton(this);b->setObjectName(name);b->setText(symbol);b->setAutoRaise(true);b->setFocusPolicy(Qt::NoFocus);b->setCursor(Qt::PointingHandCursor);b->setStyleSheet("QToolButton{background:transparent;border:0;border-radius:7px;} QToolButton:hover{background:rgba(140,160,180,55);}");b->hide();return b;};
    back=control("dockOverflowBack",QString::fromUtf8("◀"));forward=control("dockOverflowForward",QString::fromUtf8("▶"));more=control("dockOverflowMore",QString::fromUtf8("▲"));
    back->setToolTip(ltr("Previous categories"));forward->setToolTip(ltr("Next categories"));
    connect(back,&QToolButton::clicked,this,[this]{scrollBy(-std::max(extent,(vertical()?viewport()->height():viewport()->width())-extent));});
    connect(forward,&QToolButton::clicked,this,[this]{scrollBy(std::max(extent,(vertical()?viewport()->height():viewport()->width())-extent));});
    connect(more,&QToolButton::clicked,this,[this]{openOverflow();});
    auto syncArrows=[this]{auto *bar=vertical()?verticalScrollBar():horizontalScrollBar();back->setEnabled(bar->value()>bar->minimum());forward->setEnabled(bar->value()<bar->maximum());};
    connect(horizontalScrollBar(),&QScrollBar::valueChanged,this,[this,syncArrows]{own->reset();if(shared)shared->reset();syncArrows();});
    connect(horizontalScrollBar(),&QScrollBar::rangeChanged,this,[syncArrows](int,int){syncArrows();});
    connect(verticalScrollBar(),&QScrollBar::valueChanged,this,[this,syncArrows]{own->reset();if(shared)shared->reset();syncArrows();});
    connect(verticalScrollBar(),&QScrollBar::rangeChanged,this,[syncArrows](int,int){syncArrows();});
    connect(&watcher,&QFileSystemWatcher::directoryChanged,this,[this]{debounce.start();});connect(&watcher,&QFileSystemWatcher::fileChanged,this,[this]{debounce.start();});connect(&debounce,&QTimer::timeout,this,[this]{watch();const auto now=appsSignature();if(now==signature)return;if(isVisible()&&!popup&&!overflowPopup)reload();else{stale=true;signature=now;}}); // 0.1.6-dev14: a change while hidden is not lost; 0.1.6-dev16: nor one while a popup is open
}
CategoryDock::~CategoryDock(){releaseKeys();delete searchHint;if(overflowPopup)overflowPopup->close();if(popup)popup->close();own->reset();if(shared)shared->reset();}
QList<menu::App> searchApps(const QList<menu::App> &apps,const QString &query){
    const QString q=menu::normalize(query).simplified();
    if(q.isEmpty())return {};
    const QStringList words=q.split(' ',Qt::SkipEmptyParts);
    static const QRegularExpression separators(QStringLiteral("[^\\p{L}\\p{N}]+"));
    struct Hit{int rank;QString name;menu::App app;};
    QList<Hit> hits;
    for(const auto &a:apps){
        const QString name=menu::normalize(a.name);
        const QString command=QFileInfo(QProcess::splitCommand(a.exec).value(0)).fileName();
        const QString hay=name+' '+menu::normalize(a.comment)+' '+menu::normalize(a.id)+' '+menu::normalize(command);
        if(!std::all_of(words.cbegin(),words.cend(),[&](const QString &w){return hay.contains(w);}))continue;
        // 0: the name starts with the query; 1: every word starts a word of the name
        // ("libre i" → LibreOffice Impress); 2: the name contains the first word; 3: other fields.
        const QStringList parts=name.split(separators,Qt::SkipEmptyParts);
        auto startsWord=[&](const QString &w){return std::any_of(parts.cbegin(),parts.cend(),[&](const QString &p){return p.startsWith(w);});};
        int rank=3;
        if(name.startsWith(q))rank=0;
        else if(std::all_of(words.cbegin(),words.cend(),startsWord))rank=1;
        else if(name.contains(words.first()))rank=2;
        hits<<Hit{rank,name,a};
    }
    std::stable_sort(hits.begin(),hits.end(),[](const Hit &x,const Hit &y){return x.rank!=y.rank?x.rank<y.rank:x.name<y.name;});
    QList<menu::App> out;for(const auto &h:hits)out<<h.app;
    return out;
}
bool CategoryDock::pointerInside() const{return isVisible()&&QRect(mapToGlobal(QPoint(0,0)),size()).contains(QCursor::pos());}
void CategoryDock::beginHover(){
    if(!options.typeToSearch||!isVisible())return;
    if(!hoverWatch.isActive())hoverWatch.start();
    if(!keyGrab&&!keySuppressed&&!hoverDelay.isActive())hoverDelay.start();
}
void CategoryDock::endHover(){hoverDelay.stop();hoverWatch.stop();keySuppressed=false;releaseKeys();}
// The X keyboard grab is taken on the dock window (QWindow level) and the strip gets the
// focus inside it: its keys reach the strip, and while the search popup is open Qt hands
// them to the popup. Qt popups do not reliably grab the keyboard themselves here.
void CategoryDock::takeKeys(){
    if(keyGrab||!options.typeToSearch||!pointerInside()||popup||overflowPopup||QApplication::activePopupWidget()||QGuiApplication::mouseButtons()!=Qt::NoButton)return;
    // Only when the X server grants the grab (another program may hold the keyboard).
    auto *handle=window()->windowHandle();
    if(!handle||!handle->setKeyboardGrabEnabled(true))return;
    setFocusPolicy(Qt::StrongFocus);setFocus(Qt::OtherFocusReason);
    keyGrab=true;showHint();
}
void CategoryDock::releaseKeys(){
    if(keyGrab)if(auto *handle=window()->windowHandle())handle->setKeyboardGrabEnabled(false);
    if(keyGrab&&hasFocus())clearFocus();
    keyGrab=false;if(searchHint)searchHint->hide();
}
void CategoryDock::showHint(){
    if(!searchHint){
        auto *hint=new SearchHint;const QSize size=hint->size();
        // Marked before it is ever mapped: no compositor shadow, as for the magnifier layer.
        hint->setGeometry(-64,-64,1,1);hint->winId();dockvisual::markBare(hint);hint->resize(size);searchHint=hint;
    }
    const QRect r(mapToGlobal(QPoint(0,0)),size());
    // Above the magnified icons and their floating name.
    const int lift=magnifies()?int(std::ceil(extent*options.zoom/100.0))+QFontMetrics(font()).height()+26:6;
    searchHint->move(r.center().x()-searchHint->width()/2,top?r.bottom()+lift:r.top()-lift-searchHint->height());
    searchHint->show();searchHint->raise();
}
bool CategoryDock::eventFilter(QObject *watched,QEvent *event){
    if(event->type()==QEvent::Enter||event->type()==QEvent::MouseMove)beginHover();
    return QScrollArea::eventFilter(watched,event);
}
void CategoryDock::keyPressEvent(QKeyEvent *e){
    if(!keyGrab){QScrollArea::keyPressEvent(e);return;}
    if(popup){QCoreApplication::sendEvent(popup,e);return;} // results open: they take the typing
    switch(e->key()){
    // Typing modifiers keep the keyboard (Shift for capitals, AltGr for symbols).
    case Qt::Key_Shift: case Qt::Key_CapsLock: case Qt::Key_AltGr: case Qt::Key_Mode_switch: e->accept();return;
    default: break;
    }
    const QString text=e->text();
    const bool shortcut=e->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier);
    if(!shortcut&&!text.isEmpty()&&text.at(0).isPrint()&&!text.at(0).isSpace()){openSearch(text);e->accept();return;}
    // Escape, Ctrl/Alt/Super or any key that does not type: the keyboard goes back at once
    // (shortcuts such as Super+L or Alt+Tab work) until the pointer leaves and comes back.
    keySuppressed=true;releaseKeys();e->accept();
}
void CategoryDock::hideEvent(QHideEvent *e){endHover();QScrollArea::hideEvent(e);}
void CategoryDock::showEvent(QShowEvent *e){QScrollArea::showEvent(e);if(stale)QTimer::singleShot(0,this,[this]{if(stale&&isVisible())reload();});if(!warmQueue.isEmpty()&&!warmTimer.isActive())warmTimer.start(40);}
void CategoryDock::warmIcons(){
    if(warmQueue.isEmpty()||!isVisible())return;if(popup){warmTimer.start(800);return;} // never while the user is in a popup
    QElapsedTimer spent;spent.start();
    while(!warmQueue.isEmpty()&&spent.elapsed()<12)appIcon(warmQueue.takeFirst(),options.iconShape,palette());
    if(!warmQueue.isEmpty())warmTimer.start(40);
}
void CategoryDock::openSearch(const QString &text){
    hoverDelay.stop();if(searchHint)searchHint->hide();
    if(popup)closePopup("search");
    own->reset();if(shared)shared->reset();
    if(stale)reload();
    QList<menu::App> pool;for(const auto &g:std::as_const(groups))if(g.id=="All"){pool=g.apps;break;}
    auto *screen=this->screen();if(!screen)return;const QRect area=screen->geometry();
    DockSettings o=options;o.layout="grid"; // results are a grid whatever the category layout
    // Built for two rows of results (the pager shows the rest), then filled by startSearch.
    auto *p=new GroupPopup(menu::Group{"Search",text,"edit-find",pool.mid(0,10)},o,top,animated,area,this);popup=p;p->setProperty("search",true);
    p->startSearch(pool,text);
    const QPoint point=mapToGlobal(QPoint(width()/2,top?height():0));
    const int x=std::clamp(point.x()-p->anchorOffset(),area.left(),std::max(area.left(),area.right()-p->width()+1));
    const int y=std::clamp(top?point.y()+4:point.y()-p->height()-4,area.top(),std::max(area.top(),area.bottom()-p->height()+1));
    p->move(vertical()?popupPosition(QRect(mapToGlobal(QPoint()),size()),p->size(),area,p->anchorOffset()):QPoint(x,y));p->setAnchor(vertical()?p->geometry().center().x():point.x());p->setAnchorArea(QRect(mapToGlobal(QPoint(0,0)),size()));p->show();p->raise();p->setFocus();
    connect(p,&QObject::destroyed,this,[this]{afterPopup();});
}
// After any popup of the strip: no keyboard again until the pointer leaves and comes back,
// so typing into a program just launched from the dock never lands in a new search.
// (Closing a Qt popup also ends every keyboard grab of this process.)
void CategoryDock::closePopup(const char *why){
    if(auto *p=dynamic_cast<GroupPopup*>(popup.data()))p->finish(why);else if(popup)popup->close();
}
void CategoryDock::afterPopup(){
    // 0.1.6-dev16: a change that arrived while the popup was open is applied now.
    if(stale)QTimer::singleShot(0,this,[this]{if(stale&&isVisible()&&!popup&&!overflowPopup)reload();});
    releaseKeys();
    if(!pointerInside()){endHover();return;}
    keySuppressed=true;if(!hoverWatch.isActive())hoverWatch.start();
}
QList<QToolButton*> CategoryDock::buttons() const{
    QList<QToolButton*> list;for(int i=0;i<row->count();++i)if(auto *b=qobject_cast<QToolButton*>(row->itemAt(i)->widget()))list<<b;return list;
}
bool CategoryDock::magnifies() const{return animated&&options.zoom>100&&!vertical()&&lanes==1;}
void CategoryDock::shareMagnifier(dockvisual::Magnifier *m){if(shared==m)return;shared=m;applyMagnifier();}
void CategoryDock::applyMagnifier(){
    own->setButtons(shared?QList<QToolButton*>{}:buttons());
    own->setOptions(!shared&&magnifies(),options.zoom,top);
}
void CategoryDock::fit(){
    const int before=vertical()?0:roomLeft,after=vertical()?0:roomRight;
    row->setContentsMargins(vertical()?0:2+before,0,vertical()?0:2+after,0);
    row->activate();strip->resize(strip->sizeHint());
    const int limit=maxWidth+before+after;
    const QSize hint=strip->sizeHint();
    const int length=vertical()?hint.height():hint.width();
    overflowed=length>limit;
    const int controlWidth=std::clamp(extent/2,16,28);
    const bool carousel=overflowed&&options.overflow=="carousel";
    const bool expanded=overflowed&&!carousel;
    if(vertical())setViewportMargins(0,carousel?controlWidth:0,0,(carousel||expanded)?controlWidth:0);
    else setViewportMargins(carousel?controlWidth:0,0,(carousel||expanded)?controlWidth:0,0);
    back->setVisible(carousel);forward->setVisible(carousel);more->setVisible(expanded);
    more->setText(options.overflow=="nova"?QString::fromUtf8("✦"):top?QString::fromUtf8("▼"):QString::fromUtf8("▲"));
    more->setToolTip(options.overflow=="nova"?QStringLiteral("Luvarek Nova"):QStringLiteral("Luvarek Expand"));
    back->setText(vertical()?QString::fromUtf8("▲"):QString::fromUtf8("◀"));forward->setText(vertical()?QString::fromUtf8("▼"):QString::fromUtf8("▶"));
    if(vertical()&&options.overflow!="nova")more->setText(side<0?QString::fromUtf8("▶"):QString::fromUtf8("◀"));
    const int controlSpace=carousel?2*controlWidth:expanded?controlWidth:0;
    const int visibleLength=std::min(limit,length+controlSpace);
    setFixedSize(vertical()?QSize(hint.width(),visibleLength):QSize(visibleLength,std::max(extent,hint.height())));positionControls();
}
void CategoryDock::positionControls(){
    if(!back)return;const int n=std::clamp(extent/2,16,28);
    if(vertical()){back->setGeometry(0,0,width(),n);forward->setGeometry(0,height()-n,width(),n);more->setGeometry(0,height()-n,width(),n);}
    else {back->setGeometry(0,0,n,height());forward->setGeometry(width()-n,0,n,height());more->setGeometry(width()-n,0,n,height());}
    back->raise();forward->raise();more->raise();
}
void CategoryDock::resizeEvent(QResizeEvent *e){QScrollArea::resizeEvent(e);positionControls();}
void CategoryDock::scrollBy(int delta){
    auto *bar=vertical()?verticalScrollBar():horizontalScrollBar();const int from=scrollAnimation->state()==QAbstractAnimation::Running?scrollAnimation->endValue().toInt():bar->value();
    const int to=std::clamp(from+delta,bar->minimum(),bar->maximum());scrollAnimation->stop();
    if(animated){scrollAnimation->setStartValue(bar->value());scrollAnimation->setEndValue(to);scrollAnimation->start();}else bar->setValue(to);
}
QPoint CategoryDock::popupPosition(const QRect &anchor,const QSize &size,const QRect &area,int offset) const{
    int x=anchor.center().x()-offset,y=top?anchor.bottom()+5:anchor.top()-size.height()-4;
    if(vertical()){const QRect stripRect(mapToGlobal(QPoint()),this->size());x=side<0?stripRect.right()+5:stripRect.left()-size.width()-4;y=anchor.center().y()-size.height()/2;}
    return QPoint(std::clamp(x,area.left(),std::max(area.left(),area.right()-size.width()+1)),std::clamp(y,area.top(),std::max(area.top(),area.bottom()-size.height()+1)));
}
void CategoryDock::openOverflow(){
    if(overflowPopup&&overflowPopup->isVisible()){overflowPopup->close();return;}
    if(popup)closePopup("overflow");own->reset();if(shared)shared->reset();
    auto *screen=this->screen();if(!screen)return;const QRect area=screen->geometry();
    auto *p=new OverflowPopup(groups,options,extent,area,top,animated,this,[this](QString id){
        if(overflowPopup)overflowPopup->close();
        QTimer::singleShot(0,this,[this,id]{if(isVisible())openGroup(id,more);});
    });overflowPopup=p;
    const QPoint center=mapToGlobal(QPoint(width()/2,top?height():0));
    if(vertical())p->move(popupPosition(QRect(mapToGlobal(QPoint()),size()),p->size(),area,p->width()/2));
    else p->move(std::clamp(center.x()-p->width()/2,area.left(),std::max(area.left(),area.right()-p->width()+1)),
            std::clamp(top?center.y()+5:center.y()-p->height()-5,area.top(),std::max(area.top(),area.bottom()-p->height()+1)));
    p->show();p->raise();p->setFocus();
}
void CategoryDock::setEdgeRoom(int left,int right){
    if(left==roomLeft&&right==roomRight)return;
    roomLeft=std::max(0,left);roomRight=std::max(0,right);fit();if(extentChanged)extentChanged();
}
namespace {
QStringList watchTargets(){
    QStringList paths;for(const auto &root:QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))paths<<root+"/applications";
    paths<<"/var/lib/flatpak/exports/share/applications"<<QDir::homePath()+"/.local/share/flatpak/exports/share/applications"<<menu::config()+"/menu.json";
    return paths;
}
}
// 0.1.6-dev14: names and dates of every .desktop (and of menu.json). A folder event that does
// not change it (a busy parent folder being watched, a file only touched) reloads nothing.
QByteArray CategoryDock::appsSignature() const{
    QCryptographicHash hash(QCryptographicHash::Sha1);
    for(const auto &p:watchTargets()){
        const QFileInfo info(p);if(!info.exists())continue;
        if(info.isFile()){hash.addData((p+QString::number(info.lastModified().toMSecsSinceEpoch())).toUtf8());continue;}
        QDirIterator it(p,{"*.desktop"},QDir::Files,QDirIterator::Subdirectories);
        while(it.hasNext()){const QString f=it.next();hash.addData((f+QString::number(it.fileInfo().lastModified().toMSecsSinceEpoch())).toUtf8());}
    }
    return hash.result();
}
void CategoryDock::watch(){
    const QStringList paths=watchTargets();
    // 0.1.6-dev14: the list is no longer rescanned on each click, so the watcher must not miss
    // changes: subfolders of the application folders are watched too, and a folder that does
    // not exist yet (~/.local/share/applications before the first local app, Flatpak exports)
    // is replaced by its nearest existing parent until it appears.
    QStringList wanted;
    for(const auto &p:std::as_const(paths)){
        if(QFileInfo::exists(p)){
            wanted<<p;
            if(QFileInfo(p).isDir()){QDirIterator it(p,QDir::Dirs|QDir::NoDotAndDotDot,QDirIterator::Subdirectories);while(it.hasNext())wanted<<it.next();}
            continue;
        }
        QString parent=QFileInfo(p).absolutePath();
        while(!parent.isEmpty()&&parent!="/"&&!QFileInfo::exists(parent))parent=QFileInfo(parent).absolutePath();
        if(!parent.isEmpty()&&parent!="/"&&parent!=QDir::homePath())wanted<<parent;
        else if(parent==QDir::homePath())wanted<<parent; // only its direct entries, not recursive
    }
    wanted.removeDuplicates();
    const QStringList current=watcher.files()+watcher.directories();
    for(const auto &p:current)if(!wanted.contains(p))watcher.removePath(p); // a parent no longer needed
    for(const auto &p:std::as_const(wanted))if(!current.contains(p))watcher.addPath(p);
}
void CategoryDock::configure(const DockSettings &s,int e,int w,bool t,int sideValue,int crossValue){
    // 0.1.6-dev3: any compositor with ARGB windows is enough (XRender or OpenGL).
    const bool anim=dockvisual::composited()&&s.animate;
    // 0.1.6-dev16: nothing changed, nothing rebuilt (a rebuild closed an open popup on
    // every configuration reload, compositor check or screen change).
    if(configured&&s==options&&std::max(16,e)==extent&&std::max(80,w)==maxWidth&&t==top&&anim==animated&&side==sideValue&&cross==crossValue)return;
    configured=true;
    options=s;row->setSpacing(s.mode=="dock"&&s.presentation!="complete"?s.appearance[1].spacing:3);extent=std::max(16,e);maxWidth=std::max(80,w);top=t;
    scrollAnimation->stop();side=sideValue;cross=crossValue;
    lanes=std::max(1,cross>0?(cross+row->spacing())/(extent+(vertical()?4:0)+row->spacing()):1);
    scrollAnimation->setTargetObject(vertical()?verticalScrollBar():horizontalScrollBar());
    animated=anim;
    watch();
    if(popup||overflowPopup){stale=true;return;} // applied when the popup closes
    reload();
}
void CategoryDock::reload(){
    scrollAnimation->stop();if(overflowPopup)overflowPopup->close();
    if(popup)closePopup("reload");
    own->reset();if(shared)shared->reset();
    groups=categories();stale=false;signature=appsSignature();
    {static const bool trace=qEnvironmentVariableIsSet("LUVAREK_PANEL_TRACE");if(trace){int n=0;for(const auto &g:std::as_const(groups))if(g.id=="All")n=g.apps.size();std::cerr<<"LUVAREK_DOCK_RELOAD apps="<<n<<std::endl;}}while(auto *item=row->takeAt(0)){delete item->widget();delete item;}
    const int base=std::max(12,extent-8);
    // With magnification the name goes to the floating label, as in macOS.
    const bool names=options.names&&!magnifies()&&!vertical()&&lanes==1;
    int index=0;
    for(const auto &g:groups){
        auto *b=new DockButton(strip);b->setIconSize(QSize(base,base));b->setCursor(Qt::PointingHandCursor);b->setObjectName("dockCategory_"+g.id);b->setIcon(shapedIcon(menu::icon(g.icon),options.iconShape,palette()));b->setText(g.name);b->setToolTip(g.name);
        b->setToolButtonStyle(names?Qt::ToolButtonTextBesideIcon:Qt::ToolButtonIconOnly);b->setFixedSize(names?extent+std::min(125,b->fontMetrics().horizontalAdvance(g.name))+8:extent+4,extent);b->setAutoRaise(true);
        b->setStyleSheet("QToolButton{border:0;border-radius:8px;background:transparent;padding:1px;} QToolButton:hover{background:rgba(140,160,180,35);}");if(vertical())row->addWidget(b,index/lanes,index%lanes);else row->addWidget(b,index%lanes,index/lanes);++index;b->show();b->installEventFilter(this);connect(b,&QToolButton::clicked,this,[this,id=g.id,b]{openGroup(id,b);});
    }
    fit();setToolTip(ltr("Scroll to see more categories"));
    // 0.1.6-dev14: render the application icons in the background, a few at a time, so the
    // first click on a category is as fast as the next ones.
    warmQueue.clear();{QSet<QString> seen;for(const auto &g:std::as_const(groups))for(const auto &a:g.apps)if(!seen.contains(a.icon)){seen.insert(a.icon);warmQueue<<a.icon;}}
    warmTimer.start(1500);
    applyMagnifier();
    if(buttonsChanged)buttonsChanged();
    if(extentChanged)extentChanged();
}
void CategoryDock::openGroup(const QString &id,QWidget *anchor){
    releaseKeys();keySuppressed=true;
    if(popup)closePopup("other-category");
    // The stack opens over the resting icon, as the Dock does.
    own->reset();if(shared)shared->reset();
    // 0.1.6-dev14: the list kept in memory (the folder watcher refreshes it), not a new scan
    // of every .desktop file and of the menu rules on each click.
    if(stale){
        reload();
        anchor=nullptr;
        for(auto *button:buttons())if(button->objectName()=="dockCategory_"+id){anchor=button;break;}
        if(!anchor)return;
    }
    for(const auto &g:std::as_const(groups))if(g.id==id){auto *screen=anchor->screen();if(!screen)return;const QRect area=screen->geometry();auto *p=new GroupPopup(g,options,top,animated,area,this);popup=p;auto point=anchor->mapToGlobal(QPoint(anchor->width()/2,top?anchor->height():0));const int x=std::clamp(point.x()-p->anchorOffset(),area.left(),std::max(area.left(),area.right()-p->width()+1));const int y=std::clamp(top?point.y()+4:point.y()-p->height()-4,area.top(),std::max(area.top(),area.bottom()-p->height()+1));p->move(vertical()?popupPosition(QRect(anchor->mapToGlobal(QPoint()),anchor->size()),p->size(),area,p->anchorOffset()):QPoint(x,y));p->setAnchor(vertical()?p->geometry().center().x():point.x());p->setAnchorArea(QRect(anchor->mapToGlobal(QPoint(0,0)),anchor->size()));p->show();p->raise();p->setFocus();connect(p,&QObject::destroyed,this,[this]{afterPopup();});return;}
}
void CategoryDock::wheelEvent(QWheelEvent *e){const int delta=e->angleDelta().x()?e->angleDelta().x():e->angleDelta().y();scrollBy(-delta);e->accept();}
}
