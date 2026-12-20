// SPDX-License-Identifier: GPL-3.0-or-later
// Essora Project: synthetic desktop load for comparing X11 compositors.
// Usage: compositor-bench-client <scenario> <seconds>
//   typing  20 stacked windows; a small region (cursor/text) changes at 60 Hz
//   video   20 stacked windows; one 640x360 region changes at 60 Hz
//   drag    20 stacked windows; one window is moved continuously at 60 Hz
//   idle    20 stacked windows; nothing changes
// Windows are plain X windows (as an application without a toolkit would create).
#include <X11/Xlib.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    const char* scenario = argc > 1 ? argv[1] : "typing";
    const int seconds = argc > 2 ? std::atoi(argv[2]) : 10;
    Display* d = XOpenDisplay(nullptr); if (!d) return 1;
    Window root = DefaultRootWindow(d);
    const int sw = DisplayWidth(d, DefaultScreen(d)), sh = DisplayHeight(d, DefaultScreen(d));
    std::vector<Window> windows;
    for (int i = 0; i < 20; ++i) {
        const int w = sw * 3 / 5, h = sh * 3 / 5;
        Window win = XCreateSimpleWindow(d, root, 20 + i * (sw - w - 40) / 20, 20 + i * (sh - h - 40) / 20, unsigned(w), unsigned(h), 0, 0,
                                         0x203040 + 0x070503UL * unsigned(i));
        XMapWindow(d, win); windows.push_back(win);
    }
    XSync(d, False);
    std::this_thread::sleep_for(std::chrono::milliseconds(1500)); // let the compositor settle
    Window top = windows.back();
    GC gc = XCreateGC(d, top, 0, nullptr);
    using Clock = std::chrono::steady_clock;
    const auto end = Clock::now() + std::chrono::seconds(seconds);
    auto next = Clock::now(); long frame = 0;
    std::printf("BENCH_START\n"); std::fflush(stdout);
    while (Clock::now() < end) {
        ++frame;
        if (!std::strcmp(scenario, "typing")) {
            XSetForeground(d, gc, frame & 1 ? 0xffffff : 0x000000);
            XFillRectangle(d, top, gc, 40 + int(frame % 40) * 9, 40, 9, 18);
        } else if (!std::strcmp(scenario, "video")) {
            XSetForeground(d, gc, 0x101010UL * unsigned(frame % 15));
            XFillRectangle(d, top, gc, 10, 10, 640 < sw ? 640 : unsigned(sw / 2), 360 < sh ? 360 : unsigned(sh / 2));
        } else if (!std::strcmp(scenario, "drag")) {
            XMoveWindow(d, top, 40 + int(frame % 200) * 2, 40 + int(frame % 100));
        }
        XFlush(d);
        next += std::chrono::microseconds(16667);
        std::this_thread::sleep_until(next);
    }
    XSync(d, False);
    std::printf("BENCH_END %ld\n", frame);
    XCloseDisplay(d);
    return 0;
}
