// SPDX-License-Identifier: GPL-3.0-or-later
#include "../panel/genesiscapture.hpp"
#include "../panel/genesis.hpp"
#include <QApplication>
#include <QPainter>
#include <QScreen>
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; return 1; } } while (0)
class Surface : public QWidget {
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), Qt::red); }
};
class Button : public QToolButton {
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), Qt::blue); }
public: using QToolButton::QToolButton;
};
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Surface group, other;
    group.resize(100, 80); other.resize(100, 80);
    group.move(20, 20); other.move(160, 20);
    Button button(&group), hidden(&group), staticButton(&group), second(&other);
    button.setGeometry(20,20,20,20); hidden.setGeometry(50,20,20,20);
    staticButton.setGeometry(70,20,20,20); second.setGeometry(20,20,20,20);
    hidden.hide(); group.show(); other.show(); app.processEvents();
    QList<luvarek::genesis::Sprite> surfaces, icons;
    luvarek::genesis::captureGroup(&group, {&button,&hidden,&second}, group.mapToGlobal(QPoint()), surfaces, icons);
    CHECK(surfaces.size()==1 && icons.size()==1);
    CHECK(icons.first().pos==QPoint(20,20));
    const auto base=surfaces.first().image.toImage();
    const auto icon=icons.first().image.toImage();
    const auto dpr=surfaces.first().image.devicePixelRatio();
    CHECK(base.pixelColor(int(25*dpr),int(25*dpr))==QColor(Qt::red));
    CHECK(base.pixelColor(int(75*dpr),int(25*dpr))==QColor(Qt::blue));
    CHECK(icon.pixelColor(int(5*dpr),int(5*dpr))==QColor(Qt::blue));
    CHECK(button.isVisible() && !hidden.isVisible());
    // X11-backed test also checks independently restored opacity on cancellation.
    if (QGuiApplication::platformName()=="xcb") {
        group.setWindowOpacity(.85); other.setWindowOpacity(.65);
        const auto a=group.windowOpacity(), b=other.windowOpacity();
        luvarek::DockSettings settings;
        auto *g=new luvarek::Genesis(&group, app.primaryScreen(), settings, {&group,&other}, {&button,&second}, {&other});
        CHECK(g->active() && g->surfaceCount()==2 && g->iconCount()==2);
        CHECK(group.windowOpacity()==0 && other.windowOpacity()==0);
        delete g;
        CHECK(group.windowOpacity()==a && other.windowOpacity()==b);
    }
    std::cout << "Genesis: separate surfaces and buttons, hidden exclusion and unchanged live widgets OK\n";
}
