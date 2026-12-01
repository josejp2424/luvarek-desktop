// SPDX-License-Identifier: GPL-3.0-or-later
// Native Qt port of the paginated Essora Start layout, using the original XDG catalog.
#include "startpopup.hpp"
#include "../core/i18n.hpp"
#include "core.hpp"
#include "panellaunchers.hpp"
#include <QApplication>
#include <QAbstractButton>
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QMenu>
#include <QScreen>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QMessageBox>
#include <QJsonArray>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QResizeEvent>
#include <QStyle>
#include <QTextLayout>
#include <QLocale>
#include <QSet>
#include <QPointer>
#include <QAction>
#include <QTextOption>
#include <QFontMetrics>
#include <QHash>
#include <cstdlib>
#include <algorithm>
#include <utility>
namespace luvarek::menu {
namespace {
QColor mix(QColor a,QColor b,double t){return QColor::fromRgbF(a.redF()*(1-t)+b.redF()*t,a.greenF()*(1-t)+b.greenF()*t,a.blueF()*(1-t)+b.blueF()*t);}
QString css(QColor c){return c.name();}
QString backText(){return luvarek::ltr("Back");}
QString identity(const App& a){return a.id.isEmpty()?a.exec:a.id;}
void appendUnique(QList<App>& list,const App& a){if(!a.exec.isEmpty()&&std::none_of(list.begin(),list.end(),[&](const App& b){return identity(a)==identity(b)||a.exec==b.exec;}))list<<a;}
QIcon safeIcon(const QString& name,QStyle::StandardPixmap fallback=QStyle::SP_FileIcon){auto i=icon(name);if(i.isNull())i=QApplication::style()->standardIcon(fallback);return i;}
class Tile final: public QAbstractButton {
 bool horizontal;
public:
 Tile(bool h,QWidget* parent):QAbstractButton(parent),horizontal(h){setCursor(Qt::PointingHandCursor);setFocusPolicy(Qt::StrongFocus);setAttribute(Qt::WA_Hover);}
 void paintEvent(QPaintEvent*) override {
  QPainter p(this);p.setRenderHint(QPainter::Antialiasing);auto pal=palette();
  if(underMouse()||hasFocus()||isDown()){p.setPen(Qt::NoPen);p.setBrush(mix(pal.color(QPalette::Window),pal.color(QPalette::Highlight),isDown()?.45:.22));p.drawRoundedRect(rect().adjusted(2,1,-2,-1),6,6);}
  int is=std::min({iconSize().width(),height()-(horizontal?6:fontMetrics().height()+12),width()-8});if(is<1)return;
  QRect ir=horizontal?QRect(5,(height()-is)/2,is,is):QRect((width()-is)/2,5,is,is);
  icon().paint(&p,ir,Qt::AlignCenter,isEnabled()?QIcon::Normal:QIcon::Disabled);
  p.setPen(pal.color(QPalette::WindowText));p.setFont(font());
  QRect r=horizontal?rect().adjusted(is+15,0,-5,0):rect().adjusted(3,is+10,-3,-2);
  if(horizontal){p.drawText(r,Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(text(),Qt::ElideRight,r.width()));return;}
  if(r.height()<fontMetrics().height())return;
  QTextLayout layout(text(),font());QTextOption opt;opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);layout.setTextOption(opt);layout.beginLayout();
  for(int row=0;row<2;++row){auto line=layout.createLine();if(!line.isValid())break;line.setLineWidth(r.width());auto fragment=text().mid(line.textStart(),line.textLength()).trimmed();if(row==1)fragment=fontMetrics().elidedText(text().mid(line.textStart()).trimmed(),Qt::ElideRight,r.width());QRect lr(r.x(),r.y()+row*fontMetrics().height(),r.width(),fontMetrics().height());p.drawText(lr,Qt::AlignHCenter|Qt::AlignVCenter,fragment);}
  layout.endLayout();
 }
};
class StartPopup final:public QWidget{
 QList<Group> groups;QList<App> all,shown,recs;QJsonObject cfg;QString themePath,xml;
 bool initialized=false;QLineEdit* search=nullptr;QLabel *heading,*counter,*recHeading,*line,*footer,*user,*empty;QToolButton *prev,*next,*toggle,*settings,*power;QList<Tile*> tiles,recTiles;
 QScrollBar* appScroll=nullptr;bool wheelOnCategories=false;
 int category=0,page=0,wheelRemainder=0,pixelRemainder=0;bool allMode=false;int tileIcon=42;QColor bg,fg,button,foot;
 int gridColumns()const {return std::clamp(qRound(width()*546./650.)/std::max(1,tileIcon+14),1,6);}
 int gridRows()const {const int h=qRound(height()*(expanded()?425.:255.)/680.);return std::clamp(h/std::max(1,tileIcon+36),1,expanded()?5:3);}
 int countPerPage()const{return gridColumns()*gridRows();}
 bool expanded()const{return allMode||!search->text().trimmed().isEmpty();}
 void activate(const App& a){if(!isVisible())return;if(launch(a))close();else QMessageBox::warning(this,"Luvarek",luvarek::menu::tr("error")+"\n"+a.name);}
 void command(const QString& program,const QStringList& args={}){if(QProcess::startDetached(program,args))close();else QMessageBox::warning(this,"Luvarek",luvarek::menu::tr("error"));}
 void reload(){auto p=pos();QStringList args{"--refresh","--at",QString::number(p.x()),QString::number(p.y())};if(!themePath.isEmpty())args<<"--theme"<<themePath;if(!xml.isEmpty())args<<"--xml"<<xml;command(luvarek::sibling("luvarek-menu"),args);}
 void showOptions(){QPointer<StartPopup> guard(this);QMenu menu;auto* run=menu.addAction(safeIcon("system-run"),luvarek::menu::tr("run"));auto* refreshAction=menu.addAction(safeIcon("view-refresh"),luvarek::menu::tr("refresh"));auto exe=QStandardPaths::findExecutable("luvarek-config");QAction* settingsAction=nullptr;if(!exe.isEmpty())settingsAction=menu.addAction(safeIcon("preferences-system"),luvarek::menu::tr("settings"));auto* picked=menu.exec(settings->mapToGlobal(QPoint(0,0)));if(!guard||!picked)return;if(picked==run)command(luvarek::sibling("luvarek-run"));else if(picked==refreshAction)reload();else if(picked==settingsAction)command(exe);}
 QHash<QString,QIcon> icons;
 void assign(Tile* t,const App& a){t->setText(a.name);if(!icons.contains(a.icon))icons.insert(a.icon,safeIcon(a.icon));t->setIcon(icons.value(a.icon));t->setToolTip(a.comment.isEmpty()?a.name:a.name+"\n"+a.comment);t->show();}
 void selectPage(int direction){int n=countPerPage(),pages=std::max(1,int((shown.size()+n-1)/n));if(expanded()){page=std::clamp(page+direction,0,pages-1);}else if(direction>0){if(page+1<pages)++page;else if(category+1<groups.size()){++category;page=0;}}else if(page>0)--page;else if(category>0){--category;page=std::max(0,int((groups.at(category).apps.size()+n-1)/n)-1);}refresh();}
 void selectApplicationPage(int direction){int n=countPerPage();int last=std::max(0,int((shown.size()+n-1)/n)-1);int target=std::clamp(page+direction,0,last);if(target!=page){page=target;refresh();}}
 void refresh(){shown.clear();auto query=normalize(search->text().trimmed());if(expanded()){for(const auto& a:all)if(query.isEmpty()||normalize(a.name+" "+a.comment).contains(query))shown<<a;}else if(!groups.isEmpty())shown=groups.value(category).apps;
  int n=countPerPage(),pages=std::max(1,int((shown.size()+n-1)/n));page=std::clamp(page,0,pages-1);
  heading->setText(expanded()?luvarek::menu::tr("apps"):groups.isEmpty()?luvarek::menu::tr("favorites"):groups.value(category).name);
  // Original category indicator (1/9), with an extra page suffix only for long categories.
  counter->setText(expanded()?QString("%1/%2").arg(page+1).arg(pages):QString("%1/%2").arg(groups.isEmpty()?0:category+1).arg(groups.size())+(pages>1?QString(" · %1/%2").arg(page+1).arg(pages):QString()));
  {QSignalBlocker block(appScroll);appScroll->setRange(0,pages-1);appScroll->setValue(page);}appScroll->setVisible(pages>1);
  prev->setEnabled(page>0||(!expanded()&&category>0));next->setEnabled(page+1<pages||(!expanded()&&category+1<groups.size()));toggle->setText(expanded()?backText():luvarek::menu::tr("all")+"  ›");
  for(int i=0;i<tiles.size();++i){int index=page*n+i;if(i<n&&index<shown.size())assign(tiles.at(i),shown.at(index));else tiles.at(i)->hide();}
  empty->setVisible(shown.isEmpty());bool showRec=!expanded()&&!cfg.value("window").toObject().value("hide_favorites").toBool();recHeading->setVisible(showRec);line->setVisible(showRec);for(int i=0;i<recTiles.size();++i){if(showRec&&i<recs.size())assign(recTiles.at(i),recs.at(i));else recTiles.at(i)->hide();}arrange();update();
 }
 void recommend(const QString& label,const QString& iconName,const QStringList& executables,const QStringList& idTokens){for(const auto& exe:executables)if(!QStandardPaths::findExecutable(exe).isEmpty()){QString actualIcon=iconName;for(const auto& token:idTokens){auto it=std::find_if(all.begin(),all.end(),[&](const App& a){return a.id.contains(token,Qt::CaseInsensitive)&&!a.icon.isEmpty();});if(it!=all.end()){actualIcon=it->icon;break;}}recs<<App{{},label,actualIcon,exe,{},{},{},{},false};return;}for(const auto& token:idTokens)for(const auto& a:all)if(a.id.contains(token,Qt::CaseInsensitive)){auto b=a;b.name=label;recs<<b;return;}}
 QToolButton* control(const QString& text,const QString& tip){auto* b=new QToolButton(this);b->setText(text);b->setToolTip(tip);b->setCursor(Qt::PointingHandCursor);b->setStyleSheet(QString("QToolButton{background:%1;color:%2;border:0;padding:2px;} QToolButton:hover{background:%3;} QToolButton:disabled{color:%4;}").arg(css(button),css(fg),css(mix(button,palette().color(QPalette::Highlight),.32)),css(mix(fg,bg,.55))));return b;}
 void place(QWidget* w,int x,int y,int width,int height){double sx=this->width()/650.0,sy=this->height()/680.0;w->setGeometry(qRound(x*sx),qRound(y*sy),qRound(width*sx),qRound(height*sy));}
 void fontPixels(QWidget* w,int size){auto f=w->font();f.setPixelSize(std::max(9,qRound(size*std::min(width()/650.,height()/680.))));w->setFont(f);}
 void arrange(){if(!initialized)return;place(search,43,22,564,40);place(heading,53,88,280,31);place(counter,334,88,80,31);place(prev,419,91,34,29);place(next,456,91,34,29);place(toggle,496,91,112,29);
  const int cols=gridColumns(),rows=gridRows();const int left=qRound(width()*43./650.),top=qRound(height()*139./680.);const int cw=qRound(width()*546./650.)/cols,ch=qRound(height()*(expanded()?425.:255.)/680.)/rows;
  for(int i=0;i<tiles.size();++i){tiles.at(i)->setGeometry(left+(i%cols)*cw,top+(i/cols)*ch,cw,ch);tiles.at(i)->setIconSize(QSize(tileIcon,tileIcon));fontPixels(tiles.at(i),14);}
  place(appScroll,600,139,15,expanded()?425:255);
  place(empty,43,215,550,42);place(recHeading,53,462,500,30);place(line,48,495,554,1);for(int i=0;i<recTiles.size();++i){place(recTiles.at(i),43+(i%2)*282,501+(i/2)*46,282,42);recTiles.at(i)->setIconSize(QSize(qRound(23*width()/650.),qRound(23*width()/650.)));fontPixels(recTiles.at(i),14);}
  place(footer,0,612,650,68);footer->lower();place(user,48,629,340,34);place(settings,507,629,42,34);place(power,560,629,42,34);for(auto* w:QList<QWidget*>{search,heading,counter,recHeading,user,prev,next,toggle,empty})fontPixels(w,w==search?17:w==heading||w==recHeading?19:14);QPainterPath path;path.addRoundedRect(QRectF(rect()),12,12);setMask(QRegion(path.toFillPolygon().toPolygon()));}
protected:
 void resizeEvent(QResizeEvent* e)override{QWidget::resizeEvent(e);if(initialized)refresh();}
 void keyPressEvent(QKeyEvent* e)override{if(e->key()==Qt::Key_Escape){close();return;}if(e->key()==Qt::Key_PageDown||e->key()==Qt::Key_PageUp){selectApplicationPage(e->key()==Qt::Key_PageDown?1:-1);return;}QWidget::keyPressEvent(e);}
 void routeWheel(QWheelEvent* e,bool categoriesOnly){
  if(categoriesOnly!=wheelOnCategories||e->phase()==Qt::ScrollBegin){wheelRemainder=0;pixelRemainder=0;wheelOnCategories=categoriesOnly;}
  auto pixels=e->pixelDelta();auto angles=e->angleDelta();
  int delta=angles.y()?angles.y():angles.x();
  int steps=0;
  if(!pixels.isNull()) {pixelRemainder+=pixels.y()?pixels.y():pixels.x();steps=pixelRemainder/45;pixelRemainder%=45;}
  else if(delta){wheelRemainder+=delta;steps=wheelRemainder/120;wheelRemainder%=120;}
  if(steps){
   const int direction=steps<0?1:-1;
   for(int i=0;i<std::min(12,std::abs(steps));++i){
    if(categoriesOnly&&!expanded()&&!groups.isEmpty()){category=std::clamp(category+direction,0,int(groups.size())-1);page=0;refresh();}
    else selectApplicationPage(direction);
   }
  }
  if(e->phase()==Qt::ScrollEnd){wheelRemainder=0;pixelRemainder=0;}
  e->accept();
 }
 void wheelEvent(QWheelEvent* e)override{routeWheel(e,false);}
 bool eventFilter(QObject* o,QEvent* e)override{if(e->type()==QEvent::Wheel){routeWheel(static_cast<QWheelEvent*>(e),o==heading||o==counter||o==prev||o==next);return true;}if(e->type()==QEvent::KeyPress){auto* k=static_cast<QKeyEvent*>(e);if(k->key()==Qt::Key_Escape){close();return true;}if(k->key()==Qt::Key_PageDown||k->key()==Qt::Key_PageUp){selectApplicationPage(k->key()==Qt::Key_PageDown?1:-1);return true;}if(o==search&&k->key()==Qt::Key_Down&&!tiles.isEmpty()&&tiles.first()->isVisible()){tiles.first()->setFocus();return true;}int i=-1;for(int n=0;n<tiles.size();++n)if(tiles.at(n)==o){i=n;break;}if(i>=0){int delta=0;switch(k->key()){case Qt::Key_Left:delta=-1;break;case Qt::Key_Right:delta=1;break;case Qt::Key_Up:delta=-gridColumns();break;case Qt::Key_Down:delta=gridColumns();break;case Qt::Key_Return:case Qt::Key_Enter:tiles.at(i)->click();return true;default:break;}if(delta){int j=i+delta;if(j>=0&&j<tiles.size()&&tiles.at(j)->isVisible())tiles.at(j)->setFocus();else if(j<0)search->setFocus();return true;}}}return QWidget::eventFilter(o,e);}
public:
 StartPopup(QList<Group> g,QJsonObject t,const QPalette& pal,QString tp,QString xp):QWidget(nullptr,Qt::Popup|Qt::FramelessWindowHint),groups(std::move(g)),cfg(std::move(t)),themePath(std::move(tp)),xml(std::move(xp)){
  setPalette(pal);setAutoFillBackground(true);bg=pal.color(QPalette::Window);fg=pal.color(QPalette::WindowText);button=pal.color(QPalette::Button);foot=mix(bg,fg,.09);
  auto win=cfg.value("window").toObject();tileIcon=std::clamp(win.value("icon_size").toInt(42),16,96);
  for(const auto& group:groups)for(const auto& a:group.apps)appendUnique(all,a);std::sort(all.begin(),all.end(),[](const App& a,const App& b){return QString::localeAwareCompare(a.name,b.name)<0;});
  QList<App> favorites;for(const auto& group:groups)if(group.id=="Favorites")for(const auto& a:group.apps)appendUnique(favorites,a);
  // Explicit user shortcuts are merged with the XDG Favorites category; resolve gtk-launch natively.
  for(auto v:cfg.value("favorites").toArray()){auto f=v.toObject();auto exec=f.value("exec").toString(),name=f.value("name").toString();auto parts=QProcess::splitCommand(exec);QString id=parts.size()>1&&parts.first()=="gtk-launch"?parts.at(1):name;if(!id.endsWith(".desktop"))id+=".desktop";bool found=false;for(const auto& a:all)if(a.id==id||a.exec==exec){appendUnique(favorites,a);found=true;break;}if(!found&&!parts.isEmpty()&&parts.first()!="gtk-launch"&&!QStandardPaths::findExecutable(parts.first()).isEmpty())appendUnique(favorites,App{{},name,f.value("icon").toString(),exec,{},{},{},{},false});}
  for(int i=groups.size()-1;i>=0;--i)if(groups.at(i).id=="Favorites")groups.removeAt(i);groups.prepend(Group{"Favorites",luvarek::menu::tr("favorites"),"favorites-leaf",favorites});for(const auto& a:favorites)appendUnique(all,a);
  recommend(luvarek::menu::tr("browser"),"web-browser",{"defaultbrowser","x-www-browser","firefox"},{"firefox","browser"});recommend(luvarek::menu::tr("terminal"),"utilities-terminal",{"x-terminal-emulator","essora-term","lxterminal","xterm"},{"terminal","essoraterm"});recommend("ROX-Filer2-Qt","system-file-manager",{"rox-filer2-qt"},{"rox-filer2-qt"});recommend(luvarek::menu::tr("settings"),"preferences-system-essora",{"luvarek-config","essora-system-center","essora-control-center"},{"essora-system-center","essora-control-center","essora-settings"});
  // Until the Luvarek settings center exists, expose the native Run dialog as a real fourth shortcut.
  if(recs.size()<4)recs<<App{{},luvarek::menu::tr("run"),"system-run",luvarek::sibling("luvarek-run"),{},{},{},{},false};
  search=new QLineEdit(this);search->setObjectName("menuSearch");search->setPlaceholderText(luvarek::menu::tr("search"));search->setClearButtonEnabled(true);search->addAction(safeIcon("edit-find",QStyle::SP_FileDialogContentsView),QLineEdit::LeadingPosition);search->setStyleSheet(QString("QLineEdit{background:%1;color:%2;border:0;padding:0 9px;selection-background-color:%3;}").arg(css(button),css(fg),css(pal.color(QPalette::Highlight))));search->installEventFilter(this);
  appScroll=new QScrollBar(Qt::Vertical,this);appScroll->setObjectName("applicationScroll");appScroll->setAccessibleName(luvarek::menu::tr("apps"));appScroll->setSingleStep(1);appScroll->setPageStep(1);connect(appScroll,&QScrollBar::valueChanged,this,[this](int n){if(n!=page){page=n;refresh();}});
  heading=new QLabel(this);heading->setObjectName("categoryHeading");counter=new QLabel(this);counter->setObjectName("categoryCounter");counter->setAlignment(Qt::AlignCenter);prev=control("‹",luvarek::menu::tr("apps"));next=control("›",luvarek::menu::tr("apps"));toggle=control("",luvarek::menu::tr("all"));recHeading=new QLabel(luvarek::menu::tr("recommended"),this);line=new QLabel(this);line->setStyleSheet("background:"+css(mix(bg,fg,.25)));empty=new QLabel(luvarek::menu::tr("empty"),this);empty->setAlignment(Qt::AlignCenter);
  footer=new QLabel(this);footer->setStyleSheet("background:"+css(foot));user=new QLabel(this);user->setText(qEnvironmentVariable("USER",QFileInfo(QDir::homePath()).fileName()));user->setIndent(42);auto* avatar=new QLabel(user);avatar->setPixmap(safeIcon("favorites-leaf").pixmap(30,30));avatar->setGeometry(0,2,34,32);
  settings=control("",luvarek::menu::tr("settings"));settings->setIcon(safeIcon("preferences-system-essora",QStyle::SP_FileDialogDetailedView));power=control("",luvarek::menu::tr("logout"));power->setIcon(safeIcon("system-shutdown",QStyle::SP_DialogCloseButton));for(auto* b:{settings,power}){b->setIconSize(QSize(22,22));b->setStyleSheet(QString("QToolButton{background:transparent;border:0;}QToolButton:hover{background:%1;border-radius:5px;}").arg(css(mix(foot,fg,.15))));}
  for(int i=0;i<30;++i){auto* b=new Tile(false,this);b->setObjectName(QString("applicationCard%1").arg(i));tiles<<b;b->setContextMenuPolicy(Qt::CustomContextMenu);connect(b,&QWidget::customContextMenuRequested,this,[this,b,i](const QPoint& pos){int n=page*countPerPage()+i;if(n<shown.size())panelLaunchers::appMenu(this,shown.at(n),b->mapToGlobal(pos));});b->installEventFilter(this);connect(b,&QAbstractButton::clicked,this,[this,i]{int index=page*countPerPage()+i;if(index<shown.size())activate(shown.at(index));});}for(int i=0;i<4;++i){auto* b=new Tile(true,this);recTiles<<b;b->setContextMenuPolicy(Qt::CustomContextMenu);connect(b,&QWidget::customContextMenuRequested,this,[this,b,i](const QPoint& pos){if(i<recs.size())panelLaunchers::appMenu(this,recs.at(i),b->mapToGlobal(pos));});connect(b,&QAbstractButton::clicked,this,[this,i]{if(i<recs.size())activate(recs.at(i));});}
  connect(prev,&QToolButton::clicked,this,[this]{selectPage(-1);});connect(next,&QToolButton::clicked,this,[this]{selectPage(1);});connect(toggle,&QToolButton::clicked,this,[this]{if(expanded()){allMode=false;search->clear();}else allMode=true;page=0;refresh();search->setFocus();});connect(search,&QLineEdit::textChanged,this,[this]{page=0;refresh();});connect(search,&QLineEdit::returnPressed,this,[this]{int i=page*countPerPage();if(i<shown.size())activate(shown.at(i));});connect(settings,&QToolButton::clicked,this,[this]{showOptions();});connect(power,&QToolButton::clicked,this,[this]{command("luvarek-logout");});
  // Every child (including the search clear button, footer and recommendations) routes wheel input.
  for(auto* child:findChildren<QWidget*>())child->installEventFilter(this);
  initialized=true;resize(std::clamp(win.value("width").toInt(650),320,1300),std::clamp(win.value("height").toInt(680),400,1100));refresh();arrange();
 }
 void openAt(QPoint p,bool above){auto* s=QGuiApplication::screenAt(p);if(!s)s=QGuiApplication::primaryScreen();if(s){auto r=s->geometry();resize(std::min(width(),r.width()),std::min(height(),r.height()));if(above)p.ry()-=height();p.setX(std::clamp(p.x(),r.left(),std::max(r.left(),r.right()-width()+1)));p.setY(std::clamp(p.y(),r.top(),std::max(r.top(),r.bottom()-height()+1)));}if(!isVisible()){bool changed=allMode||category!=0||page!=0;allMode=false;category=0;page=0;wheelRemainder=pixelRemainder=0;if(!search->text().isEmpty())search->clear();else if(changed)refresh();}move(p);show();raise();search->setFocus();}
};
}
QWidget* createStartPopup(QList<Group> groups,QJsonObject theme,const QPalette& palette,QString themePath,QString xml){return new StartPopup(std::move(groups),std::move(theme),palette,std::move(themePath),std::move(xml));}
void showStartPopup(QWidget* popup,QPoint anchor,bool above){static_cast<StartPopup*>(popup)->openAt(anchor,above);}
void openStartPopup(QList<Group> groups,QJsonObject theme,const QPalette& palette,QPoint anchor,bool above,QString themePath,QString xml){auto* p=createStartPopup(std::move(groups),std::move(theme),palette,std::move(themePath),std::move(xml));p->setAttribute(Qt::WA_DeleteOnClose);showStartPopup(p,anchor,above);}
}
