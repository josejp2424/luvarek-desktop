// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui.hpp"
#include <QApplication>
#include <QEventLoop>
#include <QImage>
#include <QTimer>
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " #x "\n"; return 1; } } while (0)
int main(int argc,char **argv)
{
    QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
    // No X connection in this test: exercise the icon fallback and painting.
    luvarek::Engine engine;
    luvarek::Switcher switcher(engine);
    using Info=luvarek::Engine::WindowInfo;
    std::vector<Info> windows{{0,"Editor","editor",false},{0,"Terminal","terminal",false},
                              {0,"Browser","browser",true}};
    switcher.setFlow(false,80);
    switcher.present(windows,0);
    app.processEvents();
    const auto classic=switcher.size();
    CHECK(switcher.isVisible());
    switcher.dismiss();
    switcher.setFlow(true,80);
    switcher.present(windows,0);
    app.processEvents();
    CHECK(switcher.isVisible());
    CHECK(switcher.height()>classic.height());
    const QImage first=switcher.grab().toImage();
    CHECK(!first.isNull());
    switcher.select(1);
    QEventLoop wait;
    QTimer::singleShot(160,&wait,&QEventLoop::quit);
    wait.exec();
    const QImage next=switcher.grab().toImage();
    CHECK(!next.isNull() && first!=next);
    switcher.select(2);
    switcher.dismiss(); // cancel while animating
    CHECK(!switcher.isVisible());
    switcher.setFlow(false,80);
    switcher.present(windows,0);
    CHECK(switcher.size()==classic);
    switcher.dismiss();
    std::cout << "PASS: Flow painting, switching, dismissal and classic fallback\n";
}
