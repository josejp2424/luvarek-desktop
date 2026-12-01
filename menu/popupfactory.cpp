// SPDX-License-Identifier: GPL-3.0-or-later
#include "popupfactory.hpp"
#include "startpopup.hpp"
#include "compactpopup.hpp"
#include "core.hpp"
#include "../core/i18n.hpp"
#include "panellaunchers.hpp"
#include "appearance.hpp"
#include <QApplication>
#include <QPalette>
#include <QIcon>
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
#include <QAction>
#include <QHash>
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
#include <QShowEvent>
#include <QHideEvent>
#include <QLocale>
#include <QFrame>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QStyle>
#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <QDir>
#include <algorithm>
using namespace luvarek::menu;
namespace {
QColor color(QString s){if(s.startsWith("rgba(")){auto v=s.mid(5,s.size()-6).split(',');if(v.size()==4){QColor c(v[0].toInt(),v[1].toInt(),v[2].toInt());c.setAlphaF(std::clamp(v[3].toDouble(),0.,1.));return c;}}return QColor(s);}
void applyColors(QWidget& w,const QJsonObject& t){auto c=t.value("colors").toObject();if(t.value("follow_qt_theme").toBool(true)||c.value("use_gtk_theme").toBool(true))return;auto p=w.palette();for(auto pair: {std::pair{QPalette::Window,"background"},std::pair{QPalette::Base,"categories_background"},std::pair{QPalette::WindowText,"text_normal"},std::pair{QPalette::Text,"text_normal"},std::pair{QPalette::Button,"button_normal_background"},std::pair{QPalette::ButtonText,"button_text"},std::pair{QPalette::Highlight,"selected_background"},std::pair{QPalette::HighlightedText,"selected_text"}}){auto v=color(c.value(pair.second).toString());if(v.isValid()){v.setAlpha(255);p.setColor(pair.first,v);}}w.setPalette(p);}
// A regular item-view delegate, not a widget per app. The icon remains beside
// its text, while the view wraps the horizontal rows into columns.
class PanoramicDelegate final : public QStyledItemDelegate {
public:
 using QStyledItemDelegate::QStyledItemDelegate;
 void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const override {
  QStyleOptionViewItem opt(option);initStyleOption(&opt,index);
  opt.decorationPosition=QStyleOptionViewItem::Left;
  opt.decorationAlignment=Qt::AlignVCenter|Qt::AlignLeft;
  opt.displayAlignment=Qt::AlignVCenter|Qt::AlignLeft;
  opt.textElideMode=Qt::ElideRight;opt.features.setFlag(QStyleOptionViewItem::WrapText,false);
  const auto* style=opt.widget?opt.widget->style():QApplication::style();
  style->drawControl(QStyle::CE_ItemViewItem,&opt,painter,opt.widget);
 }
};
class Popup final: public QWidget{
 QLineEdit* search; QListWidget *categories,*apps,*recommended=nullptr; QLabel* heading; QList<Group> groups; QList<App> all,favs,shown,recs; QJsonObject cfg; QString mode; bool grid=false,windows=false,showFavorites=true,panoramic=false; QTimer* clockTimer=nullptr; QLabel *clockLabel=nullptr,*dateLabel=nullptr; QHash<QString,QIcon> cachedIcons;
 void activate(const App& a){if(!isVisible())return;if(launch(a))close();else QMessageBox::warning(this,"Luvarek",luvarek::menu::tr("error")+"\n"+a.name);}
 void fill(QListWidget* list,const QList<App>& items){list->clear();for(const auto& a:items){auto it=cachedIcons.constFind(a.icon);if(it==cachedIcons.cend()){cachedIcons.insert(a.icon,icon(a.icon));it=cachedIcons.constFind(a.icon);}auto* item=new QListWidgetItem(it.value(),a.name,list);item->setToolTip(a.comment);}}
 void refresh(){auto s=normalize(search->text().trimmed());shown.clear();int index=categories->currentRow();QList<App> source=!s.isEmpty()||index==0?all:(showFavorites&&index==1)?favs:groups.value(index-(showFavorites?2:1)).apps;for(const auto& a:source)if(s.isEmpty()||normalize(a.name+" "+a.comment).contains(s))shown<<a;heading->setText(!s.isEmpty()?luvarek::menu::tr("apps"):categories->currentItem()?categories->currentItem()->text():luvarek::menu::tr("all"));fill(apps,shown);if(!shown.isEmpty())apps->setCurrentRow(0);}
 void action(const QString& executable,const QStringList& args={}){if(QProcess::startDetached(executable,args))close();else QMessageBox::warning(this,"Luvarek",luvarek::menu::tr("error"));}
 void updateClock(){if(!clockLabel)return;const auto now=QDateTime::currentDateTime();clockLabel->setText(QLocale().toString(now.time(),QLocale::ShortFormat));dateLabel->setText(QLocale().toString(now.date(),"dddd d MMMM"));}
 void refreshMenu(){const auto p=pos();QProcess::startDetached(luvarek::sibling("luvarek-menu"),{"--refresh","--at",QString::number(p.x()),QString::number(p.y())});close();}
protected:
 void showEvent(QShowEvent* e) override {QWidget::showEvent(e);if(clockTimer){updateClock();clockTimer->start();}}
 void hideEvent(QHideEvent* e) override {if(clockTimer)clockTimer->stop();QWidget::hideEvent(e);}
 bool eventFilter(QObject* o,QEvent* e) override {if(windows&&o==categories->viewport()&&e->type()==QEvent::Wheel){auto* wheel=static_cast<QWheelEvent*>(e);auto* scroll=categories->horizontalScrollBar();scroll->setValue(scroll->value()-wheel->angleDelta().y()/2-wheel->angleDelta().x()/2);return true;}return QWidget::eventFilter(o,e);}
 void keyPressEvent(QKeyEvent* e) override{if(e->key()==Qt::Key_Escape)close();else QWidget::keyPressEvent(e);}
public:
 Popup(QList<Group> g,QJsonObject t):QWidget(nullptr,Qt::Popup|Qt::FramelessWindowHint),groups(std::move(g)),cfg(std::move(t)){
  setAutoFillBackground(true);applyColors(*this,cfg);auto win=cfg.value("window").toObject();mode=cfg.value("layout").toObject().value("mode").toString("grid");windows=mode=="win11"||mode=="windows10"||mode=="win10"||mode=="windows";panoramic=mode=="panorama";grid=windows||mode=="grid"||mode=="panorama-grid";
  QSet<QString> ids;for(const auto& group:groups)for(const auto& a:group.apps){auto id=a.id.isEmpty()?a.exec:a.id;if(!ids.contains(id)){ids.insert(id);all<<a;}}std::sort(all.begin(),all.end(),[](const App& a,const App& b){return QString::localeAwareCompare(a.name,b.name)<0;});
  for(auto v:cfg.value("favorites").toArray()){auto f=v.toObject();auto exec=f.value("exec").toString(),n=f.value("name").toString();bool found=false;for(const auto& a:all)if(a.id==n+".desktop"||a.id==n||a.exec==exec){favs<<a;found=true;break;}if(!found&&!exec.isEmpty()&& !exec.startsWith("gtk-launch"))favs<<App{{},n,f.value("icon").toString(),exec,{},{},{},{},false};}
  for(const auto& a:all)if(a.categories.contains("Favorites")&&!std::any_of(favs.begin(),favs.end(),[&](const App& b){return b.exec==a.exec;}))favs<<a;
  if(panoramic){
   for(int i=groups.size()-1;i>=0;--i)if(groups.at(i).id=="Favorites"){
    for(const auto& a:groups.at(i).apps)if(std::none_of(favs.begin(),favs.end(),[&](const App& b){return b.id==a.id||b.exec==a.exec;}))favs<<a;
    groups.removeAt(i);
   }
  }
  if(favs.isEmpty())for(const auto& a:all){if(a.id.contains("firefox")||a.id.contains("rox-filer")||a.id.contains("terminal"))favs<<a;if(favs.size()>=6)break;}
  auto* outer=new QVBoxLayout(this);outer->setContentsMargins(panoramic?0:12,panoramic?0:12,panoramic?0:12,panoramic?0:10);outer->setSpacing(panoramic?0:8);search=new QLineEdit;search->setPlaceholderText(luvarek::menu::tr("search"));search->setClearButtonEnabled(true);search->setMinimumHeight(34);if(!panoramic&&win.value("search_bar_position").toString()!="bottom")outer->addWidget(search);
  if(!panoramic&&!win.value("hide_header").toBool()){auto* brand=new QLabel("L U V A R E K");auto f=brand->font();f.setBold(true);brand->setFont(f);outer->addWidget(brand);}
  auto* body=new QHBoxLayout;body->setSpacing(panoramic?0:6);categories=new QListWidget;categories->setObjectName("menuCategories");categories->setSpacing(2);const int categorySize=std::clamp(win.value("category_icon_size").toInt(20),16,64);categories->setIconSize(QSize(categorySize,categorySize));categories->addItem(new QListWidgetItem(icon("view-app-grid"),luvarek::menu::tr("all")));showFavorites=(mode!="panorama"&&mode!="panorama-grid")||!win.value("hide_favorites").toBool();if(showFavorites)categories->addItem(new QListWidgetItem(icon("starred"),luvarek::menu::tr("favorites")));for(const auto& g:groups)categories->addItem(new QListWidgetItem(icon(g.icon),g.name));
  if(windows){categories->setViewMode(QListView::IconMode);categories->setFlow(QListView::LeftToRight);categories->setWrapping(false);categories->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);categories->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);categories->setFixedHeight(std::max(66,categorySize+36));categories->setGridSize(QSize(std::max(104,categorySize+22),categorySize+26));categories->viewport()->installEventFilter(this);outer->addWidget(categories);}else if(panoramic){
   auto* left=new QWidget;left->setObjectName("panoramicCategories");left->setAutoFillBackground(true);auto side=palette();side.setColor(QPalette::Window,side.color(QPalette::Base));left->setPalette(side);
   left->setMinimumWidth(132);left->setMaximumWidth(170);auto* col=new QVBoxLayout(left);col->setContentsMargins(10,12,10,10);col->setSpacing(16);
   auto* brand=new QLabel("Luvarek");auto font=brand->font();font.setPointSize(font.pointSize()+3);brand->setFont(font);col->addWidget(brand);
   categories->setFrameShape(QFrame::NoFrame);categories->setUniformItemSizes(true);col->addWidget(categories,1);body->addWidget(left);
  }else{categories->setMinimumWidth(132);categories->setMaximumWidth(mode=="compact"?145:190);body->addWidget(categories);}
  auto* column=new QVBoxLayout;heading=new QLabel(this);auto hf=heading->font();hf.setBold(true);heading->setFont(hf);if(!panoramic)column->addWidget(heading);else heading->hide();apps=new QListWidget;apps->setObjectName("menuApplications");apps->setSpacing(3);int is=std::clamp(win.value("icon_size").toInt(32),16,96);apps->setIconSize(QSize(is,is));apps->setUniformItemSizes(true);apps->setWordWrap(true);if(panoramic){
   apps->setFrameShape(QFrame::NoFrame);apps->setPalette([&]{auto p=palette();p.setColor(QPalette::Base,p.color(QPalette::Window));return p;}());
   apps->setViewMode(QListView::ListMode);apps->setFlow(QListView::LeftToRight);apps->setWrapping(true);apps->setResizeMode(QListView::Adjust);apps->setMovement(QListView::Static);apps->setWordWrap(false);apps->setSpacing(2);apps->setGridSize(QSize(std::max(190,is+150),std::max(42,is+12)));apps->setItemDelegate(new PanoramicDelegate(apps));apps->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
   column->setContentsMargins(12,26,12,10);
  }else if(grid){apps->setViewMode(QListView::IconMode);apps->setResizeMode(QListView::Adjust);apps->setMovement(QListView::Static);apps->setGridSize(QSize(std::max(92,is+40),is+44));}column->addWidget(apps,1);body->addLayout(column,1);
  if(panoramic){
   auto* side=new QWidget;side->setObjectName("panoramicSidebar");side->setAutoFillBackground(true);auto pal=palette();pal.setColor(QPalette::Window,pal.color(QPalette::Base));side->setPalette(pal);side->setMinimumWidth(174);side->setMaximumWidth(210);
   auto* right=new QVBoxLayout(side);right->setContentsMargins(12,12,12,12);right->setSpacing(10);right->addWidget(search);search->setObjectName("panoramicSearch");
   auto* profile=new QLabel;profile->setObjectName("panoramicProfile");profile->setAlignment(Qt::AlignCenter);
   const int avatarSize=std::clamp(win.value("profile_pic_size").toInt(64),40,96);QPixmap avatar(QDir::homePath()+"/.face");if(avatar.isNull())avatar=icon("user-identity").pixmap(avatarSize,avatarSize);
   if(avatar.isNull())avatar=style()->standardIcon(QStyle::SP_DirHomeIcon).pixmap(avatarSize,avatarSize);
   profile->setPixmap(avatar.scaled(avatarSize,avatarSize,Qt::KeepAspectRatio,Qt::SmoothTransformation));right->addWidget(profile);
   auto* user=new QLabel(qEnvironmentVariable("USER",QFileInfo(QDir::homePath()).fileName()));user->setAlignment(Qt::AlignCenter);right->addWidget(user);
   auto* actions=new QHBoxLayout;actions->addStretch();
   auto addAction=[&](const QString& text,const QString& iconName,QStyle::StandardPixmap fallback,const QString& command,const QStringList& args=QStringList{}){
    auto* button=new QToolButton;auto image=luvarek::menu::findIcon(iconName);if(image.isNull())image=style()->standardIcon(fallback);button->setIcon(image);button->setIconSize(QSize(19,19));button->setAutoRaise(true);button->setToolTip(text);button->setAccessibleName(text);actions->addWidget(button);connect(button,&QToolButton::clicked,this,[this,command,args]{action(command,args);});
   };
   addAction(luvarek::ltr("Lock the screen"),"system-lock-screen",QStyle::SP_DialogCloseButton,luvarek::sibling("luvarek-settingsd"),{"--lock"});
   addAction(luvarek::menu::tr("settings"),"preferences-system",QStyle::SP_FileDialogDetailedView,luvarek::sibling("luvarek-config"));
   addAction(luvarek::menu::tr("logout"),"system-shutdown",QStyle::SP_DialogCloseButton,luvarek::sibling("luvarek-logout"));actions->addStretch();right->addLayout(actions);
   auto divider=[right]{auto* line=new QFrame;line->setFrameShape(QFrame::HLine);line->setFrameShadow(QFrame::Plain);right->addWidget(line);};divider();
   clockLabel=new QLabel;clockLabel->setObjectName("panoramicClock");clockLabel->setAlignment(Qt::AlignCenter);auto clockFont=clockLabel->font();clockFont.setPointSize(clockFont.pointSize()+9);clockLabel->setFont(clockFont);right->addWidget(clockLabel);
   dateLabel=new QLabel;dateLabel->setObjectName("panoramicDate");dateLabel->setAlignment(Qt::AlignCenter);dateLabel->setWordWrap(true);right->addWidget(dateLabel);clockTimer=new QTimer(this);clockTimer->setInterval(10000);clockTimer->setObjectName("panoramicClockTimer");connect(clockTimer,&QTimer::timeout,this,[this]{updateClock();});updateClock();divider();
   if(!win.value("hide_places").toBool()){
    right->addWidget(new QLabel(luvarek::ltr("Places")));auto* places=new QListWidget;places->setObjectName("panoramaPlaces");places->setFrameShape(QFrame::NoFrame);places->setIconSize(QSize(std::min(categorySize,24),std::min(categorySize,24)));places->setSpacing(2);
    auto addPlace=[places](const QString& label,const QString& iconName,const QString& path){if(path.isEmpty()||!QFileInfo(path).isDir())return;auto* item=new QListWidgetItem(icon(iconName),label,places);item->setData(Qt::UserRole,path);item->setToolTip(path);};
    addPlace(luvarek::ltr("Home"),"user-home",QDir::homePath());addPlace(luvarek::ltr("Downloads"),"folder-download",QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));addPlace(luvarek::ltr("Documents"),"folder-documents",QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    connect(places,&QListWidget::itemClicked,this,[this](QListWidgetItem* item){if(QProcess::startDetached(luvarek::roxExecutable(),{item->data(Qt::UserRole).toString()}))close();});right->addWidget(places,1);
   }else right->addStretch();
   side->setContextMenuPolicy(Qt::CustomContextMenu);connect(side,&QWidget::customContextMenuRequested,this,[this,side](const QPoint& pos){QMenu menu;menu.addAction(luvarek::menu::tr("run"),this,[this]{action(luvarek::sibling("luvarek-run"));});menu.addAction(luvarek::menu::tr("refresh"),this,[this]{refreshMenu();});menu.exec(side->mapToGlobal(pos));});body->addWidget(side);
  }else if(mode=="panorama-grid"&&!win.value("hide_places").toBool()){
   auto* places=new QListWidget;places->setObjectName("panoramaPlaces");places->setMinimumWidth(120);places->setMaximumWidth(160);places->setSpacing(3);places->setIconSize(QSize(categorySize,categorySize));
   auto addPlace=[places](const QString& label,const QString& iconName,const QString& path){if(path.isEmpty()||!QFileInfo(path).isDir())return;auto* item=new QListWidgetItem(icon(iconName),label,places);item->setData(Qt::UserRole,path);item->setToolTip(path);};
   addPlace(luvarek::ltr("Home"),"user-home",QDir::homePath());
   addPlace(luvarek::ltr("Desktop"),"user-desktop",QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
   addPlace(luvarek::ltr("Documents"),"folder-documents",QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
   addPlace(luvarek::ltr("Downloads"),"folder-download",QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
   addPlace(luvarek::ltr("Pictures"),"folder-pictures",QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
   connect(places,&QListWidget::itemClicked,this,[this](QListWidgetItem* item){if(QProcess::startDetached(luvarek::roxExecutable(),{item->data(Qt::UserRole).toString()}))close();});body->addWidget(places);
  }
  outer->addLayout(body,1);
  if(windows&&!win.value("hide_favorites").toBool()){auto* label=new QLabel(luvarek::menu::tr("recommended"));label->setFont(hf);outer->addWidget(label);recommended=new QListWidget;recommended->setViewMode(QListView::IconMode);recommended->setFlow(QListView::LeftToRight);recommended->setWrapping(false);const int ri=std::clamp(is/2,16,48);recommended->setGridSize(QSize(std::max(126,ri+45),ri+24));recommended->setIconSize(QSize(ri,ri));recommended->setFixedHeight(ri+37);for(const auto& token:QStringList{"firefox","terminal","rox-filer","settings"})for(const auto& a:all)if(a.id.contains(token,Qt::CaseInsensitive)){recs<<a;break;}fill(recommended,recs);outer->addWidget(recommended);connect(recommended,&QListWidget::itemClicked,this,[&](QListWidgetItem* i){activate(recs.at(recommended->row(i)));});}
  if(!panoramic&&win.value("search_bar_position").toString()=="bottom")outer->addWidget(search);
  if(!panoramic){auto* footer=new QHBoxLayout;auto* run=new QPushButton(icon("system-run"),luvarek::menu::tr("run"));auto* logout=new QPushButton(icon("system-log-out"),luvarek::menu::tr("logout"));auto* refreshButton=new QPushButton(icon("view-refresh"),luvarek::menu::tr("refresh"));footer->addWidget(run);footer->addWidget(refreshButton);footer->addStretch();footer->addWidget(logout);outer->addLayout(footer);connect(run,&QPushButton::clicked,this,[&]{action(luvarek::sibling("luvarek-run"));});connect(logout,&QPushButton::clicked,this,[&]{action("luvarek-logout");});connect(refreshButton,&QPushButton::clicked,this,[&]{auto p=pos();QProcess::startDetached(luvarek::sibling("luvarek-menu"),{"--refresh","--at",QString::number(p.x()),QString::number(p.y())});close();});}
  connect(categories,&QListWidget::currentRowChanged,this,[&]{refresh();});connect(search,&QLineEdit::textChanged,this,[&]{refresh();});connect(search,&QLineEdit::returnPressed,this,[&]{if(!shown.isEmpty())activate(shown.at(std::max(0,apps->currentRow())));});connect(apps,&QListWidget::itemClicked,this,[&](QListWidgetItem* i){activate(shown.at(apps->row(i)));});connect(apps,&QListWidget::itemActivated,this,[&](QListWidgetItem* i){if(isVisible())activate(shown.at(apps->row(i)));});apps->setContextMenuPolicy(Qt::CustomContextMenu);connect(apps,&QWidget::customContextMenuRequested,this,[this](const QPoint& pos){auto* item=apps->itemAt(pos);if(item)luvarek::panelLaunchers::appMenu(this,shown.at(apps->row(item)),apps->viewport()->mapToGlobal(pos));});if(recommended){recommended->setContextMenuPolicy(Qt::CustomContextMenu);connect(recommended,&QWidget::customContextMenuRequested,this,[this](const QPoint& pos){auto* item=recommended->itemAt(pos);if(item)luvarek::panelLaunchers::appMenu(this,recs.at(recommended->row(item)),recommended->viewport()->mapToGlobal(pos));});}categories->setCurrentRow((windows||panoramic)&&showFavorites&&!favs.isEmpty()?1:0);resize(std::clamp(win.value("width").toInt(650),300,1500),std::clamp(win.value("height").toInt(550),250,1200));
 }
 void openAt(QPoint p,bool above){auto* screen=QGuiApplication::screenAt(p);if(!screen)screen=QGuiApplication::primaryScreen();auto r=screen->geometry();resize(std::min(width(),r.width()),std::min(height(),r.height()));if(above)p.ry()-=height();p.setX(std::clamp(p.x(),r.left(),std::max(r.left(),r.right()-width()+1)));p.setY(std::clamp(p.y(),r.top(),std::max(r.top(),r.bottom()-height()+1)));move(p);show();search->setFocus();}
};
}
namespace luvarek::menu {
QWidget* createPopup(const QList<Group>& groups,const QJsonObject& t,const QString& themePath,const QString& xml){
    const auto mode=t.value("layout").toObject().value("mode").toString();
        if(mode=="cascade"||mode=="jgmenu") {
            auto menu=std::make_unique<QMenu>();applyColors(*menu,t);
            for(const auto& g:groups){auto* sub=menu->addMenu(icon(g.icon),g.name);QHash<QAction*,App> entries;for(const auto& a:g.apps){auto* action=sub->addAction(icon(a.icon),a.name,[a]{if(!launch(a))QMessageBox::warning(nullptr,"Luvarek",luvarek::menu::tr("error"));});entries.insert(action,a);}sub->setContextMenuPolicy(Qt::CustomContextMenu);QObject::connect(sub,&QWidget::customContextMenuRequested,sub,[sub,entries](const QPoint& pos){auto* action=sub->actionAt(pos);if(entries.contains(action))luvarek::panelLaunchers::appMenu(sub,entries.value(action),sub->mapToGlobal(pos));});}
            menu->addSeparator();menu->addAction(luvarek::menu::tr("run"),[]{QProcess::startDetached(luvarek::sibling("luvarek-run"),{});});menu->addAction(luvarek::menu::tr("logout"),[]{QProcess::startDetached("luvarek-logout",{});});return menu.release();
        }else if(mode=="luvarek-outline") {
            QWidget sample;applyColors(sample,t);return createCompactPopup(groups,t,sample.palette());
        }else if(mode=="win11") {
            QWidget sample;applyColors(sample,t);return createStartPopup(groups,t,sample.palette(),themePath,xml);
        }else return new Popup(groups,t);
}
void showPopup(QWidget* popup,const QString& mode,QPoint p,bool above){
    if(mode=="cascade"||mode=="jgmenu"){auto* m=static_cast<QMenu*>(popup);if(above)p.ry()-=m->sizeHint().height();m->popup(p);}
    else if(mode=="luvarek-outline")showCompactPopup(popup,p,above);
    else if(mode=="win11")showStartPopup(popup,p,above);
    else static_cast<Popup*>(popup)->openAt(p,above);
}
}
