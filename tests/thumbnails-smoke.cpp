// SPDX-License-Identifier: GPL-3.0-or-later
// dev30: window pictures through Composite + Render, under Xvfb (no window manager).
// A window whose background is a red|blue pixmap: the server repaints it by itself on any
// exposure, so the picture must show red on the left and blue on the right — also while
// another window covers it, and the last picture must stay after it is unmapped.
#include "thumbnails.hpp"
#include <QGuiApplication>
#include <xcb/composite.h>
#include <chrono>
#include <iostream>
#include <thread>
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
    QGuiApplication app(argc, argv); // QImage only; X is used directly
    int n = 0;
    xcb_connection_t *c = xcb_connect(nullptr, &n);
    CHECK(c && !xcb_connection_has_error(c));
    xcb_screen_t *s = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
    auto settle = [&]
    {
        xcb_flush(c);
        for (int i = 0; i < 10; ++i)
        {
            free(xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
            while (auto e = xcb_poll_for_event(c))
                free(e);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    };
    // The pattern pixmap: left half red, right half blue.
    const uint16_t W = 400, H = 300;
    xcb_pixmap_t pattern = xcb_generate_id(c);
    xcb_create_pixmap(c, s->root_depth, pattern, s->root, W, H);
    xcb_gcontext_t gc = xcb_generate_id(c);
    uint32_t red = 0xff0000, blue = 0x0000ff;
    xcb_create_gc(c, gc, pattern, XCB_GC_FOREGROUND, &red);
    xcb_rectangle_t left{0, 0, W / 2, H}, right{W / 2, 0, W / 2, H};
    xcb_poly_fill_rectangle(c, pattern, gc, 1, &left);
    xcb_change_gc(c, gc, XCB_GC_FOREGROUND, &blue);
    xcb_poly_fill_rectangle(c, pattern, gc, 1, &right);
    xcb_window_t w = xcb_generate_id(c);
    xcb_create_window(c, XCB_COPY_FROM_PARENT, w, s->root, 50, 50, W, H, 0,
                      XCB_WINDOW_CLASS_INPUT_OUTPUT, s->root_visual, XCB_CW_BACK_PIXMAP, &pattern);
    xcb_map_window(c, w);
    settle();

    {
    luvarek::Thumbnails thumbs(c, s->root);
    CHECK(thumbs.available()); // Xvfb has Composite and Render
    CHECK(luvarek::Thumbnails::fitted(QSize(400, 300), QSize(200, 200)) == QSize(200, 150));
    CHECK(luvarek::Thumbnails::fitted(QSize(100, 50), QSize(200, 200)) == QSize(100, 50));
    auto isRed = [](QRgb p) { return qRed(p) > 200 && qBlue(p) < 60 && qGreen(p) < 60; };
    auto isBlue = [](QRgb p) { return qBlue(p) > 200 && qRed(p) < 60 && qGreen(p) < 60; };
    // 1. Visible: scaled on the server (several halvings and a last step).
    QImage img = thumbs.grab(w, QSize(90, 90));
    CHECK(!img.isNull() && img.size() == QSize(90, 67));
    CHECK(isRed(img.pixel(10, 33)) && isBlue(img.pixel(80, 33)));
    CHECK(qAlpha(img.pixel(10, 33)) == 255);
    CHECK(thumbs.redirected(w));
    // 2. Covered by another window: still its own contents.
    xcb_window_t cover = xcb_generate_id(c);
    uint32_t green = 0x00ff00;
    xcb_create_window(c, XCB_COPY_FROM_PARENT, cover, s->root, 0, 0, 600, 500, 0,
                      XCB_WINDOW_CLASS_INPUT_OUTPUT, s->root_visual, XCB_CW_BACK_PIXEL, &green);
    xcb_map_window(c, cover);
    settle();
    img = thumbs.grab(w, QSize(200, 200));
    CHECK(img.size() == QSize(200, 150));
    CHECK(isRed(img.pixel(20, 75)) && isBlue(img.pixel(180, 75)));
    // 3. Full size: no scaling needed.
    img = thumbs.grab(w, QSize(1000, 1000));
    CHECK(img.size() == QSize(W, H) && isRed(img.pixel(5, 5)) && isBlue(img.pixel(395, 295)));
    // 4. Unmapped: no picture now, the last one is kept.
    xcb_unmap_window(c, w);
    settle();
    CHECK(thumbs.grab(w, QSize(90, 90)).isNull());
    CHECK(thumbs.cached(w).size() == QSize(W, H));
    // 5. Expiry undoes the redirection; a gone window loses its picture.
    thumbs.expire(-1);
    CHECK(!thumbs.redirected(w));
    thumbs.retain({});
    CHECK(thumbs.cached(w).isNull());
    // 6. A snapshot leaves nothing redirected.
    xcb_map_window(c, w);
    settle();
    img = thumbs.snapshot(w, QSize(100, 100));
    CHECK(img.size() == QSize(100, 75) && isRed(img.pixel(10, 37)) && !thumbs.redirected(w));
    // 7. A window that does not exist.
    CHECK(thumbs.grab(0x7fffff, QSize(90, 90)).isNull());
    // 8. A second connection can read an already-composited window without
    // adding its own automatic redirection (the Flow path).
    auto *redirectError = xcb_request_check(c, xcb_composite_redirect_window_checked(
        c, w, XCB_COMPOSITE_REDIRECT_MANUAL));
    CHECK(!redirectError);
    xcb_clear_area(c, 0, w, 0, 0, W, H);
    settle();
    auto *reader = xcb_connect(nullptr, nullptr);
    CHECK(reader && !xcb_connection_has_error(reader));
    {
        luvarek::Thumbnails flow(reader, s->root);
        img = flow.composedSnapshot(w, QSize(100,100));
        CHECK(img.size() == QSize(100,75));
        CHECK(isRed(img.pixel(10,37)) && isBlue(img.pixel(90,37)));
        CHECK(!flow.redirected(w));
        CHECK(flow.composedSnapshot(0x7fffff, QSize(100,100)).isNull());
    }
    xcb_disconnect(reader);
    xcb_composite_unredirect_window(c,w,XCB_COMPOSITE_REDIRECT_MANUAL);
    } // destroy Thumbnails before disconnecting its borrowed XCB connection
    xcb_disconnect(c);
    std::cout << "PASS: window thumbnails\n";
    return 0;
}
