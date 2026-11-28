// SPDX-License-Identifier: GPL-3.0-or-later
// Isolated, optional GTK3 palette probe: no GTK headers or link dependency.
#include <QCoreApplication>
#include <QLibrary>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QColor>
#include <cmath>
struct GdkRGBA { double red,green,blue,alpha; };
int main(int argc,char** argv){
 QCoreApplication app(argc,argv);
 QLibrary gtk("libgtk-3.so.0");if(!gtk.load())return 2;
 auto init=reinterpret_cast<int(*)(int*,char***)>(gtk.resolve("gtk_init_check"));
 auto window=reinterpret_cast<void*(*)(int)>(gtk.resolve("gtk_window_new"));
 auto context=reinterpret_cast<void*(*)(void*)>(gtk.resolve("gtk_widget_get_style_context"));
 auto lookup=reinterpret_cast<int(*)(void*,const char*,GdkRGBA*)>(gtk.resolve("gtk_style_context_lookup_color"));
 auto destroy=reinterpret_cast<void(*)(void*)>(gtk.resolve("gtk_widget_destroy"));
 if(!init||!window||!context||!lookup||!destroy||!init(nullptr,nullptr))return 2;
 auto* widget=window(0);if(!widget)return 2;auto* ctx=context(widget);if(!ctx){destroy(widget);return 2;}
 QJsonObject obj;
 for(const auto* key:{"theme_bg_color","theme_fg_color","theme_base_color","theme_text_color","theme_selected_bg_color","theme_selected_fg_color","theme_unfocused_bg_color","theme_unfocused_fg_color","borders","link_color","error_color","success_color","warning_color"}){
  GdkRGBA c{};if(lookup(ctx,key,&c)&&c.alpha>.5&&std::isfinite(c.red)&&std::isfinite(c.green)&&std::isfinite(c.blue))obj.insert(QString::fromLatin1(key),QColor::fromRgbF(qBound(0.,c.red,1.),qBound(0.,c.green,1.),qBound(0.,c.blue,1.)).name());
 }
 destroy(widget);if(obj.isEmpty())return 3;QTextStream(stdout)<<QJsonDocument(obj).toJson(QJsonDocument::Compact)<<Qt::endl;return 0;
}
