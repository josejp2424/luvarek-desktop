// SPDX-License-Identifier: GPL-3.0-or-later
// Compact Luvarek launcher, based on the supplied 340x320 reference artwork.
#include "compactpopup.hpp"
#include "../core/i18n.hpp"
#include "core.hpp"
#include "panellaunchers.hpp"
#include <QAbstractButton>
#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHash>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPen>
#include <QPaintEvent>
#include <cmath>
#include <initializer_list>
#include <QPainterPath>
#include <QProcess>
#include <QRegion>
#include <QResizeEvent>
#include <QScreen>
#include <QSlider>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QStyle>
#include <QToolButton>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <utility>

namespace luvarek::menu {
namespace {
constexpr int maxCards = 8;
QString label(const QString& key) {
    static const QStringList keys{"pinned", "files", "editor", "store", "monitor", "office", "unavailable", "desktop-settings"};
    static const char* const words[]{LTR_NOOP("Pinned"),LTR_NOOP("Files"),LTR_NOOP("Editor"),LTR_NOOP("Store"),LTR_NOOP("Monitor"),LTR_NOOP("Office"),LTR_NOOP("Application not installed"),LTR_NOOP("Desktop Settings")};
    int index = keys.indexOf(key);
    return index < 0 ? luvarek::menu::tr(key) : luvarek::ltr(words[index]);
}
QString idOf(const App& app) { return app.id.isEmpty() ? app.exec : app.id; }
struct Entry { App app; QString title; int role = -1; };
QColor blend(QColor a, QColor b, double f) {
    return QColor::fromRgbF(a.redF()*(1-f)+b.redF()*f,a.greenF()*(1-f)+b.greenF()*f,a.blueF()*(1-f)+b.blueF()*f);
}
// Paint the eight original outline symbols directly: no image library or theme dependency.
void glyph(QPainter& p, QRectF r, int role, QColor accent) {
    static const std::array<const char*,8> colors{"#82a8d4","#a1c124","#bdc9c4","#b2c58d","#a0afc5","#d0b88c","#8cc6a9","#97aad0"};
    p.save(); p.setRenderHint(QPainter::Antialiasing); p.translate(r.center()); p.scale(r.width()/28.,r.height()/28.);
    QColor c = role==1 ? QColor("#A1C124") : role>=0&&role<8 ? QColor(colors[role]) : accent;
    p.setPen(QPen(c,1.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin)); p.setBrush(Qt::NoBrush);
    auto line=[&](qreal x,qreal y,qreal X,qreal Y){p.drawLine(QPointF(x,y),QPointF(X,Y));};
    auto path=[&](std::initializer_list<QPointF> pts,bool closed=false){QPainterPath a;bool first=true;for(auto q:pts){if(first){a.moveTo(q);first=false;}else a.lineTo(q);}if(closed)a.closeSubpath();p.drawPath(a);};
    switch(role){
    case 0: p.drawEllipse(QRectF(-12,-12,24,24));p.drawEllipse(QRectF(-6,-12,12,24));line(-12,0,12,0);line(0,-12,0,12);break;
    case 1: path({{-11,-5},{-3,-5},{0,-9},{11,-9},{11,9},{-11,9}},true);break;
    case 2: p.drawRect(QRectF(-11,-8,22,16));path({{-7,-4},{-2,0},{-7,4}});line(1,4,7,4);break;
    case 3: path({{-8,-11},{5,-11},{9,-7},{9,11},{-8,11}},true);line(-4,-3,5,-3);line(-4,2,5,2);line(-4,7,5,7);break;
    case 4: line(-11,-5,11,-5);line(-11,5,11,5);line(-4,-9,-4,-1);line(5,1,5,9);break;
    case 5: path({{-10,-5},{10,-5},{12,10},{-12,10}},true);p.drawArc(QRectF(-5,-13,10,12),0,180*16);break;
    case 6: p.drawRect(QRectF(-12,-9,24,16));path({{-9,0},{-5,0},{-1,-5},{4,4},{7,0},{10,0}});line(0,7,0,11);line(-7,11,7,11);break;
    case 7: p.drawRect(QRectF(-9,-11,18,22));line(-5,-5,5,-5);line(-5,0,5,0);line(-5,5,3,5);break;
    case 8: p.drawEllipse(QRectF(-8,-8,12,12));line(2,2,9,9);break;
    case 9: p.drawArc(QRectF(-10,-10,20,20),135*16,270*16);line(0,-12,0,0);break;
    default: break;
    } p.restore();
}
QIcon glyphIcon(int role,QColor accent){QPixmap pm(56,56);pm.fill(Qt::transparent);QPainter p(&pm);glyph(p,QRectF(0,0,56,56),role,accent);p.end();return QIcon(pm);}
class Card final : public QAbstractButton {
    bool recommended; int symbol=-1; QColor foreground, background, accent;
public:
    Card(bool rec,QColor fg,QColor bg,QColor a,QWidget* parent):QAbstractButton(parent),recommended(rec),foreground(fg),background(bg),accent(a){setCursor(Qt::PointingHandCursor);setFocusPolicy(Qt::StrongFocus);setAttribute(Qt::WA_Hover);}
    void setEntry(const Entry& e, QIcon i){setText(e.title);symbol=e.role;setIcon(i);setEnabled(!e.app.exec.isEmpty());setToolTip(e.app.exec.isEmpty()?label("unavailable"):e.app.comment.isEmpty()?e.app.name:e.app.name+"\n"+e.app.comment);update();}
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setFont(font());
        const bool hot=isEnabled()&&(underMouse()||hasFocus()||isDown());
        if(recommended||hot){p.setPen(Qt::NoPen);p.setBrush(hot?blend(background,accent,.22):background);p.drawRoundedRect(rect().adjusted(0,0,-1,-1),height()*(recommended?.17:.10),height()*(recommended?.17:.10));}
        if(!isEnabled())p.setOpacity(.42);
        p.setPen(foreground);
        if(recommended){qreal r=height()*.15;p.setBrush(accent);p.setPen(Qt::NoPen);p.drawEllipse(QPointF(height()*.46,height()*.5),r,r);p.setPen(foreground);QRect t=rect().adjusted(qRound(height()*.88),0,-4,0);p.drawText(t,Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(text(),Qt::ElideRight,t.width()));return;}
        int s=std::max(1,std::min({iconSize().width(),width()-8,height()-fontMetrics().height()-6}));
        QRect r((width()-s)/2,2,s,s);
        if(symbol>=0)glyph(p,r,symbol,accent);else icon().paint(&p,r,Qt::AlignCenter);
        QRect t(2,s+4,width()-4,height()-s-4);p.drawText(t,Qt::AlignHCenter|Qt::AlignTop,fontMetrics().elidedText(text(),Qt::ElideRight,t.width()));
    }
};
class CompactPopup final : public QWidget {
    QList<Entry> pinned,desktop,system,all,recommended,shown;
    struct Category { QString title; QList<Entry> entries; };
    QList<Category> categories;
    int firstTab=0;
    QHash<QString,QIcon> icons;
    QLineEdit* search=nullptr;
    QSlider* categoryScroll=nullptr;
    QScrollBar* appScroll=nullptr;
    bool wheelOnCategories=false;
    QLabel *heading=nullptr,*counter=nullptr,*recHeading=nullptr,*empty=nullptr,*user=nullptr;
    QToolButton *prev=nullptr,*next=nullptr,*power=nullptr,*categoryPrev=nullptr,*categoryNext=nullptr;
    std::array<QToolButton*,3> tabs{};
    std::array<Card*,8> cards{};
    std::array<Card*,4> recs{};
    QColor bg,fg,accent,button,footer,searchBg;
    int tab=0,page=0,wheelSteps=0,pixelSteps=0,iconSize=45;
    bool ready=false;
    static bool contains(const QList<Entry>& list,const App& a){return std::any_of(list.begin(),list.end(),[&](const Entry& e){return idOf(e.app)==idOf(a)||(!a.exec.isEmpty()&&e.app.exec==a.exec);});}
    static void add(QList<Entry>& list,const App& a){if(!a.exec.isEmpty()&&!contains(list,a))list<<Entry{a,a.name,-1};}
    Entry shortcut(QString title,int role,const QStringList& executables,const QStringList& tokens){
        for(const auto& exe:executables){if(!QStandardPaths::findExecutable(exe).isEmpty()){App a; a.name=title;a.exec=exe;return {a,title,role};}}
        for(const auto& token:tokens)for(const auto& e:all){if(e.app.id.contains(token,Qt::CaseInsensitive))return {e.app,title,role};}
        return {App{},title,role};
    }
    void activate(const Entry& e){if(e.app.exec.isEmpty())return;if(launch(e.app))hide();else QMessageBox::warning(this,"Luvarek",label("error")+"\n"+e.title);}
    QIcon cachedIcon(const QString& n){if(!icons.contains(n)){auto i=icon(n);if(i.isNull())i=style()->standardIcon(QStyle::SP_FileIcon);icons.insert(n,i);}return icons.value(n);}
    int gridColumns() const {return std::clamp(qRound(width()*308./340.)/std::max(1,iconSize+14),1,4);}
    int gridRows() const {return std::clamp(qRound(height()*104./320.)/std::max(1,iconSize+24),1,2);}
    int pageSize() const {return gridColumns()*gridRows();}
    int pages() const {return std::max(1,int((shown.size()+pageSize()-1)/pageSize()));}
    void selectTab(int n){
        const int count=categories.size();
        if(count==0)return;
        tab=(n%count+count)%count;
        if(tab<firstTab)firstTab=tab;
        if(tab>=firstTab+3)firstTab=tab-2;
        firstTab=std::clamp(firstTab,0,std::max(0,count-3));
        page=0;search->clear();refresh();
    }
    void advance(int direction,bool tabOnly=false){if(tabOnly&&search->text().trimmed().isEmpty()){selectTab(tab+direction);return;}const int target=std::clamp(page+direction,0,pages()-1);if(target!=page){page=target;refresh();}}
    bool categoryWheel(QWidget* target) const {
        if(!search->text().trimmed().isEmpty())return false;
        return target==categoryScroll||target==categoryPrev||target==categoryNext||
               std::find(tabs.begin(),tabs.end(),target)!=tabs.end();
    }
    void refresh(){
        const auto q=normalize(search->text().trimmed());shown.clear();
        if(!q.isEmpty()){for(const auto& e:all)if(normalize(e.title+" "+e.app.comment).contains(q))shown<<e;}
        else shown=categories.at(tab).entries;
        page=std::clamp(page,0,pages()-1);
        { QSignalBlocker block(categoryScroll); categoryScroll->setValue(tab); }
        heading->setText(!q.isEmpty()?label("apps"):tab==0?label("pinned"):categories.at(tab).title);
        counter->setText(pages()>1?QString("%1/%2").arg(page+1).arg(pages()):QString());
        prev->setVisible(pages()>1);next->setVisible(pages()>1);
        prev->setEnabled(page>0);next->setEnabled(page+1<pages());
        {QSignalBlocker block(appScroll);appScroll->setRange(0,pages()-1);appScroll->setValue(page);}
        appScroll->setVisible(pages()>1);
        for(int i=0;i<3;++i){
            auto* b=tabs[i];const int n=firstTab+i;
            b->setText(categories.at(n).title);b->setToolTip(categories.at(n).title);
            b->setChecked(n==tab&&q.isEmpty());
        }
        for(int i=0;i<maxCards;++i){int n=page*pageSize()+i;cards[i]->setVisible(i<pageSize()&&n<shown.size());if(i<pageSize()&&n<shown.size())cards[i]->setEntry(shown.at(n),shown.at(n).role<0?cachedIcon(shown.at(n).app.icon):QIcon());}
        empty->setVisible(shown.isEmpty());
    }
    void place(QWidget* w,int x,int y,int a,int b){double sx=width()/340.,sy=height()/320.;w->setGeometry(qRound(x*sx),qRound(y*sy),qRound(a*sx),qRound(b*sy));}
    void fontSize(QWidget* w,int n,bool bold=false){auto f=w->font();f.setPixelSize(std::max(9,qRound(n*std::min(width()/340.,height()/320.))));f.setBold(bold);w->setFont(f);}
    void arrange(){if(!ready)return;
        place(search,12,12,316,29);fontSize(search,11);
        for(int i=0;i<3;++i){place(tabs[i],27+i*97,53,93,25);fontSize(tabs[i],11);}
        place(categoryPrev,6,53,18,25);place(categoryNext,316,53,18,25);fontSize(categoryPrev,13);fontSize(categoryNext,13);
        place(categoryScroll,27,79,287,8);
        place(heading,15,89,205,19);fontSize(heading,11,true);place(counter,241,89,38,19);fontSize(counter,10);place(prev,282,89,20,20);place(next,306,89,20,20);
        const int cols=gridColumns(),rows=gridRows(),left=qRound(width()*12./340.),top=qRound(height()*113./320.),cw=qRound(width()*308./340.)/cols,ch=qRound(height()*104./320.)/rows;
        for(int i=0;i<maxCards;++i){cards[i]->setGeometry(left+(i%cols)*cw,top+(i/cols)*ch,std::max(1,cw-4),std::max(1,ch-4));cards[i]->setIconSize(QSize(iconSize,iconSize));fontSize(cards[i],10);}
        place(appScroll,323,113,12,104);place(empty,12,142,306,40);fontSize(empty,11);place(recHeading,15,223,310,19);fontSize(recHeading,11,true);
        for(int i=0;i<4;++i){place(recs[i],15+(i%2)*158,245+(i/2)*22,152,19);fontSize(recs[i],9);}
        place(user,32,295,240,25);fontSize(user,10);place(power,302,297,26,22);power->setIconSize(QSize(qRound(19*width()/340.),qRound(19*width()/340.)));
        QPainterPath outline;outline.addRoundedRect(QRectF(rect()),9*width()/340.,9*height()/320.);setMask(QRegion(outline.toFillPolygon().toPolygon()));
    }
protected:
    void paintEvent(QPaintEvent*)override{QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.scale(width()/340.,height()/320.);p.fillRect(QRectF(0,0,340,320),bg);p.fillRect(QRectF(0,295,340,25),footer);p.setPen(QPen(blend(bg,fg,.12),1));p.drawLine(QPointF(12,218),QPointF(328,218));p.setPen(Qt::NoPen);p.setBrush(accent);p.drawEllipse(QPointF(19,307),6,6);}
    void resizeEvent(QResizeEvent* e)override{QWidget::resizeEvent(e);arrange();if(ready)refresh();}
    void routeWheel(QWheelEvent* e,bool categoriesOnly){
        if(categoriesOnly!=wheelOnCategories||e->phase()==Qt::ScrollBegin){wheelSteps=pixelSteps=0;wheelOnCategories=categoriesOnly;}
        bool pixels=!e->pixelDelta().isNull();auto d=pixels?e->pixelDelta():e->angleDelta();auto& accum=pixels?pixelSteps:wheelSteps;int unit=pixels?45:120;
        accum+=d.y()?d.y():d.x();int steps=accum/unit;accum%=unit;
        for(int i=0;i<std::min(8,std::abs(steps));++i)advance(steps<0?1:-1,categoriesOnly);
        if(e->phase()==Qt::ScrollEnd)wheelSteps=pixelSteps=0;
        e->accept();
    }
    void wheelEvent(QWheelEvent* e)override{routeWheel(e,false);}
    bool eventFilter(QObject* o,QEvent* e)override{if(e->type()==QEvent::Wheel){routeWheel(static_cast<QWheelEvent*>(e),categoryWheel(qobject_cast<QWidget*>(o)));return true;}if(e->type()==QEvent::KeyPress){auto* k=static_cast<QKeyEvent*>(e);if(k->key()==Qt::Key_Escape){hide();return true;}if((k->key()==Qt::Key_Left||k->key()==Qt::Key_Right)&&o!=search&&o!=categoryScroll){advance(k->key()==Qt::Key_Right?1:-1,true);return true;}if(k->key()==Qt::Key_PageDown||k->key()==Qt::Key_PageUp){advance(k->key()==Qt::Key_PageDown?1:-1);return true;}if(o==search&&k->key()==Qt::Key_Down){for(auto* c:cards)if(c->isVisible()&&c->isEnabled()){c->setFocus();break;}return true;}}return QWidget::eventFilter(o,e);}
public:
    CompactPopup(QList<Group> groups,QJsonObject cfg,const QPalette& pal):QWidget(nullptr,Qt::Popup|Qt::FramelessWindowHint){
        setPalette(pal);setLayoutDirection(Qt::LeftToRight);bg=pal.color(QPalette::Window);fg=pal.color(QPalette::WindowText);accent=pal.color(QPalette::Highlight);button=pal.color(QPalette::Button);searchBg=blend(button,fg,.025);footer=blend(bg,QColor(Qt::black),.18);
        auto w=cfg.value("window").toObject();iconSize=std::clamp(w.value("icon_size").toInt(42),16,96);
        for(const auto& g:groups)for(const auto& a:g.apps){
            add(all,a);
            if(g.id=="DesktopSettings"||g.id=="Desktop")add(desktop,a);
            if(g.id=="System")add(system,a);
        }
        auto sorter=[](const Entry& a,const Entry& b){return QString::localeAwareCompare(a.title,b.title)<0;};std::sort(all.begin(),all.end(),sorter);std::sort(desktop.begin(),desktop.end(),sorter);std::sort(system.begin(),system.end(),sorter);
        pinned<<shortcut(label("browser"),0,{"defaultbrowser","x-www-browser","firefox"},{"firefox","browser","chromium"})
              <<shortcut(label("files"),1,{"rox-filer2-qt"},{"rox-filer2-qt","file-manager"})
              <<shortcut(label("terminal"),2,{"defaultterminal","x-terminal-emulator","essora-term","xterm"},{"terminal","essoraterm","konsole"})
              <<shortcut(label("editor"),3,{"essora-editor","geany","mousepad"},{"essora-editor","geany","mousepad","kate"})
              <<shortcut(label("settings"),4,{"luvarek-config","essora-system-center","essora-control-center"},{"luvarek-config","essora-system-center","essora-control-center"})
              <<shortcut(label("store"),5,{"edpkg-manager","essora-store"},{"edpkg-manager","essora-store","synaptic"})
              <<shortcut(label("monitor"),6,{"essora-system-monitor","essora-monitor"},{"system-monitor","essora-monitor","taskmanager"})
              <<shortcut(label("office"),7,{"essora-office","libreoffice"},{"essora-office","libreoffice-startcenter","libreoffice-writer"});
        for(auto v:cfg.value("favorites").toArray()){auto f=v.toObject();auto exec=f.value("exec").toString(),name=f.value("name").toString();auto parts=QProcess::splitCommand(exec);QString id=parts.size()>1&&parts.first()=="gtk-launch"?parts.at(1):name;if(!id.endsWith(".desktop"))id+=".desktop";bool found=false;for(const auto& e:all)if(e.app.id==id||e.app.exec==exec){add(pinned,e.app);found=true;break;}if(!found&&!parts.isEmpty()&&parts.first()!="gtk-launch"&&!QStandardPaths::findExecutable(parts.first()).isEmpty()){App a; a.name=name;a.exec=exec;a.icon=f.value("icon").toString();add(pinned,a);}}
        for(const auto& g:groups)if(g.id=="Favorites")for(const auto& a:g.apps)add(pinned,a);
        categories<<Category{label("favorites"),pinned}<<Category{label("desktop"),desktop}<<Category{label("system"),system};
        for(const auto& g:groups){
            if(g.id=="Favorites"||g.id=="Desktop"||g.id=="DesktopSettings"||g.id=="System")continue;
            Category c{g.name.isEmpty()?g.id:g.name,{}};
            for(const auto& a:g.apps)add(c.entries,a);
            if(!c.entries.isEmpty()){std::sort(c.entries.begin(),c.entries.end(),sorter);categories<<c;}
        }
        // All apps also includes entries present only in custom Favorites XML.
        categories<<Category{label("all"),all};
        recommended<<pinned.at(0)<<pinned.at(2)<<pinned.at(1)<<pinned.at(4);recommended[2].title="ROX-Filer2";recommended[3].title=label("desktop-settings");
        search=new QLineEdit(this);search->setObjectName("menuSearch");search->setPlaceholderText(label("search"));search->setClearButtonEnabled(true);search->addAction(glyphIcon(8,accent),QLineEdit::LeadingPosition);search->setStyleSheet(QString("QLineEdit{border:0;border-radius:8px;background:%1;color:%2;padding:0 6px;}").arg(searchBg.name(),fg.name()));
        const QString tabStyle=QString("QToolButton{border:0;border-radius:6px;background:%1;color:%2;}QToolButton:checked{background:%3;color:%4;}QToolButton:hover:!checked{background:%5;}").arg(button.name(),fg.name(),accent.name(),pal.color(QPalette::HighlightedText).name(),blend(button,accent,.2).name());
        for(int i=0;i<3;++i){tabs[i]=new QToolButton(this);tabs[i]->setObjectName(QString("compactTab%1").arg(i));tabs[i]->setText(label(i==0?"favorites":i==1?"desktop":"system"));tabs[i]->setCheckable(true);tabs[i]->setStyleSheet(tabStyle);tabs[i]->setCursor(Qt::PointingHandCursor);connect(tabs[i],&QToolButton::clicked,this,[this,i]{selectTab(firstTab+i);});}
        categoryPrev=new QToolButton(this);categoryNext=new QToolButton(this);
        categoryPrev->setObjectName("categoryPrev");categoryNext->setObjectName("categoryNext");
        categoryPrev->setText("‹");categoryNext->setText("›");
        for(auto* b:{categoryPrev,categoryNext}){b->setStyleSheet("QToolButton{border:0;background:transparent;}QToolButton:hover{background:rgba(128,128,128,35);border-radius:4px;}");b->setCursor(Qt::PointingHandCursor);}
        connect(categoryPrev,&QToolButton::clicked,this,[this]{selectTab(tab-1);});connect(categoryNext,&QToolButton::clicked,this,[this]{selectTab(tab+1);});
        categoryScroll=new QSlider(Qt::Horizontal,this);categoryScroll->setObjectName("categoryScroll");
        categoryScroll->setAccessibleName(label("apps"));categoryScroll->setRange(0,int(categories.size())-1);
        categoryScroll->setSingleStep(1);categoryScroll->setPageStep(3);categoryScroll->setTracking(true);
        categoryScroll->setCursor(Qt::PointingHandCursor);
        categoryScroll->setStyleSheet(QString("QSlider::groove:horizontal{height:4px;border-radius:2px;background:%1;}QSlider::handle:horizontal{width:24px;margin:-2px 0;border-radius:4px;background:%2;}").arg(blend(bg,fg,.22).name(),accent.name()));
        connect(categoryScroll,&QSlider::valueChanged,this,[this](int n){selectTab(n);});
        appScroll=new QScrollBar(Qt::Vertical,this);appScroll->setObjectName("applicationScroll");appScroll->setAccessibleName(label("apps"));appScroll->setSingleStep(1);appScroll->setPageStep(1);
        connect(appScroll,&QScrollBar::valueChanged,this,[this](int n){if(n!=page){page=n;refresh();}});
        heading=new QLabel(this);heading->setObjectName("compactHeading");counter=new QLabel(this);counter->setObjectName("applicationCounter");counter->setAlignment(Qt::AlignCenter);prev=new QToolButton(this);next=new QToolButton(this);prev->setText("⌃");next->setText("⌄");prev->setObjectName("applicationPrev");next->setObjectName("applicationNext");prev->setAccessibleName(label("apps"));next->setAccessibleName(label("apps"));prev->setStyleSheet(tabStyle);next->setStyleSheet(tabStyle);connect(prev,&QToolButton::clicked,this,[this]{if(page>0){--page;refresh();}});connect(next,&QToolButton::clicked,this,[this]{if(page+1<pages()){++page;refresh();}});
        recHeading=new QLabel(label("recommended"),this);empty=new QLabel(label("empty"),this);empty->setAlignment(Qt::AlignCenter);user=new QLabel(qEnvironmentVariable("USER",QFileInfo(QDir::homePath()).fileName()),this);power=new QToolButton(this);power->setIcon(glyphIcon(9,fg));power->setToolTip(label("logout"));power->setStyleSheet("QToolButton{border:0;background:transparent;}QToolButton:hover{background:rgba(255,255,255,25);border-radius:5px;}");connect(power,&QToolButton::clicked,this,[this]{if(QProcess::startDetached(luvarek::sibling("luvarek-logout"),{}))hide();});
        for(int i=0;i<maxCards;++i){cards[i]=new Card(false,fg,button,accent,this);cards[i]->setObjectName(QString("applicationCard%1").arg(i));cards[i]->setContextMenuPolicy(Qt::CustomContextMenu);connect(cards[i],&QWidget::customContextMenuRequested,this,[this,i](const QPoint& pos){int n=page*pageSize()+i;if(n<shown.size())panelLaunchers::appMenu(this,shown.at(n).app,cards[i]->mapToGlobal(pos));});connect(cards[i],&QAbstractButton::clicked,this,[this,i]{int index=page*pageSize()+i;if(index<shown.size())activate(shown.at(index));});}
        for(int i=0;i<4;++i){recs[i]=new Card(true,fg,button,accent,this);recs[i]->setEntry(recommended.at(i),{});recs[i]->setContextMenuPolicy(Qt::CustomContextMenu);connect(recs[i],&QWidget::customContextMenuRequested,this,[this,i](const QPoint& pos){panelLaunchers::appMenu(this,recommended.at(i).app,recs[i]->mapToGlobal(pos));});connect(recs[i],&QAbstractButton::clicked,this,[this,i]{activate(recommended.at(i));});}
        connect(search,&QLineEdit::textChanged,this,[this]{page=0;refresh();});connect(search,&QLineEdit::returnPressed,this,[this]{int i=page*pageSize();if(i<shown.size())activate(shown.at(i));});
        for(auto* child:findChildren<QWidget*>())child->installEventFilter(this);
        ready=true;resize(std::clamp(w.value("width").toInt(544),340,1020),std::clamp(w.value("height").toInt(512),320,960));arrange();refresh();
    }
    void openAt(QPoint p,bool above){auto* s=QGuiApplication::screenAt(p);if(!s)s=QGuiApplication::primaryScreen();if(s){auto r=s->geometry();resize(std::min(width(),r.width()),std::min(height(),r.height()));if(above)p.ry()-=height();p.setX(std::clamp(p.x(),r.left(),std::max(r.left(),r.right()-width()+1)));p.setY(std::clamp(p.y(),r.top(),std::max(r.top(),r.bottom()-height()+1)));}if(!isVisible()){firstTab=0;selectTab(0);wheelSteps=pixelSteps=0;}move(p);show();raise();search->setFocus();}
};
}
QWidget* createCompactPopup(QList<Group> groups,QJsonObject theme,const QPalette& palette){return new CompactPopup(std::move(groups),std::move(theme),palette);}
void showCompactPopup(QWidget* popup,QPoint anchor,bool above){static_cast<CompactPopup*>(popup)->openAt(anchor,above);}
}
