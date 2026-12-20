// SPDX-License-Identifier: GPL-3.0-or-later
// Essora Project: isolated fixture for partial (damage-clipped) composition and
// full-screen unredirection. Run only on an isolated X server (xvfb-run).
//   compositor-damage-smoke damage      overlap, partial updates, move, raise, unmap,
//                                       resize and opacity must leave no stale pixels
//   compositor-damage-smoke unredirect  a solid full-screen window is shown directly and
//                                       composition resumes when a window appears above it
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <unistd.h>

namespace {
Display* d = nullptr;
Window root = 0;
int ignore(Display*, XErrorEvent*) { return 0; }
unsigned long pixel(int x, int y) {
    XImage* image = XGetImage(d, root, x, y, 1, 1, AllPlanes, ZPixmap);
    if (!image) return 0x1000000;
    unsigned long p = XGetPixel(image, 0, 0) & 0xffffff; XDestroyImage(image); return p;
}
bool near(unsigned long p, unsigned long want, int tolerance = 10) {
    for (int shift : {16, 8, 0}) {
        int a = int((p >> shift) & 255), b = int((want >> shift) & 255);
        if (a - b > tolerance || b - a > tolerance) return false;
    }
    return true;
}
// Waits up to ~2 s for the composited pixel to reach the expected colour.
bool expect(int x, int y, unsigned long want, const char* step) {
    unsigned long p = 0;
    for (int i = 0; i < 40; ++i) { usleep(50000); p = pixel(x, y); if (near(p, want)) return true; }
    std::fprintf(stderr, "%s: pixel %d,%d is %06lx, expected %06lx\n", step, x, y, p, want);
    return false;
}
Window window(int x, int y, int w, int h, unsigned long color) {
    Window win = XCreateSimpleWindow(d, root, x, y, unsigned(w), unsigned(h), 0, 0, color);
    XMapWindow(d, win); XSync(d, False); return win;
}
void recolor(Window w, unsigned long color) { XSetWindowBackground(d, w, color); XClearWindow(d, w); XSync(d, False); }
constexpr unsigned long background = 0x15191c; // compositor fallback when there is no root pixmap
constexpr unsigned long red = 0xd02020, blue = 0x2040d0, green = 0x20b040, white = 0xf0f0f0;

int damage() {
    Window a = window(100, 100, 200, 150, red);
    Window b = window(200, 160, 200, 150, blue);
    if (!expect(150, 130, red, "lower window") || !expect(250, 200, blue, "overlap shows upper window")) return 1;
    // Lower window changes while partially hidden: only its visible part may change.
    recolor(a, green);
    if (!expect(150, 130, green, "update of partially covered window") || !expect(250, 200, blue, "covered part untouched")) return 1;
    // A small partial repaint inside a window.
    GC gc = XCreateGC(d, b, 0, nullptr); XSetForeground(d, gc, white);
    XFillRectangle(d, b, gc, 100, 60, 20, 20); XSync(d, False);
    if (!expect(310, 230, white, "partial update inside window") || !expect(250, 200, blue, "rest of window intact")) return 1;
    // Moving the upper window must reveal the lower one and clear the old position.
    XMoveWindow(d, b, 380, 300); XSync(d, False);
    if (!expect(250, 200, green, "revealed after move") || !expect(350, 280, background, "old position cleared")) return 1;
    if (!expect(450, 360, blue, "new position")) return 1;
    // Restacking.
    XMoveWindow(d, b, 200, 160); XSync(d, False);
    if (!expect(250, 200, blue, "moved back above")) return 1;
    XRaiseWindow(d, a); XSync(d, False);
    if (!expect(250, 200, green, "raise lower window")) return 1;
    // Resize grows the visible area.
    XResizeWindow(d, b, 300, 250); XSync(d, False);
    if (!expect(470, 380, blue, "resized area")) return 1;
    // Opacity property: 50% blue over the background.
    Atom opacity = XInternAtom(d, "_NET_WM_WINDOW_OPACITY", False);
    unsigned long half = 0x7fffffffUL;
    XChangeProperty(d, b, opacity, XA_CARDINAL, 32, PropModeReplace, reinterpret_cast<unsigned char*>(&half), 1); XSync(d, False);
    const unsigned long blend = (((((blue >> 16) & 255) + ((background >> 16) & 255)) / 2) << 16) |
                                (((((blue >> 8) & 255) + ((background >> 8) & 255)) / 2) << 8) |
                                (((blue & 255) + (background & 255)) / 2);
    if (!expect(470, 380, blend, "translucent window")) return 1;
    XDeleteProperty(d, b, opacity); XSync(d, False);
    if (!expect(470, 380, blue, "opacity restored")) return 1;
    // Unmap reveals what is below.
    XUnmapWindow(d, a); XSync(d, False);
    if (!expect(150, 130, background, "unmapped window cleared") || !expect(250, 200, blue, "window below revealed")) return 1;
    XDestroyWindow(d, b); XSync(d, False);
    if (!expect(250, 200, background, "destroyed window cleared")) return 1;
    XFreeGC(d, gc);
    return 0;
}

int unredirect() {
    const int w = DisplayWidth(d, DefaultScreen(d)), h = DisplayHeight(d, DefaultScreen(d));
    Window full = window(0, 0, w, h, red);
    usleep(800000); // past the unredirection delay
    recolor(full, green);
    if (!expect(w / 2, h / 2, green, "direct full-screen update")) return 1;
    Window popup = window(60, 60, 120, 90, blue);
    if (!expect(120, 105, blue, "window above full-screen") || !expect(w / 2, h / 2, green, "full-screen still visible")) return 1;
    XDestroyWindow(d, popup); XSync(d, False);
    usleep(800000);
    recolor(full, red);
    if (!expect(w / 2, h / 2, red, "direct update after second unredirection")) return 1;
    XDestroyWindow(d, full); XSync(d, False);
    if (!expect(w / 2, h / 2, background, "composited again after full-screen closed")) return 1;
    return 0;
}
}

