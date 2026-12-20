// SPDX-License-Identifier: GPL-3.0-or-later
// 0.1.4-39: the slider rows of Config's compositor page. A click jumps to the clicked value
// (step-aligned), a drag follows the pointer, keys move by one step, right-to-left layouts
// mirror correctly, saved values that are not step-aligned load unchanged, and the mouse
// wheel does not change an unfocused slider (the page scrolls instead).
#include "../config/valueslider.hpp"
#include <QApplication>
#include <QKeyEvent>
#include <cstdio>
#include <cstdlib>
#include <utility>
namespace {
void mouse(QWidget* w, QEvent::Type t, int x, Qt::MouseButtons held) {
    const QPointF p(x, w->height() / 2.);
    QMouseEvent e(t, p, w->mapToGlobal(p), t == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, {});
    QApplication::sendEvent(w, &e);
}
}
int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    int fails = 0;
    auto check = [&](bool ok, const char* what, int got) { if (!ok) { std::fprintf(stderr, "FAIL %s (got %d)\n", what, got); ++fails; } };
    for (bool rtl : {false, true}) {
        ValueSlider s(80, 500); s.setSingleStep(20); s.setSuffix(" ms"); s.setTitle("Duration");
        s.setLayoutDirection(rtl ? Qt::RightToLeft : Qt::LeftToRight);
        s.resize(569, 50); s.show(); QApplication::processEvents();
        QSlider* b = s.slider(); const int span = b->width() - 18;
        auto at = [&](int value) { int px = 9 + int(double(value - 80) / 420 * span); return rtl ? b->width() - 1 - px : px; };
        for (int want : {80, 140, 380, 500}) {
            s.setValue(330);
            mouse(b, QEvent::MouseButtonPress, at(want), Qt::LeftButton); mouse(b, QEvent::MouseButtonRelease, at(want), Qt::NoButton);
            check(s.value() == want, "click jumps to the clicked, step-aligned value", s.value());
        }
        // Between steps: the moved handle is no longer under the pointer (this used to let
        // QSlider add its own page step after the jump).
        for (auto [raw, want] : {std::pair{386, 380}, std::pair{154, 160}, std::pair{226, 220}, std::pair{454, 460}}) {
            s.setValue(330);
            mouse(b, QEvent::MouseButtonPress, at(raw), Qt::LeftButton); mouse(b, QEvent::MouseButtonRelease, at(raw), Qt::NoButton);
            check(s.value() == want, "click between steps snaps to the nearest step", s.value());
        }
        s.setValue(80);
        mouse(b, QEvent::MouseButtonPress, at(300), Qt::LeftButton);
        for (int k = 1; k <= 10; ++k) mouse(b, QEvent::MouseMove, at(300) + (at(480) - at(300)) * k / 10, Qt::LeftButton);
        mouse(b, QEvent::MouseButtonRelease, at(480), Qt::NoButton);
        check(s.value() == 480, "drag follows the pointer", s.value());
        s.setValue(330); check(s.value() == 330, "unaligned saved value is kept", s.value());
        b->setFocus(); s.setValue(300);
        QKeyEvent key(QEvent::KeyPress, rtl ? Qt::Key_Left : Qt::Key_Right, {}); QApplication::sendEvent(b, &key);
        check(s.value() == 320, "arrow key moves one step", s.value());
        b->clearFocus(); s.setValue(300);
        QWheelEvent wheel(QPointF(at(300), 10), b->mapToGlobal(QPointF(at(300), 10)), {}, QPoint(0, -120), Qt::NoButton, {}, Qt::NoScrollPhase, false);
        QApplication::sendEvent(b, &wheel);
        check(s.value() == 300, "wheel ignored without focus", s.value());
    }
    std::printf(fails ? "valueslider: %d failures\n" : "PASS: ValueSlider click, drag, keys, RTL, wheel\n", fails);
    return fails ? 1 : 0;
}
