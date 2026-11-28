// SPDX-License-Identifier: GPL-3.0-or-later
// dev29: clipboard history: order, pins, limits, search, what is saved.
#include "cliphistory.hpp"
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <iostream>
using luvarek::ClipHistory;
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    ClipHistory h(5);
    CHECK(h.addText("uno", 1) && h.addText("dos", 2) && h.addText("tres", 3));
    CHECK(!h.addText("tres", 4));  // same as the newest: nothing
    CHECK(!h.addText("   \n", 5)); // white space only
    CHECK(h.entries()[0].text == "tres" && h.entries()[2].text == "uno");
    CHECK(h.addText("uno", 6)); // an older copy moves up
    CHECK(h.entries()[0].text == "uno" && h.entries().size() == 3);
    h.pin(2, true); // "dos"
    CHECK(h.entries()[0].text == "dos" && h.entries()[0].pinned);
    for (int i = 0; i < 10; ++i)
        h.addText(QStringLiteral("x%1").arg(i), 10 + i);
    // Limit of 5 unpinned entries; the pinned one stays on top.
    int unpinned = 0;
    for (const auto &e : h.entries())
        unpinned += !e.pinned;
    CHECK(unpinned == 5 && h.entries()[0].text == "dos" && h.entries()[1].text == "x9");
    // Search ignores case and accents and needs every word.
    h.addText("Canción de cuna", 30);
    CHECK(h.search("CANCION cuna").size() == 1 && h.search("cancion perro").isEmpty());
    // Images: kept while running, at most five.
    QImage img(40, 30, QImage::Format_RGB32);
    img.fill(Qt::red);
    CHECK(h.addImage(img, 40) && h.entries()[1].isImage() && h.entries()[1].title() == "40 × 30");
    // Clear keeps pinned; save writes text only, unpinned only when remembering.
    QTemporaryDir dir;
    const QString path = dir.filePath("c.json");
    CHECK(h.save(path, true));
    ClipHistory back(30);
    CHECK(back.load(path));
    CHECK(back.entries().size() == h.entries().size() - 1); // no image
    CHECK(QFile(path).permissions() & QFileDevice::ReadOwner);
    CHECK(!(QFile(path).permissions() & QFileDevice::ReadOther)); // private
    CHECK(h.save(path, false) && back.load(path) && back.entries().size() == 1 &&
          back.entries()[0].text == "dos");
    h.clear();
    CHECK(h.entries().size() == 1 && h.entries()[0].pinned);
    CHECK(!h.addText(QString(ClipHistory::MaxText + 1, 'a'), 50)); // too big
    std::cout << "clipboard history OK\n";
    return 0;
}
