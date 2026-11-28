// SPDX-License-Identifier: GPL-3.0-or-later
// Parsers and texts of the dev25 tray applets (no audio server or UPower needed).
#include "trayapplets.hpp"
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
using namespace luvarek;
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    // pactl output with LC_ALL=C.
    CHECK(
        Audio::parseVolume("Volume: front-left: 32768 /  50% / -18.06 dB,   front-right: 32768 /  "
                           "50% / -18.06 dB\n        balance 0.00\n") == 50);
    CHECK(Audio::parseVolume("Volume: mono: 65536 / 100% / 0.00 dB") == 100);
    CHECK(Audio::parseVolume("Failure: No such entity") == -1);
    const auto sinks =
        Audio::parseSinks("Sink #0\n\tState: SUSPENDED\n\tName: speakers\n\tDescription: "
                          "Parlantes\n\tDriver: module-null-sink.c\nSink #1\n\tName: "
                          "hdmi\n\tDescription: HDMI / DisplayPort\n");
    CHECK(sinks.size() == 2 && sinks[0].first == "speakers" &&
          sinks[1].second == "HDMI / DisplayPort");
    CHECK(Audio::iconName(0, false) == "audio-volume-muted");
    CHECK(Audio::iconName(80, true) == "audio-volume-muted");
    CHECK(Audio::iconName(20, false) == "audio-volume-low");
    CHECK(Audio::iconName(50, false) == "audio-volume-medium");
    CHECK(Audio::iconName(90, false) == "audio-volume-high");
    BatteryApplet::Status s;
    s.present = true;
    s.percent = 47.4;
    s.state = 2;
    s.timeToEmpty = 2 * 3600 + 10 * 60;
    CHECK(BatteryApplet::describe(s).startsWith("47%"));
    CHECK(BatteryApplet::describe(s).contains("2 h 10 min"));
    s.state = 1;
    s.timeToFull = 35 * 60;
    CHECK(BatteryApplet::describe(s).contains("35 min"));
    CHECK(!BatteryApplet::iconName(s).isEmpty());
    std::cout << "PASS: tray applet parsers\n";
    return 0;
}
