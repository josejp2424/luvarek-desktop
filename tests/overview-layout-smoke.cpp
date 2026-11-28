// SPDX-License-Identifier: GPL-3.0-or-later
// dev30: where the overview puts windows, and what its search matches.
#include "overview.hpp"
#include <QApplication>
#include <iostream>
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
using luvarek::overviewLayout;
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QRect area(0, 0, 1200, 700);
    // Nothing to place.
    CHECK(overviewLayout({}, area, 20).isEmpty());
    // One small window: never enlarged, centred.
    auto r = overviewLayout({QSize(400, 300)}, area, 20);
    CHECK(r.size() == 1 && r[0].size() == QSize(400, 300) &&
          (r[0].center() - QPoint(600, 350)).manhattanLength() <= 2);
    // One huge window: shrunk to fit, aspect kept.
    r = overviewLayout({QSize(2400, 1400)}, area, 20);
    CHECK(r.size() == 1 && area.contains(r[0]) &&
          std::abs(r[0].width() * 1400 - r[0].height() * 2400) < 2400 * 2);
    // Four big windows: two rows of two, inside the area, not overlapping.
    QList<QSize> four(4, QSize(1920, 1080));
    r = overviewLayout(four, area, 20);
    CHECK(r.size() == 4);
    CHECK(r[0].top() == r[1].top() && r[2].top() == r[3].top() && r[2].top() > r[0].bottom());
    for (int i = 0; i < 4; ++i)
    {
        CHECK(area.contains(r[i]));
        for (int j = i + 1; j < 4; ++j)
            CHECK(!r[i].intersects(r[j]));
    }
    // Three: the last row is centred.
    r = overviewLayout(QList<QSize>(3, QSize(1920, 1080)), area, 20);
    CHECK(r.size() == 3 && r[2].center().x() > 550 && r[2].center().x() < 650);
    // Tall windows in a wide area: one row.
    r = overviewLayout(QList<QSize>(3, QSize(300, 900)), area, 20);
    CHECK(r[0].top() == r[1].top() && r[1].top() == r[2].top());
    // Search: case and accents ignored, the program's name too.
    luvarek::OverviewWindow w;
    w.title = "Canción — Reproductor";
    w.app = "Essora Music";
    CHECK(luvarek::overviewMatches(w, "cancion") && luvarek::overviewMatches(w, "CANCIÓN"));
    CHECK(luvarek::overviewMatches(w, "music") && luvarek::overviewMatches(w, "  "));
    CHECK(!luvarek::overviewMatches(w, "terminal"));
    std::cout << "PASS: overview layout and search\n";
    return 0;
}
