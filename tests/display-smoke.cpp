// SPDX-License-Identifier: GPL-3.0-or-later
// dev28: screen logic without an X server: xrandr arguments, new-screen policies,
// profiles that follow a monitor to another connector.
#include "display.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <iostream>
using namespace luvarek::display;
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " #x "\n";                                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
static Output screen(const char *name, const char *id, int w, int h, bool on, int x = 0)
{
    Output o;
    o.name = name;
    o.id = id;
    o.label = name;
    o.connected = true;
    o.enabled = on;
    o.modes = {Mode{w, h, 60.0}, Mode{w, h, 50.0}, Mode{1280, 720, 60.0}};
    o.preferred = o.modes.first();
    o.current = on ? o.modes.first() : Mode{};
    o.x = x;
    return o;
}
int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
    QCoreApplication app(argc, argv);
    // A laptop alone, then a monitor is plugged in.
    Layout now{screen("eDP-1", "aaa", 1920, 1080, true),
               screen("HDMI-1", "bbb", 2560, 1440, false)};
    now[0].primary = true;
    CHECK(profileKey(now) == "aaa+bbb");
    auto ext = withNewScreens(now, "extend");
    CHECK(ext[1].enabled && ext[1].x == 1920 && ext[1].y == 0 && ext[1].current.width == 2560);
    auto args = xrandrArguments(ext, now);
    CHECK(args.join(' ') ==
          "--output eDP-1 --mode 1920x1080 --rate 60.00 --pos 0x0 --rotate normal --primary "
          "--output HDMI-1 --mode 2560x1440 --rate 60.00 --pos 1920x0 --rotate normal");
    CHECK(!sameSetup(ext, now) && sameSetup(now, now));
    auto mirror = withNewScreens(now, "mirror");
    CHECK(mirror[1].enabled && mirror[1].x == 0 &&
          mirror[1].current.width == 2560); // no 1920 mode: its own
    auto none = withNewScreens(now, "none");
    CHECK(!none[1].enabled);

    // Rotated screens are laid out by their rotated size.
    Output turned = screen("DP-2", "ccc", 1920, 1080, true);
    turned.rotation = "left";
    CHECK(turned.logicalSize() == QSize(1080, 1920));
    Layout three{now[0], turned, screen("HDMI-1", "bbb", 2560, 1440, false)};
    three[1].x = 1920;
    auto e3 = withNewScreens(three, "extend");
    CHECK(e3[2].x == 1920 + 1080);

    // Unplugging: an enabled output that is gone is switched off.
    Layout gone = ext;
    gone[1].connected = false;
    args = xrandrArguments(withNewScreens(gone, "extend"), ext);
    CHECK(args.mid(0, 3).join(' ') == "--output HDMI-1 --off");

    // Positions start at 0,0.
    Layout shifted = ext;
    shifted[0].x = 500;
    shifted[1].x = 2420;
    shifted[0].y = shifted[1].y = 40;
    auto n = normalized(shifted);
    CHECK(n[0].x == 0 && n[1].x == 1920 && n[0].y == 0);

    // Profiles: saved, loaded, and fitted when the monitor moves to another connector.
    ext[1].rotation = "right";
    ext[1].primary = true;
    ext[0].primary = false;
    CHECK(saveProfile(profileKey(ext), ext));
    auto loaded = loadProfile("aaa+bbb");
    CHECK(loaded && loaded->size() == 2 && (*loaded)[1].rotation == "right" &&
          (*loaded)[1].primary);
    Layout other{screen("eDP-1", "aaa", 1920, 1080, true),
                 screen("DP-3", "bbb", 2560, 1440, false)};
    auto fitted = fitProfile(*loaded, other);
    CHECK(fitted[1].name == "DP-3" && fitted[1].enabled && fitted[1].rotation == "right" &&
          fitted[1].primary);
    CHECK(fitted[1].x == 1920 && fitted[1].current.refresh == 60.0);
    // A saved mode this monitor does not offer falls back to its preferred one.
    (*loaded)[1].current = Mode{3840, 2160, 60};
    fitted = fitProfile(*loaded, other);
    CHECK(fitted[1].current.width == 2560);
    CHECK(!loadProfile("zzz"));

    // dev28-fix1: reflection, scaling, mirrors.
    {
        Layout cur{screen("eDP-1", "aaa", 1920, 1080, true),
                   screen("HDMI-1", "bbb", 2560, 1440, true, 1920)};
        cur[0].primary = true;
        auto want = cur;
        want[1].reflect = "x";
        auto a = xrandrArguments(want, cur).join(' ');
        CHECK(a.contains("--output HDMI-1 --mode 2560x1440 --rate 60.00 --pos 1920x0 --rotate "
                         "normal --reflect x"));
        CHECK(!a.contains("--scale")); // never sent when nothing is or was scaled
        // Undoing a reflection and a scale sends them explicitly.
        auto was = want;
        was[1].scale = 2.0;
        a = xrandrArguments(cur, was).join(' ');
        CHECK(a.contains("--output HDMI-1 --mode 2560x1440 --rate 60.00 --pos 1920x0 --rotate "
                         "normal --reflect normal "
                         "--scale 1.0000x1.0000"));
        // Size on this screen: global 200 %, this screen 100 % -> drawn at 2x and halved.
        CHECK(scaleFor(100, 200) == 2.0 && scaleFor(0, 200) == 1.0 && scaleFor(150, 100) == 0.667);
        want = cur;
        want[1].size = 100;
        want = withScales(want, 200);
        CHECK(want[1].scale == 2.0 && want[0].scale == 1.0);
        CHECK(want[1].logicalSize() == QSize(5120, 2880));
        CHECK(xrandrArguments(want, cur).join(' ').contains("--scale 2.0000x2.0000"));
        // Mirror all: both offer 1280x720 only in common -> sharp, --same-as after the primary.
        auto m = mirroredAll(cur);
        CHECK(m[0].primary && m[0].current.width == 1280 && m[1].mirrorOf == "eDP-1" &&
              m[1].current.width == 1280);
        CHECK(m[1].scaleFrom.isEmpty());
        a = xrandrArguments(m, cur).join(' ');
        CHECK(a.endsWith(
            "--output HDMI-1 --mode 1280x720 --rate 60.00 --same-as eDP-1 --rotate normal"));
        CHECK(a.indexOf("eDP-1 --mode") < a.indexOf("HDMI-1 --mode"));
        CHECK(sameSetup(m, m) && !sameSetup(m, cur));
        // No size in common: each at its preferred mode, the mirror scaled to fit.
        Output odd = screen("DP-1", "ccc", 1366, 768, true, 1920);
        odd.modes = {Mode{1366, 768, 60.0}};
        Layout two{cur[0], odd};
        auto m2 = mirroredAll(two);
        CHECK(m2[0].current.width == 1920 && m2[1].current.width == 1366 &&
              m2[1].scaleFrom == QSize(1920, 1080));
        CHECK(xrandrArguments(m2, two).join(' ').contains(
            "--same-as eDP-1 --rotate normal --scale-from 1920x1080"));
        CHECK(m2[1].logicalSize() == QSize(1920, 1080));
        // Extend all: back side by side from the primary, mirrors undone.
        auto e = extendedAll(m2);
        CHECK(e[1].mirrorOf.isEmpty() && e[1].scaleFrom.isEmpty() && e[1].x == 1920 && e[0].x == 0);
        // Automatic: preferred mode, nothing turned or scaled.
        Output z = cur[1];
        z.rotation = "left";
        z.reflect = "y";
        z.size = 150;
        z.scale = 1.333;
        z.current = Mode{1280, 720, 60};
        automatic(z);
        CHECK(z.current.width == 2560 && z.rotation == "normal" && z.reflect == "normal" &&
              z.size == 0 && z.scale == 1.0);
        // Profiles keep mirrors by monitor: HDMI-1 (bbb) mirrors eDP-1 (aaa); later the
        // monitors are on other connectors and the mirror follows them.
        CHECK(saveProfile(profileKey(m), m));
        Layout moved{screen("eDP-2", "aaa", 1920, 1080, true),
                     screen("DP-4", "bbb", 2560, 1440, false)};
        auto f = fitProfile(*loadProfile(profileKey(m)), moved);
        CHECK(f[1].enabled && f[1].mirrorOf == "eDP-2" && f[1].current.width == 1280);
        auto norm = normalized(f);
        CHECK(norm[1].x == norm[0].x && norm[1].y == norm[0].y);
    }
        // dev29: night light.
    {
        NightLight n;
        CHECK(nightTemperature(n, QTime(23, 0)) == 6500); // off
        n.enabled = true;
        n.temperature = 4000;
        n.from = QTime(20, 0);
        n.to = QTime(7, 0);
        n.transition = 30;
        CHECK(nightTemperature(n, QTime(12, 0)) == 6500);         // day
        CHECK(nightTemperature(n, QTime(23, 0)) == 4000);         // night (crosses midnight)
        CHECK(nightTemperature(n, QTime(3, 0)) == 4000);
        CHECK(nightTemperature(n, QTime(20, 15)) == 5250);        // half way into the fade
        CHECK(nightTemperature(n, QTime(6, 45)) == 5250);         // half way out
        CHECK(nightTemperature(n, QTime(7, 0)) == 6500);
        n.mode = "always";
        CHECK(nightTemperature(n, QTime(12, 0)) == 4000);
        const auto neutral = temperatureRgb(6500), warm = temperatureRgb(3000);
        CHECK(neutral[0] == 1.0 && neutral[1] == 1.0 && neutral[2] == 1.0);
        CHECK(warm[0] == 1.0 && warm[1] < 1.0 && warm[2] < warm[1]);
        CHECK(n.write());
        const auto back = NightLight::read();
        CHECK(back.enabled && back.mode == "always" && back.temperature == 4000 && back.to == QTime(7, 0));
    }
    std::cout << "display logic OK\n";
    return 0;
}
