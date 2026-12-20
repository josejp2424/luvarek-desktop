// SPDX-License-Identifier: GPL-3.0-or-later
// Essora Project: isolated fixture for client-caused X errors under the GL renderer.
// Run only on an isolated X server (xvfb-run). It reproduces two ordinary races that
// used to switch luvarek-compositor from OpenGL to XRender for the rest of the session
// (and with it Luvarek Orbit):
//  * the active window is destroyed before the WM updates _NET_ACTIVE_WINDOW;
//  * the wallpaper setter frees the old _XROOTPMAP_ID pixmap while it is still named.
// After each round a fresh window must still be composited (pixel check).
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <cstdio>
#include <initializer_list>
#include <unistd.h>

namespace {
int ignore(Display*, XErrorEvent*) { return 0; }
bool near(unsigned long p, unsigned long want) {
    for (int shift : {16, 8, 0}) {
        int a = int((p >> shift) & 255), b = int((want >> shift) & 255);
        if (a - b > 12 || b - a > 12) return false;
    }
    return true;
}
// Composited output is read back from the root window (the overlay is on top of it).
unsigned long pixel(Display* d, int x, int y) {
    XImage* image = XGetImage(d, DefaultRootWindow(d), x, y, 1, 1, AllPlanes, ZPixmap);
    if (!image) return 0;
    unsigned long p = XGetPixel(image, 0, 0); XDestroyImage(image); return p & 0xffffff;
}
bool probe(Display* d, unsigned long color, const char* step) {
    Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 300, 200, 120, 90, 0, 0, color);
    XMapWindow(d, w); XSync(d, False);
    bool ok = false;
    for (int i = 0; i < 40 && !ok; ++i) { usleep(50000); ok = near(pixel(d, 360, 245), color); }
    XDestroyWindow(d, w); XSync(d, False); usleep(150000);
    if (!ok) std::fprintf(stderr, "window not composited after %s\n", step);
    return ok;
}
}

int main() {
    Display* d = XOpenDisplay(nullptr);
    if (!d) return 1;
    XSetErrorHandler(ignore);
    Window root = DefaultRootWindow(d);
    Atom active = XInternAtom(d, "_NET_ACTIVE_WINDOW", False);
    Atom rootPixmap = XInternAtom(d, "_XROOTPMAP_ID", False);
    if (!probe(d, 0x2a8c4a, "start")) return 1;
    for (int round = 0; round < 4; ++round) {
        // Active window destroyed while _NET_ACTIVE_WINDOW still names it.
        Window w = XCreateSimpleWindow(d, root, 40, 40, 200, 150, 0, 0, 0x3366aa);
        XMapWindow(d, w); XSync(d, False); usleep(100000);
        XChangeProperty(d, root, active, XA_WINDOW, 32, PropModeReplace, reinterpret_cast<unsigned char*>(&w), 1);
        XSync(d, False); usleep(100000);
        XDestroyWindow(d, w); XSync(d, False); usleep(150000);
        if (!probe(d, 0xc04020, "destroying the active window")) return 1;
        // Wallpaper pixmap freed while the root property still names it.
        Pixmap p = XCreatePixmap(d, root, 64, 64, unsigned(DefaultDepth(d, DefaultScreen(d))));
        XChangeProperty(d, root, rootPixmap, XA_PIXMAP, 32, PropModeReplace, reinterpret_cast<unsigned char*>(&p), 1);
        XSync(d, False); usleep(150000);
        XFreePixmap(d, p); XSync(d, False); usleep(150000);
        if (!probe(d, 0x8040c0, "freeing the root pixmap")) return 1;
    }
    XCloseDisplay(d);
    return 0;
}
