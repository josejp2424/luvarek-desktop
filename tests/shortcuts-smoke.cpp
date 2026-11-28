// SPDX-License-Identifier: GPL-3.0-or-later
// dev29: shortcut names, defaults, owners and conflicts.
#include "shortcuts.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <Qt>
#include <iostream>
using namespace luvarek::shortcuts;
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
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
    QCoreApplication app(argc, argv);
    auto k = parse("Super+Shift+Left");
    CHECK(k && k->sym == 0xff51 && k->mods == (Super | Shift));
    CHECK(format(*k) == "Super+Shift+Left");
    CHECK(normalized("alt+f2") == "Alt+F2" && normalized("ctrl+alt+escape") == "Ctrl+Alt+Escape");
    CHECK(normalized("Super+d") == "Super+D" && normalized("print") == "Print");
    CHECK(normalized("Hyper+x").isEmpty() && normalized("Super+nokey").isEmpty());
    // From Qt key presses (what Config captures).
    CHECK(fromQt(Qt::Key_J, Qt::MetaModifier) == "Super+J");
    CHECK(fromQt(Qt::Key_F5, Qt::ControlModifier | Qt::AltModifier) == "Ctrl+Alt+F5");
    CHECK(fromQt(Qt::Key_Backtab, Qt::AltModifier | Qt::ShiftModifier) == "Alt+Shift+Tab");
    CHECK(fromQt(Qt::Key_Meta, Qt::MetaModifier).isEmpty()); // a modifier alone
    CHECK(fromQt(Qt::Key_Print, 0) == "Print");
    // Defaults and the user's own.
    Config c;
    CHECK(keysFor(c, "run") == QStringList({"Alt+Space", "Alt+F2"}));
    CHECK(normalized("alt+SPACE") == "Alt+Space" && normalized("super+v") == "Super+V");
    // dev30: Super alone (a tap) is a shortcut; combined with something else it is not.
    CHECK(normalized("super") == "Super" && parse("Super")->sym == TapSuper && parse("Super")->mods == 0);
    CHECK(normalized("Ctrl+Super").isEmpty() && normalized("Super+Super").isEmpty());
    CHECK(fromQtTap(Qt::Key_Meta) == "Super" && fromQtTap(Qt::Key_Super_L) == "Super" &&
          fromQtTap(Qt::Key_Alt).isEmpty());
    CHECK(keysFor(c, "overview") == QStringList({"Super", "Super+W"}));
    CHECK(owner(c, "Super+Left") == "tile_left" && owner(c, "Super+J").isEmpty());
    CHECK(conflicts(c).isEmpty()); // the defaults never collide
    c.keys["tile_left"] = {"Super+J"};
    c.custom << Custom{"Archivos", "rox-filer2-qt", {"Super+E"}}
             << Custom{"Otro", "xterm", {"Super+J"}};
    CHECK(owner(c, "Super+Left").isEmpty() && owner(c, "Super+E") == "custom:0");
    const auto cf = conflicts(c);
    CHECK(cf.size() == 1 && cf[0] == "Super+J\ttile_left\tcustom:1");
    CHECK(save(c));
    const auto back = load();
    CHECK(back.keys.value("tile_left") == QStringList{"Super+J"} && back.custom.size() == 2 &&
          back.custom[0].command == "rox-filer2-qt" &&
          back.custom[0].keys == QStringList{"Super+E"});
    // Every action id has a label (translated through luvarek::ltr, dev36) and valid defaults.
    for (const auto &a : actions())
    {
        CHECK(!a.en.isEmpty() && !label(a).isEmpty());
        for (const auto &d : a.defaults)
            CHECK(parse(d).has_value());
    }
    std::cout << "shortcuts OK\n";
    return 0;
}
