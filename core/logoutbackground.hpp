// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
#include <QLinearGradient>
#include <algorithm>

namespace luvarek {
// Read ROX's public persisted settings; no source or runtime dependency on its internals.
inline QString desktopWallpaper() {
    QSettings rox(QSettings::NativeFormat,QSettings::UserScope,"ROX-Filer2","rox-filer2-qt");
    rox.sync();
    if(rox.contains("desktop-shell/wallpaper")) return rox.value("desktop-shell/wallpaper").toString();
    QSettings legacy(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)+
        "/rox.sourceforge.net/ROX-Filer/desktop.conf",QSettings::IniFormat);
    return legacy.value("Desktop/Wallpaper").toString();
}
inline QString logoutWallpaper(const QString& mode,const QString& path) {
    if(mode=="desktop") return desktopWallpaper();
    if(mode=="custom") return path;
    return {};
}
// Decode at a bounded resolution, preserving aspect ratio; crop a central landscape strip.
inline QImage logoutImage(const QString& path) {
    if(path.isEmpty()||!QFileInfo(path).isFile()) return {};
    QImageReader reader(path); reader.setAutoTransform(true);
    const QSize size=reader.size();
    if(size.isValid()&&(size.width()>2560||size.height()>2560))
        reader.setScaledSize(size.scaled(2560,2560,Qt::KeepAspectRatio));
    return reader.read();
}
inline QImage softenLogoutImage(QImage image,bool blur) {
    if(blur&&!image.isNull()) {
        const QSize original=image.size();
        image=image.scaled(240,240,Qt::KeepAspectRatio,Qt::SmoothTransformation)
                   .scaled(original,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    }
    return image;
}
inline void paintLogoutPhoto(QPainter& p,const QRectF& area,const QImage& image,int darkness) {
    if(image.isNull()||area.isEmpty()) return;
    const qreal scale=std::max(area.width()/image.width(),area.height()/image.height());
    const QSizeF crop(area.width()/scale,area.height()/scale);
    const QRectF source((image.width()-crop.width())/2,(image.height()-crop.height())*.42,crop.width(),crop.height());
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(area,image,source);
    p.fillRect(area,QColor(0,0,0,std::clamp(darkness,0,80)*255/100));
    QLinearGradient fade(area.topLeft(),area.bottomLeft());
    fade.setColorAt(0,QColor(0,0,0,75));fade.setColorAt(.65,QColor(0,0,0,0));fade.setColorAt(1,QColor(0,0,0,80));
    p.fillRect(area,fade);
}
}
