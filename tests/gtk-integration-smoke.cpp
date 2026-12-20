// SPDX-License-Identifier: GPL-3.0-or-later
#include "gtkintegration.hpp"
#include "appearance.hpp"
#include <QApplication>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QIcon>
#include <QFileInfo>
static QByteArray read(const QString& p){QFile f(p);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
static bool write(const QString& p,const QByteArray& b){QDir().mkpath(QFileInfo(p).absolutePath());QFile f(p);return f.open(QIODevice::WriteOnly)&&f.write(b)==b.size();}
int main(int argc,char** argv){
 QTemporaryDir t;if(!t.isValid())return 1;qputenv("HOME",t.path().toUtf8());qputenv("XDG_CONFIG_HOME",(t.path()+"/config").toUtf8());QApplication app(argc,argv);
 auto c=t.path()+"/config";auto gtk3=c+"/gtk-3.0/settings.ini",gtk4=c+"/gtk-4.0/settings.ini",gtk2=t.path()+"/.gtkrc-2.0",xs=c+"/xsettingsd/xsettingsd.conf";
 if(!write(gtk3,"# user comment\n[Settings]\ngtk-theme-name=Old\ngtk-xft-dpi=98304\n[Other]\nkeep=yes\n")||!write(gtk2,"include \"custom.rc\"\n")||!write(xs,"Xft/Antialias 1\n"))return 2;
 luvarek::GtkPreferences p;p.theme="Example Dark";p.icons="Neon-Luvarek";p.cursor="Test";p.font="Sans 11";p.cursorSize=32;p.animations=false;p.sync=false;p.xsettings=true;
 if(!p.write()||QFileInfo::exists(gtk4))return 3;p.sync=true;if(!p.write())return 4;
 QSettings g(gtk3,QSettings::IniFormat),g4(gtk4,QSettings::IniFormat);
 if(g.value("Settings/gtk-theme-name").toString()!=p.theme||g.value("Settings/gtk-xft-dpi").toInt()!=98304||g.value("Other/keep").toString()!="yes"||g4.value("Settings/gtk-cursor-theme-size").toInt()!=32)return 5;
 if(!read(gtk2).contains("include \"custom.rc\"")||!read(gtk2).contains("gtk-icon-theme-name = \"Neon-Luvarek\"")||!read(xs).contains("Xft/Antialias 1")||!read(xs).contains("Gtk/EnableAnimations 0"))return 6;
 auto before=read(gtk3);if(!p.write()||read(gtk3)!=before)return 7;
 qputenv("LUVAREK_GTK_PALETTE","{\"theme_bg_color\":\"#123456\",\"theme_selected_bg_color\":\"#a1c124\"}");auto colors=luvarek::gtkPalette();if(colors.color(QPalette::Window)!=QColor("#123456")||colors.color(QPalette::Highlight)!=QColor("#a1c124"))return 8;
 const auto root=t.path()+"/custom-cursors";QDir().mkpath(root+"/TestCustom/cursors");QDir().mkpath(root+"/Luvarek-Essence-Forest/cursors");QDir().mkpath(root+"/NotACursor");QDir().mkpath(t.path()+"/.icons/LocalCursor/cursors");qputenv("XCURSOR_PATH",root.toUtf8());auto themes=luvarek::installedCursorThemes();if(!themes.contains("TestCustom")||!themes.contains("LocalCursor")||themes.contains("NotACursor"))return 9;
 auto loaded=luvarek::GtkPreferences::read();if(loaded.cursor!="Test"||loaded.cursorSize!=32)return 10;
 // A fresh profile uses Forest when available, but a saved GTK cursor must survive.
 if(!QFile::remove(gtk3))return 11;
 if(luvarek::GtkPreferences::read().cursor!="Luvarek-Essence-Forest")return 12;
 return 0;
}
