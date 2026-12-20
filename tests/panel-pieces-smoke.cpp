// SPDX-License-Identifier: GPL-3.0-or-later
// dev31: the panel's pieces: cleaning, adding back, moving, the move from the old switches,
// and the CPU monitor's reading of /proc/stat.
#include "paneledit.hpp"
#include "panelsettings.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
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
using namespace luvarek;
int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
    QApplication app(argc, argv);
    // Cleaning: unknown out, single pieces once, spacers and separators repeat.
    CHECK(pieces::clean({"clock", "bogus", "Menu", "clock", "spacer", "spacer", " tray "}) ==
          QStringList({"clock", "menu", "spacer", "spacer", "tray"}));
    // Adding back: where it belongs in the default order.
    CHECK(pieces::withPiece({"menu", "tasks", "clock"}, "launchers") ==
          QStringList({"menu", "launchers", "tasks", "clock"}));
    CHECK(pieces::withPiece({"tasks", "clock"}, "menu") == QStringList({"menu", "tasks", "clock"}));
    CHECK(pieces::withPiece({"menu", "tasks"}, "clock") == QStringList({"menu", "tasks", "clock"}));
    CHECK(pieces::withPiece({"menu", "tasks", "tray", "clock"}, "menu") ==
          QStringList({"menu", "tasks", "tray", "clock"})); // already there
    // The CPU monitor and spacers: after the taskbar, before the tray or clock after it.
    CHECK(pieces::withPiece({"menu", "tasks", "tray", "clock"}, "cpu") ==
          QStringList({"menu", "tasks", "cpu", "tray", "clock"}));
    CHECK(pieces::withPiece({"clock", "menu", "tasks"}, "separator") ==
          QStringList({"clock", "menu", "tasks", "separator"}));
    CHECK(pieces::withPiece({"menu", "spacer"}, "spacer") ==
          QStringList({"menu", "spacer", "spacer"}));
    // Moving (what a drag does).
    const QStringList d = pieces::defaults();
    CHECK(movedPiece(d, 4, 0) == QStringList({"clock", "menu", "launchers", "tasks", "tray"}));
    CHECK(movedPiece(d, 0, 5) == QStringList({"launchers", "tasks", "tray", "clock", "menu"}));
    CHECK(movedPiece(d, 1, 3) == QStringList({"menu", "tasks", "launchers", "tray", "clock"}));
    CHECK(movedPiece(d, 2, 2) == d && movedPiece(d, 2, 3) == d && movedPiece(d, 9, 0) == d);
    CHECK(pieceName("tasks").size() > 3 && pieceName("cpu").size() > 3);
    // Settings: the default layout, a round trip, and the old switches moved over.
    PanelSettings p = PanelSettings::read();
    CHECK(p.layout == d && p.menu && p.clock && p.style == "classic");
    p.style = "essora";
    p.height = 24; p.icons = 32; p.menuSize = 38;
    CHECK(p.effectiveHeight() == 52);
    p.layout = {"clock", "menu", "cpu", "tasks", "spacer"};
    p.syncPieces();
    CHECK(!p.tray && !p.launchers && p.menu);
    p.write();
    PanelSettings back = PanelSettings::read();
    CHECK(back.layout == QStringList({"clock", "menu", "cpu", "tasks", "spacer"}) && !back.tray && back.style == "essora");
    p.style = "unknown"; p.write();
    CHECK(PanelSettings::read().style == "classic");
    QFile::remove(home.path() + "/luvarek/panel.conf");
    QDir().mkpath(home.path() + "/luvarek");
    {
        QFile f(home.path() + "/luvarek/panel.conf");
        CHECK(f.open(QIODevice::WriteOnly));
        f.write(
            "[Panel]\nShowLaunchers=false\nShowTasks=false\nShowWorkspaces=true\nShowClock=true\n");
    }
    back = PanelSettings::read();
    CHECK(back.layout == QStringList({"menu", "tasks", "tray", "clock"}) && !back.launchers);
    // CPU: two readings of a fake /proc/stat.
    const QString stat = home.path() + "/stat";
    auto put = [&](const char *line)
    {
        QFile f(stat);
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.write(line);
    };
    quint64 idle = 0, total = 0;
    put("cpu  100 0 100 800 0 0 0 0 0 0\ncpu0 1 2 3 4\n");
    CHECK(CpuMonitor::sample(idle, total, stat) == -1); // first reading
    put("cpu  150 0 150 900 0 0 0 0 0 0\n");            // +100 busy, +100 idle
    CHECK(CpuMonitor::sample(idle, total, stat) == 50);
    put("cpu  150 0 150 1000 0 0 0 0 0 0\n");
    CHECK(CpuMonitor::sample(idle, total, stat) == 0);
    CHECK(CpuMonitor::sample(idle, total, home.path() + "/missing") == -1);
    std::cout << "PASS: panel pieces\n";
    return 0;
}
