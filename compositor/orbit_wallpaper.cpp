// SPDX-License-Identifier: GPL-3.0-or-later
#include "orbit_wallpaper.hpp"
#include "../core/logoutbackground.hpp"
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <chrono>
#include <cstring>
bool readOrbitWallpaper(OrbitWallpaperImage& result,bool force){
    using Clock=std::chrono::steady_clock;
    static int argc=1;static char name[]="luvarek-compositor";static char* argv[]={name,nullptr};
    static QCoreApplication app(argc,argv);
    static auto next=Clock::time_point{};static QString previous;static bool first=true;
    const auto now=Clock::now();if(force){first=true;next={};}if(now<next)return false;next=now+std::chrono::seconds(1);
    const QString path=luvarek::desktopWallpaper();const QFileInfo info(path);
    const QString stamp=path+QLatin1Char('|')+QString::number(info.size())+QLatin1Char('|')+QString::number(info.lastModified().toMSecsSinceEpoch());
    if(!first&&stamp==previous)return false;
    first=false;previous=stamp;result={};
    if(path.isEmpty()||!info.isFile())return true;
    auto image=luvarek::logoutImage(path);if(image.isNull())return true;
    if(image.width()>2048||image.height()>2048)image=image.scaled(2048,2048,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    image=image.convertToFormat(QImage::Format_RGBA8888);
    result.width=image.width();result.height=image.height();result.rgba.resize(size_t(result.width)*result.height*4);
    for(int y=0;y<result.height;++y)std::memcpy(result.rgba.data()+size_t(y)*result.width*4,image.constScanLine(result.height-1-y),size_t(result.width)*4);
    return true;
}
