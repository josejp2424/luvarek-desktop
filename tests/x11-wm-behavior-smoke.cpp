// SPDX-License-Identifier: GPL-3.0-or-later
// dev21 window-manager behaviour, driven with real XTest pointer and keyboard input.
#include "engine.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>
#include <xcb/xcb.h>
#include <xcb/xtest.h>
template <class T> using R = std::unique_ptr<T, decltype(&std::free)>;
#define GET(T, e) R<T>((e), &std::free)
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " << #x << '\n';                           \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int main()
{
    constexpr int B = 4, T = 36; // frame border, title height
    luvarek::Engine wm(2, B, T);
    int logoutRequests = 0, switcherShown = 0, menus = 0;
    xcb_window_t menuWindow = 0;
    wm.launchLogout = [&] { ++logoutRequests; };
    wm.switcherShow = [&](const std::vector<luvarek::Engine::WindowInfo> &, int)
    { ++switcherShown; };
    wm.windowMenu = [&](xcb_window_t w, int, int, const luvarek::Engine::MenuState &)
    {
        ++menus;
        menuWindow = w;
    };
    CHECK(wm.start());
    auto c = xcb_connect(nullptr, nullptr);
    CHECK(!xcb_connection_has_error(c));
    auto s = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
    const auto root = s->root;
    const int SW = s->width_in_pixels, SH = s->height_in_pixels;
    auto atom = [&](const char *n)
    {
        auto r = GET(xcb_intern_atom_reply_t,
                     xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, std::strlen(n), n), nullptr));
        return r->atom;
    };
    auto wait = [&](int rounds = 12)
    {
        xcb_flush(c);
        for (int i = 0; i < rounds; ++i)
        {
            auto sync = GET(xcb_get_input_focus_reply_t,
                            xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
            wm.dispatch();
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    };
    auto property = [&](xcb_window_t w, const char *n)
    {
        auto r = GET(xcb_get_property_reply_t,
                     xcb_get_property_reply(
                         c, xcb_get_property(c, 0, w, atom(n), XCB_GET_PROPERTY_TYPE_ANY, 0, 1024),
                         nullptr));
        std::vector<uint32_t> v;
        if (r && r->format == 32)
        {
            auto p = static_cast<uint32_t *>(xcb_get_property_value(r.get()));
            v.assign(p, p + xcb_get_property_value_length(r.get()) / 4);
        }
        return v;
    };
    auto hasState = [&](xcb_window_t w, const char *n)
    {
        auto v = property(w, "_NET_WM_STATE");
        return std::find(v.begin(), v.end(), atom(n)) != v.end();
    };
    auto active = [&] { return property(root, "_NET_ACTIVE_WINDOW").at(0); };
    auto parent = [&](xcb_window_t w)
    {
        auto r =
            GET(xcb_query_tree_reply_t, xcb_query_tree_reply(c, xcb_query_tree(c, w), nullptr));
        return r ? r->parent : 0;
    };
    auto mapped = [&](xcb_window_t w)
    {
        auto r = GET(xcb_get_window_attributes_reply_t,
                     xcb_get_window_attributes_reply(c, xcb_get_window_attributes(c, w), nullptr));
        return r && r->map_state == XCB_MAP_STATE_VIEWABLE;
    };
    struct Geo
    {
        int x, y, w, h;
    };
    auto geo = [&](xcb_window_t w)
    {
        auto r = GET(xcb_get_geometry_reply_t,
                     xcb_get_geometry_reply(c, xcb_get_geometry(c, w), nullptr));
        return r ? Geo{r->x, r->y, r->width, r->height} : Geo{-1, -1, -1, -1};
    };
    auto above = [&](xcb_window_t upper, xcb_window_t lower)
    {
        auto r =
            GET(xcb_query_tree_reply_t, xcb_query_tree_reply(c, xcb_query_tree(c, root), nullptr));
        auto *p = xcb_query_tree_children(r.get());
        auto *e = p + xcb_query_tree_children_length(r.get());
        return std::find(p, e, upper) > std::find(p, e, lower);
    };
    auto msg = [&](xcb_window_t w, const char *n, uint32_t a, uint32_t b = 0, uint32_t d = 0,
                   uint32_t e4 = 0, uint32_t e5 = 0)
    {
        xcb_client_message_event_t e{};
        e.response_type = XCB_CLIENT_MESSAGE;
        e.format = 32;
        e.window = w;
        e.type = atom(n);
        e.data.data32[0] = a;
        e.data.data32[1] = b;
        e.data.data32[2] = d;
        e.data.data32[3] = e4;
        e.data.data32[4] = e5;
        xcb_send_event(c, 0, root,
                       XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
                       reinterpret_cast<char *>(&e));
        wait();
    };
    auto create = [&](int x, int y, int w, int h)
    {
        auto win = xcb_generate_id(c);
        uint32_t bg = s->white_pixel;
        xcb_create_window(c, XCB_COPY_FROM_PARENT, win, root, x, y, w, h, 0,
                          XCB_WINDOW_CLASS_INPUT_OUTPUT, s->root_visual, XCB_CW_BACK_PIXEL, &bg);
        return win;
    };
    auto map = [&](xcb_window_t w)
    {
        xcb_map_window(c, w);
        wait();
        return w;
    };
    auto setAtoms = [&](xcb_window_t w, const char *n, std::vector<const char *> names)
    {
        std::vector<uint32_t> v;
        for (auto x : names)
            v.push_back(atom(x));
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom(n), XCB_ATOM_ATOM, 32, v.size(),
                            v.data());
    };
    auto sizeHints = [&](xcb_window_t w, uint32_t flags, int minW, int minH, int maxW, int maxH)
    {
        uint32_t h[18]{};
        h[0] = flags;
        h[5] = minW;
        h[6] = minH;
        h[7] = maxW;
        h[8] = maxH;
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, XCB_ATOM_WM_NORMAL_HINTS,
                            XCB_ATOM_WM_SIZE_HINTS, 32, 18, h);
    };
    // XTest input
    auto keycode = [&](uint32_t sym)
    {
        auto setup = xcb_get_setup(c);
        int count = setup->max_keycode - setup->min_keycode + 1;
        auto r = GET(xcb_get_keyboard_mapping_reply_t,
                     xcb_get_keyboard_mapping_reply(
                         c, xcb_get_keyboard_mapping(c, setup->min_keycode, count), nullptr));
        auto syms = xcb_get_keyboard_mapping_keysyms(r.get());
        for (int i = 0; i < count; ++i)
            if (syms[i * r->keysyms_per_keycode] == sym)
                return uint8_t(setup->min_keycode + i);
        return uint8_t(0);
    };
    auto fake = [&](uint8_t type, uint8_t detail, int x = 0, int y = 0)
    {
        xcb_test_fake_input(c, type, detail, XCB_CURRENT_TIME, root, int16_t(x), int16_t(y), 0);
        wait(6);
    };
    auto moveTo = [&](int x, int y) { fake(XCB_MOTION_NOTIFY, 0, x, y); };
    auto press = [&](uint8_t button = 1) { fake(XCB_BUTTON_PRESS, button); };
    auto releaseButton = [&](uint8_t button = 1) { fake(XCB_BUTTON_RELEASE, button); };
    auto dragTo = [&](int x0, int y0, int x1, int y1)
    {
        moveTo(x0, y0);
        press();
        for (int i = 1; i <= 4; ++i)
            moveTo(x0 + (x1 - x0) * i / 4, y0 + (y1 - y0) * i / 4);
        releaseButton();
        wait();
    };
    const uint8_t kSuper = keycode(0xffeb), kAlt = keycode(0xffe9), kCtrl = keycode(0xffe3),
                  kTab = keycode(0xff09), kLeft = keycode(0xff51), kDown = keycode(0xff54),
                  kEsc = keycode(0xff1b), kD = keycode(0x64), kRight = keycode(0xff53),
                  kUp = keycode(0xff52);
    CHECK(kSuper && kAlt && kCtrl && kTab && kLeft && kDown && kEsc && kD && kRight && kUp);
    auto chord = [&](std::vector<uint8_t> keys)
    {
        for (auto k : keys)
            fake(XCB_KEY_PRESS, k);
        for (auto i = keys.rbegin(); i != keys.rend(); ++i)
            fake(XCB_KEY_RELEASE, *i);
        wait();
    };

    // 1. Advertised protocol
    auto supported = property(root, "_NET_SUPPORTED");
    for (auto n : {"_NET_WM_MOVERESIZE", "_NET_MOVERESIZE_WINDOW", "_GTK_FRAME_EXTENTS",
                   "_NET_WM_STATE_ABOVE", "_NET_SHOWING_DESKTOP", "_NET_WM_STATE_FOCUSED"})
        CHECK(std::find(supported.begin(), supported.end(), atom(n)) != supported.end());

    // 2. Top panel strut
    auto dock = create(0, 0, SW, 30);
    setAtoms(dock, "_NET_WM_WINDOW_TYPE", {"_NET_WM_WINDOW_TYPE_DOCK"});
    uint32_t strut[12] = {0, 0, 30, 0, 0, 0, 0, 0, 0, uint32_t(SW - 1), 0, 0};
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, dock, atom("_NET_WM_STRUT_PARTIAL"),
                        XCB_ATOM_CARDINAL, 32, 12, strut);
    map(dock);
    CHECK(property(root, "_NET_WORKAREA").at(1) == 30);

    // 3. A window mapped at 0,0 is centred in the work area, below the panel.
    auto a = map(create(0, 0, 400, 300));
    auto fa = geo(parent(a));
    CHECK(fa.y >= 30);
    CHECK(std::abs(fa.x + fa.w / 2 - SW / 2) <= 2);
    CHECK(std::abs(fa.y + fa.h / 2 - (30 + (SH - 30) / 2)) <= 2);
    CHECK(active() == a);
    CHECK(hasState(a, "_NET_WM_STATE_FOCUSED"));

    // 4. WM_NORMAL_HINTS min/max are respected for client requests.
    auto hinted = create(60, 80, 320, 240);
    sizeHints(hinted, 16 | 32, 300, 200, 500, 400);
    map(hinted);
    uint32_t small[] = {100, 100};
    xcb_configure_window(c, hinted, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, small);
    wait();
    CHECK(geo(hinted).w == 300 && geo(hinted).h == 200);
    uint32_t big[] = {900, 900};
    xcb_configure_window(c, hinted, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, big);
    wait();
    CHECK(geo(hinted).w == 500 && geo(hinted).h == 400);
    // A fixed-size window refuses maximization.
    auto fixed = create(500, 300, 200, 150);
    sizeHints(fixed, 16 | 32, 200, 150, 200, 150);
    map(fixed);
    msg(fixed, "_NET_WM_STATE", 1, atom("_NET_WM_STATE_MAXIMIZED_VERT"),
        atom("_NET_WM_STATE_MAXIMIZED_HORZ"));
    CHECK(!hasState(fixed, "_NET_WM_STATE_MAXIMIZED_VERT") && geo(fixed).w == 200);
    xcb_destroy_window(c, fixed);
    xcb_destroy_window(c, hinted);
    wait();

    // 5. Transient dialogs: centred on the parent, skip the taskbar, stay above it,
    //    and are minimized and restored with it.
    msg(a, "_NET_ACTIVE_WINDOW", 2);
    auto dialog = create(0, 0, 200, 100);
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, dialog, XCB_ATOM_WM_TRANSIENT_FOR,
                        XCB_ATOM_WINDOW, 32, 1, &a);
    map(dialog);
    fa = geo(parent(a));
    auto fd = geo(parent(dialog));
    CHECK(std::abs((fd.x + fd.w / 2) - (fa.x + fa.w / 2)) <= 2);
    CHECK(std::abs((fd.y + fd.h / 2) - (fa.y + fa.h / 2)) <= 2);
    CHECK(hasState(dialog, "_NET_WM_STATE_SKIP_TASKBAR"));
    CHECK(above(parent(dialog), parent(a)));
    CHECK(active() == dialog);
    msg(a, "_NET_ACTIVE_WINDOW", 2); // clicking the parent keeps the dialog on top
    CHECK(above(parent(dialog), parent(a)));
    msg(a, "WM_CHANGE_STATE", 3);
    CHECK(!mapped(a) && !mapped(dialog));
    msg(a, "_NET_ACTIVE_WINDOW", 2);
    CHECK(mapped(a) && mapped(dialog));
    xcb_destroy_window(c, dialog);
    wait();
    CHECK(active() == a);

    // 6. States set before mapping are kept (they used to be overwritten).
    auto keep = create(700, 400, 200, 120);
    setAtoms(keep, "_NET_WM_STATE", {"_NET_WM_STATE_ABOVE", "_NET_WM_STATE_SKIP_TASKBAR"});
    map(keep);
    CHECK(hasState(keep, "_NET_WM_STATE_ABOVE") && hasState(keep, "_NET_WM_STATE_SKIP_TASKBAR"));
    msg(a, "_NET_ACTIVE_WINDOW", 2);
    CHECK(above(parent(keep), parent(a)));
    xcb_destroy_window(c, keep);
    wait();

    // 7. Left-edge resize grows to the left and keeps the right edge fixed.
    auto f = map(create(300, 260, 300, 200));
    auto ff = geo(parent(f));
    const int right = ff.x + ff.w;
    dragTo(ff.x + 1, ff.y + 120, ff.x - 49, ff.y + 120);
    ff = geo(parent(f));
    CHECK(geo(f).w == 350);
    CHECK(ff.x + ff.w == right);
    // Bottom-right corner
    dragTo(ff.x + ff.w - 1, ff.y + ff.h - 1, ff.x + ff.w + 29, ff.y + ff.h + 19);
    CHECK(geo(f).w == 380 && geo(f).h == 220);

    // 8. _NET_WM_MOVERESIZE (client-side decorations) moves the window.
    ff = geo(parent(f));
    const int px = ff.x + 100, py = ff.y + 80;
    moveTo(px, py);
    press();
    msg(f, "_NET_WM_MOVERESIZE", uint32_t(px), uint32_t(py), 8, 1, 1);
    for (int i = 1; i <= 4; ++i)
        moveTo(px + 25 * i, py + 10 * i);
    releaseButton();
    wait();
    auto moved = geo(parent(f));
    CHECK(moved.x == ff.x + 100 && moved.y == ff.y + 40);
    // ...and resizes from the left edge (direction 7).
    ff = moved;
    const int r2 = ff.x + ff.w;
    moveTo(ff.x + 2, ff.y + 100);
    press();
    msg(f, "_NET_WM_MOVERESIZE", uint32_t(ff.x + 2), uint32_t(ff.y + 100), 7, 1, 1);
    for (int i = 1; i <= 4; ++i)
        moveTo(ff.x + 2 - 10 * i, ff.y + 100);
    releaseButton();
    wait();
    ff = geo(parent(f));
    CHECK(geo(f).w == 420 && ff.x + ff.w == r2);

    // 9. Double click on the title bar maximizes and restores.
    auto title = [&](xcb_window_t w)
    {
        auto g = geo(parent(w));
        return std::pair<int, int>{g.x + g.w / 2 - 60, g.y + T / 2};
    };
    auto [tx, ty] = title(f);
    moveTo(tx, ty);
    press();
    releaseButton();
    press();
    releaseButton();
    wait();
    CHECK(hasState(f, "_NET_WM_STATE_MAXIMIZED_VERT"));
    CHECK(geo(f).w == SW - 2 * B && geo(parent(f)).y == 30);
    std::tie(tx, ty) = title(f);
    moveTo(tx, ty);
    press();
    releaseButton();
    press();
    releaseButton();
    wait();
    CHECK(!hasState(f, "_NET_WM_STATE_MAXIMIZED_VERT") && geo(f).w == 420);

    // 10. Dragging a maximized window by its title restores its size.
    msg(f, "_NET_WM_STATE", 1, atom("_NET_WM_STATE_MAXIMIZED_VERT"),
        atom("_NET_WM_STATE_MAXIMIZED_HORZ"));
    CHECK(geo(f).w == SW - 2 * B);
    std::tie(tx, ty) = title(f);
    dragTo(tx, ty, tx, ty + 150);
    CHECK(!hasState(f, "_NET_WM_STATE_MAXIMIZED_VERT") && geo(f).w == 420);

    // 11. Super+arrows: halves, dev28 quarters, and back to the size before tiling.
    const auto beforeTile = geo(parent(f));
    const int AH = SH - 30, half = SW / 2, halfH = AH / 2;
    msg(f, "_NET_ACTIVE_WINDOW", 2);
    chord({kSuper, kLeft});
    auto tiled = geo(parent(f));
    CHECK(tiled.x == 0 && tiled.y == 30 && tiled.w == half && tiled.h == AH);
    chord({kSuper, kDown}); // left half → bottom-left quarter
    tiled = geo(parent(f));
    CHECK(tiled.x == 0 && tiled.y == 30 + halfH && tiled.w == half && tiled.h == AH - halfH);
    chord({kSuper, kUp}); // → left half
    chord({kSuper, kUp}); // → top-left quarter
    tiled = geo(parent(f));
    CHECK(tiled.x == 0 && tiled.y == 30 && tiled.w == half && tiled.h == halfH);
    chord({kSuper, kRight}); // → top-right quarter
    tiled = geo(parent(f));
    CHECK(tiled.x == half && tiled.y == 30 && tiled.w == SW - half && tiled.h == halfH);
    chord({kSuper, kDown}); // → right half
    tiled = geo(parent(f));
    CHECK(tiled.x == half && tiled.h == AH);
    chord({kSuper, kLeft}); // right half → restore
    auto restored = geo(parent(f));
    CHECK(restored.x == beforeTile.x && restored.w == beforeTile.w);

    // 12. Dragging to the left screen edge tiles on release; restoring returns the
    //     window to where it was before the drag, not half off-screen.
    const auto beforeDrag = geo(parent(f));
    std::tie(tx, ty) = title(f);
    dragTo(tx, ty, 0, std::max(ty + 40, SH / 2));
    tiled = geo(parent(f));
    CHECK(tiled.x == 0 && tiled.w == SW / 2 && tiled.y == 30 && tiled.h == AH);
    chord({kSuper, kRight}); // left half → restore
    restored = geo(parent(f));
    CHECK(restored.x == beforeDrag.x && restored.y == beforeDrag.y && restored.w == beforeDrag.w);

    // 12b. dev28: the top-left and bottom-right corners give quarters. (A pause first: the
    //      title is where the last press was, which would count as a double click.)
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    std::tie(tx, ty) = title(f);
    dragTo(tx, ty, 0, 40);
    tiled = geo(parent(f));
    CHECK(tiled.x == 0 && tiled.y == 30 && tiled.w == half && tiled.h == halfH);
    wm.perform(f, luvarek::Engine::Action::ToggleMaximize); // restores a tiled window
    wait();
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    std::tie(tx, ty) = title(f);
    dragTo(tx, ty, SW - 1, SH - 1);
    tiled = geo(parent(f));
    CHECK(tiled.x == half && tiled.y == 30 + halfH && tiled.w == SW - half);
    wm.perform(f, luvarek::Engine::Action::ToggleMaximize);
    wait();
    restored = geo(parent(f));
    CHECK(restored.x == beforeDrag.x && restored.w == beforeDrag.w);

    // 12c. dev28: two tiled windows side by side; dragging the edge between them
    //      resizes both, and the outer edges stay at the screen sides.
    msg(f, "_NET_ACTIVE_WINDOW", 2);
    chord({kSuper, kLeft});
    msg(a, "_NET_ACTIVE_WINDOW", 2);
    chord({kSuper, kRight});
    CHECK(geo(parent(a)).x == half);
    msg(f, "_NET_ACTIVE_WINDOW", 2);
    dragTo(half - 1, SH / 2, half + 100, SH / 2);
    const auto pairL = geo(parent(f)), pairR = geo(parent(a));
    CHECK(pairL.x == 0 && std::abs(pairL.w - (half + 100)) <= 2);
    CHECK(pairR.x == pairL.x + pairL.w && pairR.x + pairR.w == SW && pairR.h == AH);

    // 12d. dev28: title height and frame border change live. Tiled windows keep their
    //      place; _NET_FRAME_EXTENTS follows.
    wm.setFrameMetrics(6, 44);
    wait();
    auto ext = property(a, "_NET_FRAME_EXTENTS");
    CHECK(ext.size() == 4 && ext[0] == 6 && ext[2] == 44);
    CHECK(geo(parent(a)).x == pairR.x && geo(parent(a)).w == pairR.w);
    CHECK(geo(a).x == 6 && geo(a).y == 44);
    wm.setFrameMetrics(B, T);
    wait();
    CHECK(property(a, "_NET_FRAME_EXTENTS").at(2) == uint32_t(T));
    wm.perform(a, luvarek::Engine::Action::ToggleMaximize);
    wm.perform(f, luvarek::Engine::Action::ToggleMaximize);
    wait();

        // 12e. dev29: shortcuts changed while running: tile-left moves to Super+J, a command
    //      shortcut on Super+E, and Super+Left does nothing any more.
    {
        const auto kJ = keycode(0x6a), kE = keycode(0x65);
        CHECK(kJ && kE);
        int launched = -1;
        wm.launchCustom = [&](int i) { launched = i; };
        auto next = luvarek::Engine::defaultBindings;
        for (auto &b : next)
            if (b.action == luvarek::Engine::Bind::TileLeft)
                b.sym = 0x6a;
        next.push_back({0x65, 64, luvarek::Engine::Bind::Custom, 0});
        wm.setBindings(next);
        wait();
        msg(f, "_NET_ACTIVE_WINDOW", 2);
        const auto beforeKeys = geo(parent(f));
        chord({kSuper, kLeft});
        CHECK(geo(parent(f)).x == beforeKeys.x); // no longer bound
        chord({kSuper, kJ});
        CHECK(geo(parent(f)).x == 0 && geo(parent(f)).w == half);
        chord({kSuper, kE});
        CHECK(launched == 0);
        chord({kSuper, kRight}); // restore
        wm.setBindings(luvarek::Engine::defaultBindings);
        wait();
    }

    // 12f. dev30: Super tapped alone opens the overview (XInput 2 raw events, nothing
    //      grabbed); Super+key, Ctrl+Super and a held Super do not; Super+W does.
    int overviews = 0;
    int overviewGrabFailures = 0;
    wm.launchOverview = [&] {
        ++overviews;
        // Mimic the real panel's keyboardFree check on a separate X connection.
        auto g = GET(xcb_grab_keyboard_reply_t, xcb_grab_keyboard_reply(c,
            xcb_grab_keyboard(c, 0, root, XCB_CURRENT_TIME, XCB_GRAB_MODE_ASYNC,
                              XCB_GRAB_MODE_ASYNC), nullptr));
        if (!g || g->status != XCB_GRAB_STATUS_SUCCESS) ++overviewGrabFailures;
        else { xcb_ungrab_keyboard(c, XCB_CURRENT_TIME); xcb_flush(c); }
    };
    if (wm.tapsAvailable())
    {
        const auto kW = keycode(0x77);
        CHECK(kW);
        chord({kSuper});
        CHECK(overviews == 1);
        CHECK(overviewGrabFailures == 0);
        chord({kSuper, kLeft});
        chord({kSuper, kRight}); // undo the tile
        CHECK(overviews == 1);
        chord({kCtrl, kSuper});
        CHECK(overviews == 1);
        fake(XCB_KEY_PRESS, kSuper);
        wait(170); // about 0.7 s: held too long to be a tap
        fake(XCB_KEY_RELEASE, kSuper);
        wait();
        CHECK(overviews == 1);
        fake(XCB_KEY_PRESS, kSuper);
        fake(XCB_KEY_PRESS, kW);
        wait(170); // hold through autorepeat: no opening until release
        CHECK(overviews == 1);
        fake(XCB_KEY_RELEASE, kW);
        wait();
        CHECK(overviews == 2);
        CHECK(overviewGrabFailures == 0);
        fake(XCB_KEY_RELEASE, kSuper);
        wait();
        CHECK(overviews == 2); // no second activation on Super release
        // Releasing the modifier before W must not lose or double-fire the shortcut.
        fake(XCB_KEY_PRESS, kSuper);
        fake(XCB_KEY_PRESS, kW);
        fake(XCB_KEY_RELEASE, kSuper);
        CHECK(overviews == 2);
        fake(XCB_KEY_RELEASE, kW);
        wait();
        CHECK(overviews == 3);
        CHECK(overviewGrabFailures == 0);
        chord({kSuper, kW});
        CHECK(overviews == 4);
        CHECK(overviewGrabFailures == 0);
        // Fast tap: the WM may see all four events in a single dispatch batch.
        xcb_test_fake_input(c, XCB_KEY_PRESS, kSuper, XCB_CURRENT_TIME, root, 0, 0, 0);
        xcb_test_fake_input(c, XCB_KEY_PRESS, kW, XCB_CURRENT_TIME, root, 0, 0, 0);
        xcb_test_fake_input(c, XCB_KEY_RELEASE, kW, XCB_CURRENT_TIME, root, 0, 0, 0);
        xcb_test_fake_input(c, XCB_KEY_RELEASE, kSuper, XCB_CURRENT_TIME, root, 0, 0, 0);
        wait();
        CHECK(overviews == 5);
        CHECK(overviewGrabFailures == 0);
    }
    else
        std::cout << "SKIP 12f: no XInput 2.1 here\n";
    overviews = 0;

    // 13. Super+drag moves from anywhere inside the window.
    ff = geo(parent(f));
    fake(XCB_KEY_PRESS, kSuper);
    dragTo(ff.x + 150, ff.y + 120, ff.x + 90, ff.y + 100);
    fake(XCB_KEY_RELEASE, kSuper);
    wait();
    moved = geo(parent(f));
    CHECK(moved.x == ff.x - 60 && moved.y == ff.y - 20);
    CHECK(overviews == 0); // Super+drag is no tap

    // 14. Alt+Tab follows the most-recently-used order.
    msg(a, "_NET_ACTIVE_WINDOW", 2);
    msg(f, "_NET_ACTIVE_WINDOW", 2);
    CHECK(active() == f);
    fake(XCB_KEY_PRESS, kAlt);
    fake(XCB_KEY_PRESS, kTab);
    fake(XCB_KEY_RELEASE, kTab);
    CHECK(switcherShown == 1);
    fake(XCB_KEY_RELEASE, kAlt);
    wait();
    CHECK(active() == a);
    chord({kAlt, kTab});
    CHECK(active() == f);
    // Escape cancels the switch.
    fake(XCB_KEY_PRESS, kAlt);
    fake(XCB_KEY_PRESS, kTab);
    fake(XCB_KEY_RELEASE, kTab);
    fake(XCB_KEY_PRESS, kEsc);
    fake(XCB_KEY_RELEASE, kEsc);
    fake(XCB_KEY_RELEASE, kAlt);
    wait();
    CHECK(active() == f);

    // 15. Ctrl+Alt+Esc asks for the logout dialog instead of ending the session.
    chord({kCtrl, kAlt, kEsc});
    CHECK(logoutRequests == 1);
    CHECK(!property(root, "_NET_SUPPORTING_WM_CHECK").empty());
    CHECK(wm.dispatch());

    // 16. Super+D shows the desktop and brings the windows back.
    chord({kSuper, kD});
    CHECK(!mapped(a) && !mapped(f));
    CHECK(property(root, "_NET_SHOWING_DESKTOP").at(0) == 1);
    chord({kSuper, kD});
    CHECK(mapped(a) && mapped(f));
    CHECK(property(root, "_NET_SHOWING_DESKTOP").at(0) == 0);

    // 17. Right click on the title bar opens the window menu (on release).
    std::tie(tx, ty) = title(f);
    moveTo(tx, ty);
    press(3);
    CHECK(menus == 0);
    releaseButton(3);
    wait();
    CHECK(menus == 1 && menuWindow == f);
    // Menu actions: keep above and move to desktop 2.
    wm.perform(f, luvarek::Engine::Action::ToggleAbove);
    wait();
    CHECK(hasState(f, "_NET_WM_STATE_ABOVE"));
    wm.perform(f, luvarek::Engine::Action::ToDesktop, 1);
    wait();
    CHECK(!mapped(f) && property(f, "_NET_WM_DESKTOP").at(0) == 1);
    msg(f, "_NET_ACTIVE_WINDOW", 2);
    CHECK(mapped(f) && property(root, "_NET_CURRENT_DESKTOP").at(0) == 1);
    msg(root, "_NET_CURRENT_DESKTOP", 0);

    // 18. _NET_WM_USER_TIME 0: mapped without stealing focus, flagged for attention.
    msg(a, "_NET_ACTIVE_WINDOW", 2);
    auto quiet = create(120, 420, 200, 120);
    uint32_t zero = 0;
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, quiet, atom("_NET_WM_USER_TIME"),
                        XCB_ATOM_CARDINAL, 32, 1, &zero);
    map(quiet);
    CHECK(mapped(quiet) && active() == a);
    CHECK(hasState(quiet, "_NET_WM_STATE_DEMANDS_ATTENTION"));

    // 19. Splash screens: undecorated, centred, above normal windows, not in the taskbar.
    auto splash = create(0, 0, 300, 200);
    setAtoms(splash, "_NET_WM_WINDOW_TYPE", {"_NET_WM_WINDOW_TYPE_SPLASH"});
    map(splash);
    CHECK(parent(splash) == root);
    auto sg = geo(splash);
    CHECK(std::abs(sg.x + 150 - SW / 2) <= 2);
    CHECK(hasState(splash, "_NET_WM_STATE_SKIP_TASKBAR"));
    msg(a, "_NET_ACTIVE_WINDOW", 2);
    CHECK(above(splash, parent(a)));

    wm.shutdown();
    CHECK(parent(a) == root && parent(f) == root);
    xcb_disconnect(c);
    std::cout << "PASS: centred placement, size hints, fixed size, transients, kept states, "
                 "edge and corner resize, _NET_WM_MOVERESIZE move/resize, double click, "
                 "drag off maximized, quick tiling (keys and screen edge), quarters, "
                 "paired resize, live frame metrics, Super+drag, "
                 "Alt+Tab MRU and cancel, safe Ctrl+Alt+Esc, show desktop, window menu, "
                 "keep above, move to desktop, focus stealing prevention, splash\n";
    return 0;
}
