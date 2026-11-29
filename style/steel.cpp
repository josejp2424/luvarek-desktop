// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.hpp"
#include "inheritedpalette.hpp"
#include <QProxyStyle>
#include <QApplication>
#include <QStylePlugin>
#include <QStyleFactory>
#include <QTimer>
class SteelStyle final : public QProxyStyle {
public:
 QString variant;
 explicit SteelStyle(QString key="Luvarek-Steel-Green"):QProxyStyle(QStyleFactory::create("Fusion")),variant(key){setObjectName(key);}
 // dev27-fix2: as the application style (QT_STYLE_OVERRIDE of the session) every variant
 // follows the theme chosen now, not the one of the login, and keeps following it while the
 // program runs. Created by name for something else (a preview), it keeps its own palette.
 bool following=false;
 void polish(QApplication* app) override {QProxyStyle::polish(app);following=true;if(luvarek::hasInheritedRootPalette())return;luvarek::applyUserAppearance();luvarek::followAppearance();
  // Tie the deferred update to this style, not to the application lifetime.
  // A previous style must not overwrite a palette after QApplication::setStyle().
  QTimer::singleShot(0,this,[this,app]{
   if(qApp!=app||app->style()!=this||luvarek::hasInheritedRootPalette())return;
   const auto p=luvarek::currentPalette();if(app->palette()!=p)app->setPalette(p);
  });}
 QPalette standardPalette() const override {QPalette inherited;if(luvarek::inheritedRootPalette(inherited))return inherited;if(following)return luvarek::currentPalette();return variant=="Luvarek-External"?luvarek::externalPalette(luvarek::appearance()):variant=="Luvarek-Gtk"?luvarek::gtkPalette():variant=="Luvarek-Outline"?luvarek::outlinePalette():luvarek::steelPalette();}
 void polish(QPalette& palette) override {
  palette=standardPalette();QProxyStyle::polish(palette);
  // Keep literal inherited colours even if the base style adjusts the palette.
  luvarek::inheritedRootPalette(palette);
 }
};
class SteelPlugin final : public QStylePlugin {
 Q_OBJECT
 Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QStyleFactoryInterface" FILE "steel.json")
public:
 QStyle* create(const QString& key) override {if(key.compare("Luvarek-External",Qt::CaseInsensitive)==0)return new SteelStyle("Luvarek-External");if(key.compare("Luvarek-Gtk",Qt::CaseInsensitive)==0)return new SteelStyle("Luvarek-Gtk");if(key.compare("Luvarek-Outline",Qt::CaseInsensitive)==0)return new SteelStyle("Luvarek-Outline");
  return key.compare("Luvarek-Steel-Green",Qt::CaseInsensitive)==0?new SteelStyle:nullptr;}
};
#include "steel.moc"
