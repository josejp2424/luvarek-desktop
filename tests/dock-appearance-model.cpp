// SPDX-License-Identifier: GPL-3.0-or-later
#include "../core/docksettings.hpp"
#include "../panel/dockappearance.hpp"
#include "../panel/dockindicators.hpp"
#include <QApplication>
#include <QTemporaryDir>
#include <QImage>
#include <cstdlib>
#include <iostream>
#define CHECK(expr) do{if(!(expr)){std::cerr<<"FAIL: "<<#expr<<'\n';return EXIT_FAILURE;}}while(false)
int main(int argc,char **argv){
    QApplication app(argc,argv);QTemporaryDir dir;CHECK(dir.isValid());QSettings s(dir.filePath("panel.conf"),QSettings::IniFormat);
    const auto defaults=luvarek::DockSettings::read(s);
    CHECK(defaults.layout=="stack" && defaults.overflow=="nova" && defaults.metricsStyle=="marbles");
    CHECK(defaults.genesis && !defaults.workspaces && !defaults.appearance[0].background && defaults.appearance[0].frame);
    s.setValue("Dock/Presentation","free");CHECK(luvarek::DockSettings::read(s).appearance==defaults.appearance);
    s.clear();
    luvarek::DockSettings d;d.appearance[0].background=false;d.appearance[0].frame=false;d.appearance[1].frame=false;d.appearance[1].background=true;d.appearance[2].radius=23;d.appearance[3].frameColor="accent";d.metricsStyle="marbles";d.write(s);
    CHECK(luvarek::DockSettings::read(s)==d);
    s.setValue("Dock/Appearance/tray/Radius",999);s.setValue("Dock/Appearance/tray/BackgroundOpacity",-1);CHECK(luvarek::DockSettings::read(s).appearance[3].radius==40);CHECK(luvarek::DockSettings::read(s).appearance[3].backgroundOpacity==0);
    QPalette pal;pal.setColor(QPalette::Window,QColor(30,60,90));pal.setColor(QPalette::WindowText,QColor(240,240,240));
    QImage image(100,40,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);
    auto paint=[&](const luvarek::DockAppearance &a){QPainter p(&image);luvarek::dock::paintAppearance(p,QRectF(image.rect()),pal,a,true);};
    paint(d.appearance[1]);CHECK(image.pixelColor(50,20).alpha()>0);CHECK(image.pixelColor(0,0).alpha()==0);CHECK(image.pixelColor(50,20).blue()>=89);
    paint(d.appearance[0]);CHECK(image.pixelColor(50,20).alpha()==0);CHECK(image.pixelColor(50,0).alpha()==0);
    auto seam=d.appearance[2];seam.background=false;seam.frame=true;seam.radius=0;
    {QPainter p(&image);luvarek::dock::paintAppearance(p,QRectF(image.rect()),pal,seam,true,Qt::RightEdge);}
    CHECK(image.pixelColor(99,20).alpha()==0);CHECK(image.pixelColor(0,20).alpha()>0);CHECK(image.pixelColor(50,0).alpha()>0);
    const auto pix=luvarek::dock::indicatorPixmap({{"CPU","24%",.24},{"°C","46°",.46}},48,2,pal,true);CHECK(pix.width()==192&&pix.height()==96&&pix.devicePixelRatio()==2);
    std::cout<<"PASS: module appearance roundtrip, clamping, alpha and HiDPI indicator dimensions\n";return EXIT_SUCCESS;
}
