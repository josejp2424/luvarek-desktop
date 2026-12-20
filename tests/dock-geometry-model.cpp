// SPDX-License-Identifier: GPL-3.0-or-later
// 0.1.6-dev16: snapping, edge anchoring and relocation of the dock module windows.
#include "../panel/dockmodule.hpp"
#include <QApplication>
#include <cstdio>
#include <cstdlib>
using namespace luvarek::dock;
static int failures = 0;
static void expect(bool ok, const char *what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QRect screen(0, 0, 1280, 800);
    // Near the bottom inset: snaps onto it; far from everything: stays.
    auto s = snapMove(QRect(300, 739, 200, 48), screen, {});
    expect(s.rect.bottom() == 800 - 1 - 8 && s.snappedY, "snaps to the bottom inset");
    s = snapMove(QRect(300, 400, 200, 48), screen, {});
    expect(s.rect == QRect(300, 400, 200, 48) && !s.snappedX && !s.snappedY, "no snap far from edges");
    // Beside another module: the gap, same top.
    s = snapMove(QRect(515, 405, 100, 48), screen, {QRect(300, 400, 200, 48)});
    expect(s.rect.left() == 508 && s.rect.top() == 400, "snaps beside another module with the gap");
    // Never off screen.
    s = snapMove(QRect(1250, 790, 200, 48), screen, {});
    expect(screen.contains(s.rect), "stays on the screen");
    // Resizing the top side towards the top inset.
    auto r = snapResize(QRect(10, 12, 100, 700), Qt::TopEdge, screen);
    expect(r.rect.top() == 8 && r.snappedY, "resized side snaps to the inset");
    // Edges.
    expect(anchoredEdge(QRect(0, 744, 200, 48), screen) == Edge::Bottom, "bottom edge");
    expect(anchoredEdge(QRect(0, 8, 200, 48), screen) == Edge::Top, "top edge");
    expect(anchoredEdge(QRect(300, 300, 10, 48), screen) == Edge::None, "widget in the middle");
    expect(anchoredEdge(QRect(8, 300, 48, 200), screen) == Edge::Left, "left edge");
    expect(anchoredEdge(QRect(1224, 300, 48, 200), screen) == Edge::Right, "right edge");
    expect(anchoredEdge(QRect(8, 8, 48, 200), screen) == Edge::Left, "vertical corner prefers side");
    expect(anchoredEdge(QRect(8, 8, 200, 48), screen) == Edge::Top, "horizontal corner prefers top");
    expect(relocate(QRect(1224,300,48,200),screen.size(),QRect(0,0,1920,1080)).right()==1911,"right inset survives relocation");
    expect(relocate(QRect(8,300,48,200),screen.size(),QRect(100,0,1920,1080)).left()==108,"left inset survives relocation");
    // Another screen size: a bottom module stays on the bottom, keeps its size.
    const QRect saved(600, 744, 200, 48);
    const QRect moved = relocate(saved, QSize(1280, 800), QRect(0, 0, 1920, 1080));
    expect(moved.size() == saved.size(), "relocate keeps the size");
    expect(moved.bottom() == 1080 - 1 - 8, "relocate keeps the bottom distance");
    expect(std::abs(moved.center().x() - 1920 * 700 / 1280) <= 2, "relocate keeps the relative place");
    expect(relocate(saved, QSize(1280, 800), screen) == saved, "same screen, same place");
    if (failures)
        return EXIT_FAILURE;
    std::puts("PASS: dock geometry model");
    return EXIT_SUCCESS;
}