// Luvarek WM frames are override-redirect windows carrying _LUVAREK_SQUARE (0 = normal).
// Inactive opacity must apply to them, not only to plain client windows.
Window frame(int x, int y, int w, int h, unsigned long color) {
    XSetWindowAttributes a{}; a.override_redirect = True; a.background_pixel = color;
    Window win = XCreateWindow(d, root, x, y, unsigned(w), unsigned(h), 0, CopyFromParent, InputOutput, CopyFromParent,
                               CWOverrideRedirect | CWBackPixel, &a);
    unsigned long zero = 0;
    XChangeProperty(d, win, XInternAtom(d, "_LUVAREK_SQUARE", False), XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<unsigned char*>(&zero), 1);
    XMapWindow(d, win); XSync(d, False); return win;
}
int frames() {
    Window inactive = frame(80, 80, 200, 150, red);
    Window focused = frame(360, 80, 200, 150, blue);
    Atom active = XInternAtom(d, "_NET_ACTIVE_WINDOW", False);
    XChangeProperty(d, root, active, XA_WINDOW, 32, PropModeReplace, reinterpret_cast<unsigned char*>(&focused), 1);
    XSync(d, False);
    // --opacity 0.5 in the script would be rejected (minimum 0.90): 0.90 of red over the background.
    auto mix = [](unsigned long fg, unsigned long bg, double a) {
        unsigned long out = 0;
        for (int shift : {16, 8, 0}) out |= (unsigned long)(std::lround(((fg >> shift) & 255) * a + ((bg >> shift) & 255) * (1 - a))) << shift;
        return out;
    };
    if (!expect(460, 155, blue, "focused frame opaque")) return 1;
    unsigned long want = mix(red, background, .90);
    if (!expect(180, 155, want, "inactive frame dimmed")) return 1;
    unsigned long p = pixel(180, 155);
    if (near(p, red, 3)) { std::fprintf(stderr, "inactive frame not dimmed\n"); return 1; }
    XChangeProperty(d, root, active, XA_WINDOW, 32, PropModeReplace, reinterpret_cast<unsigned char*>(&inactive), 1);
    XSync(d, False);
    if (!expect(180, 155, red, "newly focused frame opaque") || !expect(460, 155, mix(blue, background, .90), "previous frame dimmed")) return 1;
    return 0;
}

int main(int argc, char** argv) {
    d = XOpenDisplay(nullptr); if (!d) return 1;
    XSetErrorHandler(ignore); root = DefaultRootWindow(d);
    const char* mode = argc > 1 ? argv[1] : "damage";
    int rc = !std::strcmp(mode, "unredirect") ? unredirect() : !std::strcmp(mode, "frames") ? frames() : damage();
    XCloseDisplay(d);
    return rc;
}
