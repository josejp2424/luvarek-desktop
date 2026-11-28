// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "widgetcolors.hpp"
#include <QtWidgets>
#include <QLocale>
#include "switch.hpp"
namespace luvarek {
// Same concept as the Essora desklet: independent colours and automatic defaults.
inline QString widgetColorText(int i) {
 static const char* const t[][10]={
 {"Colors","Text / labels","Clock","Date","Weather","CPU bar","RAM bar","Background","Divider","Reset colors"},
 {"Colores","Texto / etiquetas","Reloj","Fecha","Clima","Barra CPU","Barra RAM","Fondo","Separador","Restablecer colores"},
 {"Cores","Texto / rótulos","Relógio","Data","Clima","Barra CPU","Barra RAM","Fundo","Separador","Restaurar cores"},
 {"Couleurs","Texte / libellés","Horloge","Date","Météo","Barre CPU","Barre RAM","Arrière-plan","Séparateur","Réinitialiser les couleurs"},
 {"Farben","Text / Beschriftungen","Uhr","Datum","Wetter","CPU-Balken","RAM-Balken","Hintergrund","Trennlinie","Farben zurücksetzen"},
 {"Colori","Testo / etichette","Orologio","Data","Meteo","Barra CPU","Barra RAM","Sfondo","Separatore","Ripristina colori"},
 {"Colors","Text / etiquetes","Rellotge","Data","Temps","Barra CPU","Barra RAM","Fons","Separador","Restableix els colors"},
 {"Színek","Szöveg / címkék","Óra","Dátum","Időjárás","CPU-sáv","RAM-sáv","Háttér","Elválasztó","Színek visszaállítása"},
 {"Цвета","Текст / подписи","Часы","Дата","Погода","Шкала CPU","Шкала RAM","Фон","Разделитель","Сбросить цвета"},
 {"الألوان","النص / التسميات","الساعة","التاريخ","الطقس","شريط المعالج","شريط الذاكرة","الخلفية","الفاصل","إعادة ضبط الألوان"},
 {"色","テキスト / ラベル","時計","日付","天気","CPU バー","RAM バー","背景","区切り線","色をリセット"},
 {"颜色","文本 / 标签","时钟","日期","天气","CPU 条","RAM 条","背景","分隔线","重置颜色"}};
 static const QStringList langs={"en","es","pt","fr","de","it","ca","hu","ru","ar","ja","zh"};
 const int l=qMax(0,int(langs.indexOf(QLocale::system().name().left(2))));return QString::fromUtf8(t[l][i]);
}
class WidgetColorsEditor : public QWidget {
 WidgetColors colors;
 std::array<QPushButton*,8> buttons{};
 std::array<QCheckBox*,8> overrides{};
 void sync(int i) {
  auto* b=buttons[i]; const bool enabled=colors.custom[i].isValid();
  QSignalBlocker block(overrides[i]);overrides[i]->setChecked(enabled);b->setEnabled(enabled);
  QColor c=colors.color(i,palette(),false);QPixmap swatch(24,16);swatch.fill(c);b->setIcon(QIcon(swatch));b->setText(enabled?c.name().toUpper():QStringLiteral("—"));
 }
public:
 explicit WidgetColorsEditor(QWidget* parent=nullptr):QWidget(parent) {
  auto* grid=new QGridLayout(this);grid->setContentsMargins(0,0,0,0);grid->setColumnStretch(1,1);grid->setColumnStretch(3,1);
  for(int i=0;i<8;++i){auto* check=new Switch(widgetColorText(i+1));auto* b=new QPushButton;buttons[i]=b;overrides[i]=check;int row=i/2,col=(i%2)*2;grid->addWidget(check,row,col);grid->addWidget(b,row,col+1);
   connect(check,&QCheckBox::toggled,this,[this,i](bool on){colors.custom[i]=on?colors.color(i,palette(),false):QColor();sync(i);});
   connect(b,&QPushButton::clicked,this,[this,i]{const QColor c=QColorDialog::getColor(colors.custom[i],this,widgetColorText(i+1));if(c.isValid()){colors.custom[i]=c;sync(i);}});sync(i);
  }
  auto* reset=new QPushButton(widgetColorText(9));grid->addWidget(reset,4,0,1,4,Qt::AlignRight);connect(reset,&QPushButton::clicked,this,[this]{colors=WidgetColors{};for(int i=0;i<8;++i)sync(i);});
 }
 void load(const QSettings& s){colors=WidgetColors::read(s);for(int i=0;i<8;++i)sync(i);}
 void save(QSettings& s)const{colors.save(s);}
};
}
