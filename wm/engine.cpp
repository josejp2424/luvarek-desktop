// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.hpp"
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <xcb/randr.h>
#include <xcb/xinput.h>
// The generated XCB XKB C header uses the C++ keyword explicit as a field.
// Match the existing panel workaround and keep the macro local to the header.
#define explicit explicit_
#include <xcb/xkb.h>
#undef explicit
#include <xcb/xcb_cursor.h>
namespace luvarek
{
template <class T> using Reply = std::unique_ptr<T, decltype(&std::free)>;
#define REPLY(T, EXPR) Reply<T>((EXPR), &std::free)

namespace
{
constexpr uint32_t XK_space = 0x20, XK_d = 0x64, XK_Tab = 0xff09, XK_Return = 0xff0d,
                   XK_KP_Enter = 0xff8d, XK_Escape = 0xff1b, XK_Left = 0xff51, XK_Up = 0xff52,
                   XK_Right = 0xff53, XK_Down = 0xff54, XK_F2 = 0xffbf, XK_F3 = 0xffc0,
                   XK_F4 = 0xffc1, XK_Alt_L = 0xffe9, XK_Alt_R = 0xffea, XK_Meta_L = 0xffe7,
                   XK_Meta_R = 0xffe8, XK_l = 0x6c, XK_Print = 0xff61, XK_Super_L = 0xffeb,
                   XK_Super_R = 0xffec, XK_w = 0x77;
constexpr uint16_t ModMask =
    XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1 | XCB_MOD_MASK_4;
constexpr uint16_t ButtonsMask =
    XCB_KEY_BUT_MASK_BUTTON_1 | XCB_KEY_BUT_MASK_BUTTON_2 | XCB_KEY_BUT_MASK_BUTTON_3;
constexpr int SnapDistance = 12, DragThreshold = 4, CornerSize = 16, TopEdge = 3;
constexpr xcb_timestamp_t DoubleClickMs = 400;
constexpr std::initializer_list<uint16_t> LockCombos = {0, XCB_MOD_MASK_LOCK, XCB_MOD_MASK_2,
                                                        XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2};
bool overlaps(uint32_t a0, uint32_t a1, int b0, int b1)
{
    return int64_t(a0) <= b1 && int64_t(a1) >= b0;
}
} // namespace

// Ctrl+Alt+Esc opens the logout dialog; it never ends the session by itself.
const std::vector<Engine::Binding> Engine::defaultBindings = {
    {XK_space, XCB_MOD_MASK_4, Bind::Menu},
    {XK_F2, XCB_MOD_MASK_1, Bind::Run},
    {XK_space, XCB_MOD_MASK_1, Bind::Run}, // dev28: the launcher, as on other desktops
    {XK_F3, XCB_MOD_MASK_1, Bind::WindowMenu},
    {XK_F4, XCB_MOD_MASK_1, Bind::Close},
    {XK_Left, XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1, Bind::PrevDesktop},
    {XK_Right, XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1, Bind::NextDesktop},
    {XK_Escape, XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1, Bind::Logout},
    {XK_Tab, XCB_MOD_MASK_1, Bind::Switch},
    {XK_Tab, XCB_MOD_MASK_1 | XCB_MOD_MASK_SHIFT, Bind::SwitchBack},
    {XK_Left, XCB_MOD_MASK_4, Bind::TileLeft},
    {XK_Right, XCB_MOD_MASK_4, Bind::TileRight},
    {XK_Up, XCB_MOD_MASK_4, Bind::Maximize},
    {XK_Down, XCB_MOD_MASK_4, Bind::RestoreOrMinimize},
    {XK_d, XCB_MOD_MASK_4, Bind::ShowDesktop},
    {XK_Left, XCB_MOD_MASK_4 | XCB_MOD_MASK_SHIFT, Bind::MonitorLeft},
    {XK_Right, XCB_MOD_MASK_4 | XCB_MOD_MASK_SHIFT, Bind::MonitorRight},
    // dev26: lock and screenshots.
    {XK_l, XCB_MOD_MASK_4, Bind::Lock},
    {XK_Print, 0, Bind::ScreenshotFull},
    {XK_Print, XCB_MOD_MASK_1, Bind::ScreenshotWindow},
        {XK_Print, XCB_MOD_MASK_SHIFT, Bind::ScreenshotArea},
    {0x76 /* v */, XCB_MOD_MASK_4, Bind::Clipboard}, // dev29
    {XK_Super_L, 0, Bind::Overview},                 // dev30: Super tapped alone
    {XK_w, XCB_MOD_MASK_4, Bind::Overview},
};

Engine::Engine(int n, int b, int t)
    : frameBorder(std::clamp(b, 0, 12)), titleHeight(std::clamp(t, 26, 56)),
      desktops(std::clamp(n, 1, 12))
{
}
Engine::~Engine()
{
    shutdown();
}
int Engine::fd() const
{
    return c ? xcb_get_file_descriptor(c) : -1;
}
xcb_atom_t Engine::atom(const char *n)
{
    auto it = atoms.find(n);
    if (it != atoms.end())
        return it->second;
    auto r = REPLY(xcb_intern_atom_reply_t,
                   xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, std::strlen(n), n), nullptr));
    return atoms[n] = r ? r->atom : 0;
}
std::vector<uint32_t> Engine::prop(xcb_window_t w, xcb_atom_t a, xcb_atom_t t)
{
    auto r = REPLY(xcb_get_property_reply_t,
                   xcb_get_property_reply(c, xcb_get_property(c, 0, w, a, t, 0, 4096), nullptr));
    if (!r || r->format != 32)
        return {};
    auto p = static_cast<uint32_t *>(xcb_get_property_value(r.get()));
    return {p, p + xcb_get_property_value_length(r.get()) / 4};
}
std::string Engine::text(xcb_window_t w, xcb_atom_t a)
{
    auto r =
        REPLY(xcb_get_property_reply_t,
              xcb_get_property_reply(
                  c, xcb_get_property(c, 0, w, a, XCB_GET_PROPERTY_TYPE_ANY, 0, 1024), nullptr));
    if (!r || r->format != 8)
        return {};
    return {static_cast<char *>(xcb_get_property_value(r.get())),
            static_cast<size_t>(xcb_get_property_value_length(r.get()))};
}
std::string Engine::windowTitle(xcb_window_t w)
{
    auto n = text(w, atom("_NET_WM_NAME"));
    if (n.empty())
        n = text(w, XCB_ATOM_WM_NAME);
    return n;
}
std::string Engine::windowClass(xcb_window_t w)
{
    // WM_CLASS is "instance\0class\0"; the class names the application.
    auto v = text(w, XCB_ATOM_WM_CLASS);
    auto zero = v.find('\0');
    if (zero == std::string::npos)
        return v;
    auto cls = v.substr(zero + 1);
    if (auto end = cls.find('\0'); end != std::string::npos)
        cls.resize(end);
    return cls.empty() ? v.substr(0, zero) : cls;
}
void Engine::set(xcb_window_t w, const char *n, xcb_atom_t t, const std::vector<uint32_t> &v)
{
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom(n), t, 32, v.size(), v.data());
}
void Engine::name(xcb_window_t w, const char *n, const std::string &v)
{
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom(n), atom("UTF8_STRING"), 8, v.size(),
                        v.data());
}
xcb_cursor_t Engine::cursor(int key)
{
    if (auto it = cursors.find(key); it != cursors.end())
        return it->second;
    if (!cursorContext)
        return XCB_NONE;
    const char *n = "left_ptr";
    switch (key)
    {
    case 16:
        n = "fleur";
        break;
    case EdgeLeft:
        n = "left_side";
        break;
    case EdgeRight:
        n = "right_side";
        break;
    case EdgeTop:
        n = "top_side";
        break;
    case EdgeBottom:
        n = "bottom_side";
        break;
    case EdgeLeft | EdgeTop:
        n = "top_left_corner";
        break;
    case EdgeRight | EdgeTop:
        n = "top_right_corner";
        break;
    case EdgeLeft | EdgeBottom:
        n = "bottom_left_corner";
        break;
    case EdgeRight | EdgeBottom:
        n = "bottom_right_corner";
        break;
    default:
        break;
    }
    return cursors[key] = xcb_cursor_load_cursor(cursorContext, n);
}
uint32_t Engine::keysym(uint8_t code, int column) const
{
    if (code < minKeycode || column >= keysymsPerCode)
        return 0;
    size_t i = size_t(code - minKeycode) * keysymsPerCode + column;
    return i < keysyms.size() ? keysyms[i] : 0;
}

bool Engine::start()
{
    int idx = 0;
    c = xcb_connect(nullptr, &idx);
    if (!c || xcb_connection_has_error(c))
    {
        error = "Cannot connect to X11";
        return false;
    }
    auto it = xcb_setup_roots_iterator(xcb_get_setup(c));
    for (int i = 0; i < idx && it.rem; ++i)
        xcb_screen_next(&it);
    if (!it.rem)
    {
        error = "No X11 screen";
        return false;
    }
    s = it.data;
    root = s->root;
    screenIndex = idx;
    auto setup = xcb_get_setup(c);
    lsb = setup->image_byte_order == XCB_IMAGE_ORDER_LSB_FIRST;
    for (auto f = xcb_setup_pixmap_formats_iterator(setup); f.rem; xcb_format_next(&f))
        if (f.data->depth == s->root_depth)
        {
            bitsPerPixel = f.data->bits_per_pixel;
            scanPad = f.data->scanline_pad;
            break;
        }
    for (auto d = xcb_screen_allowed_depths_iterator(s); d.rem; xcb_depth_next(&d))
        for (auto v = xcb_depth_visuals_iterator(d.data); v.rem; xcb_visualtype_next(&v))
            if (v.data->visual_id == s->root_visual)
            {
                redMask = v.data->red_mask;
                greenMask = v.data->green_mask;
                blueMask = v.data->blue_mask;
            }
    uint32_t mask = XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY |
                    XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
    auto err =
        REPLY(xcb_generic_error_t, xcb_request_check(c, xcb_change_window_attributes_checked(
                                                            c, root, XCB_CW_EVENT_MASK, &mask)));
    if (err)
    {
        error = "Another window manager is running, or root access denied";
        return false;
    }
    owns = true;
    if (xcb_cursor_context_new(c, s, &cursorContext) < 0)
        cursorContext = nullptr;
    if (uint32_t pointer = cursor(0))
        xcb_change_window_attributes(c, root, XCB_CW_CURSOR, &pointer);
    if (auto ext = xcb_get_extension_data(c, &xcb_randr_id); ext && ext->present)
    {
        auto v = REPLY(xcb_randr_query_version_reply_t,
                       xcb_randr_query_version_reply(c, xcb_randr_query_version(c, 1, 5), nullptr));
        if (v)
        {
            randrBase = ext->first_event;
            xcb_randr_select_input(c, root, XCB_RANDR_NOTIFY_MASK_SCREEN_CHANGE);
        }
    }
        // dev30: XInput 2 raw key events, only to see Super taps (nothing is grabbed for them).
    if (auto ext = xcb_get_extension_data(c, &xcb_input_id); ext && ext->present)
    {
        auto v = REPLY(xcb_input_xi_query_version_reply_t,
                       xcb_input_xi_query_version_reply(c, xcb_input_xi_query_version(c, 2, 2),
                                                        nullptr));
        if (v && (v->major_version > 2 || (v->major_version == 2 && v->minor_version >= 1)))
        {
            struct
            {
                xcb_input_event_mask_t head;
                uint32_t mask;
            } m{{XCB_INPUT_DEVICE_ALL_MASTER, 1},
                XCB_INPUT_XI_EVENT_MASK_RAW_KEY_PRESS | XCB_INPUT_XI_EVENT_MASK_RAW_KEY_RELEASE |
                    XCB_INPUT_XI_EVENT_MASK_RAW_BUTTON_PRESS};
            if (!REPLY(xcb_generic_error_t,
                       xcb_request_check(c, xcb_input_xi_select_events_checked(c, root, 1, &m.head))))
                xiOpcode = ext->major_opcode;
        }
    }
    // Detectable autorepeat sends repeated KeyPress events, not synthetic KeyRelease
    // events. Enable it on this WM connection only; other X clients are unaffected.
    if (auto ext = xcb_get_extension_data(c, &xcb_xkb_id); ext && ext->present)
    {
        auto use = REPLY(xcb_xkb_use_extension_reply_t,
                         xcb_xkb_use_extension_reply(c, xcb_xkb_use_extension(
                             c, XCB_XKB_MAJOR_VERSION, XCB_XKB_MINOR_VERSION), nullptr));
        if (use && use->supported)
        {
            constexpr uint32_t flag = XCB_XKB_PER_CLIENT_FLAG_DETECTABLE_AUTO_REPEAT;
            auto flags = REPLY(xcb_xkb_per_client_flags_reply_t,
                              xcb_xkb_per_client_flags_reply(c, xcb_xkb_per_client_flags(
                                  c, XCB_XKB_ID_USE_CORE_KBD, flag, flag, 0, 0, 0), nullptr));
            detectableRepeat = flags && (flags->supported & flag) && (flags->value & flag);
        }
    }
    check = xcb_generate_id(c);
    xcb_create_window(c, XCB_COPY_FROM_PARENT, check, root, -1, -1, 1, 1, 0,
                      XCB_WINDOW_CLASS_INPUT_OUTPUT, s->root_visual, 0, nullptr);
    set(root, "_NET_SUPPORTING_WM_CHECK", XCB_ATOM_WINDOW, {check});
    set(check, "_NET_SUPPORTING_WM_CHECK", XCB_ATOM_WINDOW, {check});
    name(check, "_NET_WM_NAME", "LUVAREK");
    std::vector<uint32_t> supported;
    for (auto n : {"_NET_SUPPORTING_WM_CHECK",
                   "_NET_WM_NAME",
                   "_NET_CLIENT_LIST",
                   "_NET_CLIENT_LIST_STACKING",
                   "_NET_ACTIVE_WINDOW",
                   "_NET_NUMBER_OF_DESKTOPS",
                   "_NET_CURRENT_DESKTOP",
                   "_NET_DESKTOP_NAMES",
                   "_NET_DESKTOP_GEOMETRY",
                   "_NET_DESKTOP_VIEWPORT",
                   "_NET_WORKAREA",
                   "_NET_SHOWING_DESKTOP",
                   "_NET_WM_DESKTOP",
                   "_NET_WM_WINDOW_TYPE",
                   "_NET_WM_WINDOW_TYPE_DESKTOP",
                   "_NET_WM_WINDOW_TYPE_DOCK",
                   "_NET_WM_WINDOW_TYPE_NORMAL",
                   "_NET_WM_WINDOW_TYPE_DIALOG",
                   "_NET_WM_WINDOW_TYPE_UTILITY",
                   "_NET_WM_WINDOW_TYPE_TOOLBAR",
                   "_NET_WM_WINDOW_TYPE_SPLASH",
                   "_NET_WM_WINDOW_TYPE_NOTIFICATION",
                   "_NET_WM_STRUT",
                   "_NET_WM_STRUT_PARTIAL",
                   "_NET_WM_STATE",
                   "_NET_WM_STATE_HIDDEN",
                   "_NET_WM_STATE_FULLSCREEN",
                   "_NET_WM_STATE_MAXIMIZED_VERT",
                   "_NET_WM_STATE_MAXIMIZED_HORZ",
                   "_NET_WM_STATE_ABOVE",
                   "_NET_WM_STATE_BELOW",
                   "_NET_WM_STATE_STICKY",
                   "_NET_WM_STATE_SKIP_TASKBAR",
                   "_NET_WM_STATE_SKIP_PAGER",
                   "_NET_WM_STATE_DEMANDS_ATTENTION",
                   "_NET_WM_STATE_MODAL",
                   "_NET_WM_STATE_FOCUSED",
                   "_NET_WM_ALLOWED_ACTIONS",
                   "_NET_WM_ACTION_MOVE",
                   "_NET_WM_ACTION_RESIZE",
                   "_NET_WM_ACTION_MINIMIZE",
                   "_NET_WM_ACTION_MAXIMIZE_HORZ",
                   "_NET_WM_ACTION_MAXIMIZE_VERT",
                   "_NET_WM_ACTION_FULLSCREEN",
                   "_NET_WM_ACTION_CHANGE_DESKTOP",
                   "_NET_WM_ACTION_CLOSE",
                   "_NET_WM_ACTION_ABOVE",
                   "_NET_WM_ACTION_BELOW",
                   "_NET_WM_ACTION_STICK",
                   "_NET_WM_USER_TIME",
                   "_NET_WM_MOVERESIZE",
                   "_NET_MOVERESIZE_WINDOW",
                   "_NET_CLOSE_WINDOW",
                   "_NET_FRAME_EXTENTS",
                   "_NET_REQUEST_FRAME_EXTENTS",
                   "_GTK_FRAME_EXTENTS"})
        supported.push_back(atom(n));
    set(root, "_NET_SUPPORTED", XCB_ATOM_ATOM, supported);
    set(root, "_NET_NUMBER_OF_DESKTOPS", XCB_ATOM_CARDINAL, {uint32_t(desktops)});
    std::string names;
    for (int i = 1; i <= desktops; ++i)
    {
        names += std::to_string(i);
        names += '\0';
    }
    name(root, "_NET_DESKTOP_NAMES", names);
    set(root, "_NET_CURRENT_DESKTOP", XCB_ATOM_CARDINAL, {0});
    set(root, "_NET_SHOWING_DESKTOP", XCB_ATOM_CARDINAL, {0});
    monitors();
    workarea();
    font = xcb_generate_id(c);
    xcb_open_font(c, font, 5, "fixed");
    gc = xcb_generate_id(c);
    uint32_t vals[] = {s->white_pixel, font};
    xcb_create_gc(c, gc, root, XCB_GC_FOREGROUND | XCB_GC_FONT, vals);
    auto tree =
        REPLY(xcb_query_tree_reply_t, xcb_query_tree_reply(c, xcb_query_tree(c, root), nullptr));
    if (tree)
    {
        auto p = xcb_query_tree_children(tree.get());
        for (int i = 0; i < xcb_query_tree_children_length(tree.get()); ++i)
            manage(p[i], true);
    }
    keys();
    update();
    xcb_flush(c);
    return true;
}

// ---------------------------------------------------------------------------
// Monitors and work areas
// ---------------------------------------------------------------------------
void Engine::monitors()
{
    if (!s)
        return;
    auto g = REPLY(xcb_get_geometry_reply_t,
                   xcb_get_geometry_reply(c, xcb_get_geometry(c, root), nullptr));
    screenW = g ? g->width : s->width_in_pixels;
    screenH = g ? g->height : s->height_in_pixels;
    mons.clear();
    if (randrBase >= 0)
    {
        auto r =
            REPLY(xcb_randr_get_monitors_reply_t,
                  xcb_randr_get_monitors_reply(c, xcb_randr_get_monitors(c, root, 1), nullptr));
        if (r)
            for (auto m = xcb_randr_get_monitors_monitors_iterator(r.get()); m.rem;
                 xcb_randr_monitor_info_next(&m))
                if (m.data->width && m.data->height)
                    mons.push_back({m.data->x, m.data->y, m.data->width, m.data->height});
    }
    if (mons.empty())
        mons.push_back({0, 0, screenW, screenH});
}
int Engine::monitorAt(int x, int y) const
{
    int best = 0;
    long bestDistance = -1;
    for (size_t i = 0; i < mons.size(); ++i)
    {
        const auto &m = mons[i];
        if (m.contains(x, y))
            return int(i);
        long dx = x < m.x ? m.x - x : (x >= m.x + m.w ? x - (m.x + m.w - 1) : 0);
        long dy = y < m.y ? m.y - y : (y >= m.y + m.h ? y - (m.y + m.h - 1) : 0);
        long d = dx * dx + dy * dy;
        if (bestDistance < 0 || d < bestDistance)
        {
            bestDistance = d;
            best = int(i);
        }
    }
    return best;
}
int Engine::monitorFor(const Client &b) const
{
    return monitorAt(b.x + frameW(b) / 2, b.y + frameH(b) / 2);
}
int Engine::monitorAtPointer()
{
    auto q = REPLY(xcb_query_pointer_reply_t,
                   xcb_query_pointer_reply(c, xcb_query_pointer(c, root), nullptr));
    return q ? monitorAt(q->root_x, q->root_y) : 0;
}
void Engine::workarea()
{
    if (!s)
        return;
    int left = 0, right = 0, top = 0, bottom = 0;
    std::vector<std::array<uint32_t, 12>> struts;
    for (auto w : layers)
    {
        auto k = layerKind.find(w);
        if (k == layerKind.end() || k->second != 2)
            continue;
        std::array<uint32_t, 12> v{};
        auto st = prop(w, atom("_NET_WM_STRUT_PARTIAL"), XCB_ATOM_CARDINAL);
        if (st.size() >= 12)
            std::copy_n(st.begin(), 12, v.begin());
        else
        {
            st = prop(w, atom("_NET_WM_STRUT"), XCB_ATOM_CARDINAL);
            if (st.size() < 4)
                continue;
            std::copy_n(st.begin(), 4, v.begin());
            v[5] = v[7] = uint32_t(screenH - 1);
            v[9] = v[11] = uint32_t(screenW - 1);
        }
        struts.push_back(v);
        left = std::max(left, int(std::min(v[0], uint32_t(screenW - 1))));
        right = std::max(right, int(std::min(v[1], uint32_t(screenW - 1))));
        top = std::max(top, int(std::min(v[2], uint32_t(screenH - 1))));
        bottom = std::max(bottom, int(std::min(v[3], uint32_t(screenH - 1))));
    }
    if (left + right >= screenW)
        left = right = 0;
    if (top + bottom >= screenH)
        top = bottom = 0;
    int w = screenW - left - right, h = screenH - top - bottom;
    bool changed = areaX != left || areaY != top || areaW != w || areaH != h;
    areaX = left;
    areaY = top;
    areaW = w;
    areaH = h;
    // Per-monitor work areas: a strut only shrinks the monitors it actually touches.
    std::vector<Rect> next;
    for (const auto &m : mons)
    {
        int x1 = m.x, y1 = m.y, x2 = m.x + m.w, y2 = m.y + m.h;
        for (const auto &v : struts)
        {
            if (v[0] && overlaps(v[4], v[5], m.y, m.y + m.h - 1) && int(v[0]) > x1 &&
                int(v[0]) < x2)
                x1 = int(v[0]);
            if (v[1])
            {
                int edge = screenW - int(v[1]);
                if (overlaps(v[6], v[7], m.y, m.y + m.h - 1) && edge < x2 && edge > x1)
                    x2 = edge;
            }
            if (v[2] && overlaps(v[8], v[9], m.x, m.x + m.w - 1) && int(v[2]) > y1 &&
                int(v[2]) < y2)
                y1 = int(v[2]);
            if (v[3])
            {
                int edge = screenH - int(v[3]);
                if (overlaps(v[10], v[11], m.x, m.x + m.w - 1) && edge < y2 && edge > y1)
                    y2 = edge;
            }
        }
        if (x2 - x1 < 100 || y2 - y1 < 100)
            next.push_back(m);
        else
            next.push_back({x1, y1, x2 - x1, y2 - y1});
    }
    changed = changed || next != works;
    works = next;
    set(root, "_NET_DESKTOP_GEOMETRY", XCB_ATOM_CARDINAL, {uint32_t(screenW), uint32_t(screenH)});
    std::vector<uint32_t> a, v;
    for (int i = 0; i < desktops; ++i)
    {
        a.insert(a.end(), {uint32_t(areaX), uint32_t(areaY), uint32_t(areaW), uint32_t(areaH)});
        v.insert(v.end(), {0, 0});
    }
    set(root, "_NET_WORKAREA", XCB_ATOM_CARDINAL, a);
    set(root, "_NET_DESKTOP_VIEWPORT", XCB_ATOM_CARDINAL, v);
    if (!changed)
        return;
    for (auto &[id, b] : clients)
    {
        if (b.full)
        {
            const auto &m = mons[monitorFor(b)];
            geometry(b, m.x, m.y, m.w, m.h);
        }
        else if (b.max)
        {
            const auto &r = works[monitorFor(b)];
            geometry(b, r.x, r.y, r.w - 2 * this->left(b), r.h - this->top(b) - this->left(b));
        }
        else if (b.tile)
            tile(b, b.tile, monitorFor(b));
        else if (b.kind == Kind::Normal || b.kind == Kind::Dialog || b.kind == Kind::Utility)
            geometry(b,b.x,b.y,b.w,b.h);
    }
}

// ---------------------------------------------------------------------------
// Client properties
// ---------------------------------------------------------------------------
bool Engine::visible(const Client &a) const
{
    return !a.hidden && (a.sticky || a.desktop == current);
}
Engine::Client *Engine::frame(xcb_window_t w)
{
    for (auto &[id, a] : clients)
        if (a.frame == w)
            return &a;
    return nullptr;
}
// Motif decoration hints are used by GTK and Qt frameless windows. Keep these
// clients at the root, preserving their own ARGB visual and Shape regions.
bool Engine::undecorated(xcb_window_t w)
{
    auto h = prop(w, atom("_MOTIF_WM_HINTS"));
    return h.size() >= 3 && (h[0] & 2u) && h[2] == 0;
}
void Engine::readHints(Client &b)
{
    b.minW = b.minH = b.maxW = b.maxH = b.baseW = b.baseH = 0;
    b.incW = b.incH = 1;
    b.userPos = b.programPos = false;
    auto h = prop(b.win, XCB_ATOM_WM_NORMAL_HINTS);
    if (h.size() < 15)
        return;
    auto value = [&](size_t i) { return std::clamp(int(int32_t(h[i])), 0, 16000); };
    const uint32_t f = h[0];
    b.userPos = f & 1;
    b.programPos = f & 4;
    if (f & 16)
    {
        b.minW = value(5);
        b.minH = value(6);
    }
    if (f & 32)
    {
        b.maxW = value(7);
        b.maxH = value(8);
    }
    if (f & 64)
    {
        b.incW = std::max(1, value(9));
        b.incH = std::max(1, value(10));
    }
    const bool hasBase = h.size() >= 18 && (f & 256);
    if (hasBase)
    {
        b.baseW = value(15);
        b.baseH = value(16);
        if (!(f & 16))
        {
            b.minW = b.baseW;
            b.minH = b.baseH;
        }
    }
    else if (f & 16)
    {
        b.baseW = b.minW;
        b.baseH = b.minH;
    }
    if (b.maxW && b.maxW < b.minW)
        b.maxW = b.minW;
    if (b.maxH && b.maxH < b.minH)
        b.maxH = b.minH;
}
void Engine::constrain(const Client &b, int &w, int &h, bool increments) const
{
    if (increments && b.incW > 1)
        w = b.baseW + std::max(0, (w - b.baseW) / b.incW) * b.incW;
    if (increments && b.incH > 1)
        h = b.baseH + std::max(0, (h - b.baseH) / b.incH) * b.incH;
    w = std::max(w, std::max(1, b.minW));
    h = std::max(h, std::max(1, b.minH));
    if (b.maxW > 0)
        w = std::min(w, b.maxW);
    if (b.maxH > 0)
        h = std::min(h, b.maxH);
}
void Engine::readGtkExtents(Client &b)
{
    b.gtkL = b.gtkR = b.gtkT = b.gtkB = 0;
    if (!b.bare)
        return;
    auto e = prop(b.win, atom("_GTK_FRAME_EXTENTS"), XCB_ATOM_CARDINAL);
    if (e.size() < 4)
        return;
    b.gtkL = int(std::min(e[0], 200u));
    b.gtkR = int(std::min(e[1], 200u));
    b.gtkT = int(std::min(e[2], 200u));
    b.gtkB = int(std::min(e[3], 200u));
}
void Engine::readTransient(Client &b)
{
    b.transientFor = 0;
    auto t = prop(b.win, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW);
    if (t.empty() || t[0] == root || t[0] == b.win || !clients.count(t[0]))
        return;
    // Refuse cycles: the parent chain must not lead back to this window.
    xcb_window_t p = t[0];
    for (int depth = 0; p && depth < 16; ++depth)
    {
        if (p == b.win)
            return;
        auto it = clients.find(p);
        p = it == clients.end() ? 0 : it->second.transientFor;
    }
    b.transientFor = t[0];
}
Engine::Kind Engine::readKind(xcb_window_t w)
{
    for (auto t : prop(w, atom("_NET_WM_WINDOW_TYPE"), XCB_ATOM_ATOM))
    {
        if (t == atom("_NET_WM_WINDOW_TYPE_NORMAL"))
            return Kind::Normal;
        if (t == atom("_NET_WM_WINDOW_TYPE_DIALOG"))
            return Kind::Dialog;
        if (t == atom("_NET_WM_WINDOW_TYPE_UTILITY") || t == atom("_NET_WM_WINDOW_TYPE_TOOLBAR") ||
            t == atom("_NET_WM_WINDOW_TYPE_MENU"))
            return Kind::Utility;
        if (t == atom("_NET_WM_WINDOW_TYPE_SPLASH"))
            return Kind::Splash;
        if (t == atom("_NET_WM_WINDOW_TYPE_NOTIFICATION") ||
            t == atom("_NET_WM_WINDOW_TYPE_TOOLTIP") ||
            t == atom("_NET_WM_WINDOW_TYPE_POPUP_MENU") ||
            t == atom("_NET_WM_WINDOW_TYPE_DROPDOWN_MENU") ||
            t == atom("_NET_WM_WINDOW_TYPE_COMBO") || t == atom("_NET_WM_WINDOW_TYPE_DND"))
            return Kind::Notification;
    }
    return Kind::Normal;
}
int Engine::computeLayerKind(xcb_window_t w)
{
    if (!prop(w, atom("_LUVAREK_DESKLET"), XCB_ATOM_CARDINAL).empty())
        return 0;
    auto t = prop(w, atom("_NET_WM_WINDOW_TYPE"), XCB_ATOM_ATOM);
    if (std::find(t.begin(), t.end(), atom("_NET_WM_WINDOW_TYPE_DESKTOP")) != t.end())
        return 1;
    if (std::find(t.begin(), t.end(), atom("_NET_WM_WINDOW_TYPE_DOCK")) != t.end())
        return 2;
    return -1;
}
void Engine::extents(Client &b)
{
    set(b.win, "_NET_FRAME_EXTENTS", XCB_ATOM_CARDINAL,
        {uint32_t(left(b)), uint32_t(left(b)), uint32_t(top(b)), uint32_t(left(b))});
}
void Engine::unmap(Client &b)
{
    if (b.bare)
    {
        auto a =
            REPLY(xcb_get_window_attributes_reply_t,
                  xcb_get_window_attributes_reply(c, xcb_get_window_attributes(c, b.win), nullptr));
        if (a && a->map_state != XCB_MAP_STATE_UNMAPPED)
            ++b.ignoredUnmaps;
    }
    xcb_unmap_window(c, b.frame);
}

// New windows: transients centre on their parent, explicit positions are kept but
// pulled back into the work area, and windows mapped at 0,0 are centred on the
// monitor under the pointer with a small cascade.
void Engine::place(Client &b, int clientX, int clientY)
{
    const int ox = b.gtkL, oy = b.gtkT;
    int vw = frameW(b) - b.gtkL - b.gtkR, vh = frameH(b) - b.gtkT - b.gtkB;
    int x = clientX - left(b), y = clientY - top(b);
    const Client *parent = nullptr;
    if (b.transientFor && clients.count(b.transientFor))
        parent = &clients.at(b.transientFor);
    const bool explicitPos = b.userPos || b.programPos || clientX > 0 || clientY > 0;
    int mi;
    if (parent)
        mi = monitorFor(*parent);
    else if (explicitPos && b.kind != Kind::Splash)
        mi = monitorAt(x + frameW(b) / 2, y + frameH(b) / 2);
    else
        mi = monitorAtPointer();
    const Rect a = works.empty() ? Rect{0, 0, screenW, screenH} : works[mi];
    if (b.kind == Kind::Normal || b.kind == Kind::Dialog || b.kind == Kind::Utility) {
        b.w=std::min(b.w,std::max(1,a.w-2*left(b))); b.h=std::min(b.h,std::max(1,a.h-top(b)-left(b)));
        vw=frameW(b)-b.gtkL-b.gtkR; vh=frameH(b)-b.gtkT-b.gtkB;
    }
    if (parent && !b.userPos)
    {
        x = parent->x + (frameW(*parent) - vw) / 2 - ox;
        y = parent->y + (frameH(*parent) - vh) / 2 - oy;
    }
    else if (!explicitPos || b.kind == Kind::Splash || (b.kind == Kind::Dialog && !b.userPos))
    {
        x = a.x + (a.w - vw) / 2 - ox;
        y = a.y + (a.h - vh) / 2 - oy;
        for (int i = 0; i < 10; ++i)
        {
            bool clash = false;
            for (auto &[id, o] : clients)
                if (visible(o) && std::abs(o.x - x) < 8 && std::abs(o.y - y) < 8)
                    clash = true;
            if (!clash)
                break;
            x += 28;
            y += 28;
        }
    }
    // Keep the visible part, and above all the title bar, reachable.
    x = vw <= a.w ? std::clamp(x + ox, a.x, a.x + a.w - vw) - ox : a.x - ox;
    y = vh <= a.h ? std::clamp(y + oy, a.y, a.y + a.h - vh) - oy : a.y - oy;
    b.x = x;
    b.y = y;
}

void Engine::manage(xcb_window_t w, bool existing)
{
    if (w == check || clients.count(w) ||
        std::find(layers.begin(), layers.end(), w) != layers.end() ||
        std::find(outlineWins.begin(), outlineWins.end(), w) != outlineWins.end())
        return;
    auto a = REPLY(xcb_get_window_attributes_reply_t,
                   xcb_get_window_attributes_reply(c, xcb_get_window_attributes(c, w), nullptr));
    if (!a || a->_class == XCB_WINDOW_CLASS_INPUT_ONLY ||
        (existing && a->map_state != XCB_MAP_STATE_VIEWABLE))
        return;
    if (a->override_redirect)
    {
        if (!existing)
            xcb_map_window(c, w);
        return;
    }
    // Qt sets _XEMBED_INFO even on ordinary top-level windows. Actual tray
    // clients are children of the tray host, not root-level managed windows.
    // Check current parent as a dock request can race a queued MapRequest.
    auto tree =
        REPLY(xcb_query_tree_reply_t, xcb_query_tree_reply(c, xcb_query_tree(c, w), nullptr));
    if (!tree || tree->parent != root)
        return;
    if (int kind = computeLayerKind(w); kind >= 0)
    {
        layers.push_back(w);
        layerKind[w] = kind;
        uint32_t layerMask = XCB_EVENT_MASK_PROPERTY_CHANGE;
        xcb_change_window_attributes(c, w, XCB_CW_EVENT_MASK, &layerMask);
        set(w, "_NET_WM_DESKTOP", XCB_ATOM_CARDINAL, {0xffffffff});
        xcb_map_window(c, w);
        workarea();
        restack();
        update();
        return;
    }
    auto g =
        REPLY(xcb_get_geometry_reply_t, xcb_get_geometry_reply(c, xcb_get_geometry(c, w), nullptr));
    if (!g)
        return;
    Client b;
    b.win = w;
    readTransient(b);
    b.kind = readKind(w);
    if (b.kind == Kind::Normal && b.transientFor &&
        prop(w, atom("_NET_WM_WINDOW_TYPE"), XCB_ATOM_ATOM).empty())
        b.kind = Kind::Dialog;
    readHints(b);
    b.bare = undecorated(w) || b.kind == Kind::Splash || b.kind == Kind::Notification;
    readGtkExtents(b);
    auto states = prop(w, atom("_NET_WM_STATE"), XCB_ATOM_ATOM);
    auto has = [&](const char *n)
    { return std::find(states.begin(), states.end(), atom(n)) != states.end(); };
    b.above = has("_NET_WM_STATE_ABOVE");
    b.below = !b.above && has("_NET_WM_STATE_BELOW");
    b.sticky = has("_NET_WM_STATE_STICKY");
    b.clientSkipTaskbar = has("_NET_WM_STATE_SKIP_TASKBAR");
    b.skipPager = has("_NET_WM_STATE_SKIP_PAGER");
    b.modal = has("_NET_WM_STATE_MODAL");
    b.attention = has("_NET_WM_STATE_DEMANDS_ATTENTION");
    const bool wantFull = has("_NET_WM_STATE_FULLSCREEN");
    const bool wantMax = has("_NET_WM_STATE_MAXIMIZED_VERT") || has("_NET_WM_STATE_MAXIMIZED_HORZ");
    auto hints = prop(w, XCB_ATOM_WM_HINTS);
    const bool iconic = hints.size() >= 3 && (hints[0] & 2) && hints[2] == 3;
    if (!hints.empty() && (hints[0] & 256))
        b.attention = true;
    b.w = g->width;
    b.h = g->height;
    if (existing)
    {
        b.x = std::max(0, int(g->x) - left(b));
        b.y = std::max(0, int(g->y) - top(b));
    }
    else
        place(b, g->x, g->y);
    b.desktop = current;
    auto desk = prop(w, atom("_NET_WM_DESKTOP"), XCB_ATOM_CARDINAL);
    if (!desk.empty() && desk[0] == 0xffffffffu)
        b.sticky = true;
    else if (!desk.empty() && desk[0] < uint32_t(desktops))
        b.desktop = desk[0];
    if (b.transientFor)
    {
        const auto &p = clients.at(b.transientFor);
        b.desktop = p.desktop;
        b.sticky = p.sticky;
    }
    if (!existing && iconic)
        b.hidden = true;
    b.frame = b.bare ? w : xcb_generate_id(c);
    if (!b.bare)
    {
        uint32_t fv[] = {pixel(inactiveColor), 1,
                         XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_BUTTON_PRESS |
                             XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION |
                             XCB_EVENT_MASK_LEAVE_WINDOW | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT |
                             XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY};
        xcb_create_window(c, XCB_COPY_FROM_PARENT, b.frame, root, b.x, b.y, b.w + 2 * frameBorder,
                          b.h + titleHeight + frameBorder, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                          s->root_visual,
                          XCB_CW_BACK_PIXEL | XCB_CW_OVERRIDE_REDIRECT | XCB_CW_EVENT_MASK, fv);
        xcb_change_save_set(c, XCB_SET_MODE_INSERT, w);
        uint32_t zero = 0;
        xcb_configure_window(c, w, XCB_CONFIG_WINDOW_BORDER_WIDTH, &zero);
        xcb_reparent_window(c, w, b.frame, frameBorder, titleHeight);
    }
    else
    {
        uint32_t values[] = {uint32_t(b.x), uint32_t(b.y), 0};
        xcb_configure_window(
            c, w, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_BORDER_WIDTH,
            values);
    }
    uint32_t cm = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_change_window_attributes(c, w, XCB_CW_EVENT_MASK, &cm);
    auto &cl = clients.emplace(w, b).first->second;
    grabButtons(cl, false);
    stack.push_back(w);
    managedOrder.push_back(w);
    extents(cl);
    set(w, "_NET_WM_DESKTOP", XCB_ATOM_CARDINAL, {cl.sticky ? 0xffffffffu : uint32_t(cl.desktop)});
    state(cl);
    if (!cl.bare)
        xcb_map_window(c, w);
    if (visible(cl))
        xcb_map_window(c, cl.frame);
    else if (cl.bare && existing)
        unmap(cl);
    if (wantFull)
        fullscreen(cl, true);
    else if (wantMax)
        maximize(cl, true);
    configure(cl);
    if (!existing && visible(cl) && showingDesktop)
    {
        showingDesktop = false;
        shownBefore.clear();
        set(root, "_NET_SHOWING_DESKTOP", XCB_ATOM_CARDINAL, {0});
    }
    const bool focusable = cl.kind != Kind::Splash && cl.kind != Kind::Notification;
    bool focusIt = visible(cl) && focusable;
    if (focusIt && !existing)
    {
        // _NET_WM_USER_TIME 0 asks not to be focused on map; a dialog of the
        // active window is still expected to receive the keyboard.
        auto time = prop(w, atom("_NET_WM_USER_TIME"), XCB_ATOM_CARDINAL);
        const bool parentActive =
            cl.transientFor && groupRoot(cl.transientFor) == groupRoot(active);
        if (!time.empty() && time[0] == 0 && !parentActive)
            focusIt = false;
    }
    if (focusIt)
        focus(w);
    else
    {
        if (!existing && visible(cl) && focusable)
        {
            cl.attention = true;
            state(cl);
            if (active && clients.count(active))
            {
                stack.erase(std::remove(stack.begin(), stack.end(), w), stack.end());
                stack.insert(std::find(stack.begin(), stack.end(), active), w);
            }
        }
        restack();
    }
    update();
}

void Engine::release(xcb_window_t w, bool destroyed, bool remap)
{
    auto it = clients.find(w);
    if (it == clients.end())
        return;
    auto b = it->second;
    if (!remap && !b.bare && visible(b) && (b.kind == Kind::Normal || b.kind == Kind::Dialog || b.kind == Kind::Utility))
    {
        xcb_client_message_event_t e{};
        e.response_type = XCB_CLIENT_MESSAGE;
        e.format = 32;
        e.window = b.frame;
        e.type = atom("_LUVAREK_CLOSE_EFFECT");
        xcb_send_event(c, 0, root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY, reinterpret_cast<const char *>(&e));
    }
    clients.erase(it);
    auto drop = [w](auto &v) { v.erase(std::remove(v.begin(), v.end(), w), v.end()); };
    drop(stack);
    drop(managedOrder);
    drop(mru);
    drop(shownBefore);
    drop(lastStacking);
    if (drag.win == w)
    {
        if (drag.grabbed)
            xcb_ungrab_pointer(c, XCB_CURRENT_TIME);
        outline(nullptr);
        drag = {};
    }
    if (menuPending == w)
        menuPending = 0;
    if (menuKeyPending == w)
        menuKeyPending = 0;
    if (lastClickWin == w)
        lastClickWin = 0;
    for (auto &[id, o] : clients)
        if (o.transientFor == w)
        {
            o.transientFor = 0;
            state(o);
        }
    if (switching)
    {
        auto pos = std::find(switchList.begin(), switchList.end(), w);
        if (pos != switchList.end())
        {
            const int index = int(pos - switchList.begin());
            switchList.erase(pos);
            if (switchList.empty())
                endSwitch(false);
            else
            {
                if (switchIndex > index || switchIndex >= int(switchList.size()))
                    switchIndex = std::max(0, switchIndex - 1);
                if (switcherShow)
                    switcherShow(switchInfos(), switchIndex);
            }
        }
    }
    if (b.bare)
    {
        if (!destroyed)
        {
            xcb_ungrab_button(c, XCB_BUTTON_INDEX_ANY, w, XCB_MOD_MASK_ANY);
            xcb_delete_property(c, w, atom("_NET_FRAME_EXTENTS"));
            xcb_delete_property(c, w, atom("_LUVAREK_SQUARE"));
            xcb_delete_property(c, w, atom("_LUVAREK_BARE"));
            xcb_delete_property(c, w, atom("WM_STATE"));
            xcb_delete_property(c, w, atom("_NET_WM_ALLOWED_ACTIONS"));
            if (remap && !b.hidden)
                xcb_map_window(c, w);
        }
    }
    else
    {
        if (!destroyed)
        {
            xcb_ungrab_button(c, XCB_BUTTON_INDEX_ANY, w, XCB_MOD_MASK_ANY);
            xcb_unmap_window(c, b.frame);
            auto tree = REPLY(xcb_query_tree_reply_t,
                              xcb_query_tree_reply(c, xcb_query_tree(c, w), nullptr));
            bool ours = tree && tree->parent == b.frame;
            if (ours)
                xcb_reparent_window(c, w, root, b.x + (b.full ? 0 : frameBorder),
                                    b.y + (b.full ? 0 : titleHeight));
            xcb_change_save_set(c, XCB_SET_MODE_DELETE, w);
            xcb_delete_property(c, w, atom("_NET_FRAME_EXTENTS"));
            xcb_delete_property(c, w, atom("WM_STATE"));
            xcb_delete_property(c, w, atom("_NET_WM_ALLOWED_ACTIONS"));
            if (ours && remap && !b.hidden)
                xcb_map_window(c, w);
        }
        xcb_destroy_window(c, b.frame);
    }
    if (active == w)
    {
        active = 0;
        if (b.transientFor && clients.count(b.transientFor) && visible(clients.at(b.transientFor)))
            focus(b.transientFor);
        else
            focusFallback();
    }
    update();
}

void Engine::update()
{
    std::vector<uint32_t> list(managedOrder.begin(), managedOrder.end());
    for (auto w : layers)
        list.push_back(w);
    set(root, "_NET_CLIENT_LIST", XCB_ATOM_WINDOW, list);
    std::vector<uint32_t> z;
    if (lastStacking.empty())
    {
        z = layers;
        z.insert(z.end(), stack.begin(), stack.end());
    }
    else
        z.assign(lastStacking.begin(), lastStacking.end());
    set(root, "_NET_CLIENT_LIST_STACKING", XCB_ATOM_WINDOW, z);
    set(root, "_NET_ACTIVE_WINDOW", XCB_ATOM_WINDOW, {active});
}

// ---------------------------------------------------------------------------
// Stacking: desktop, below, normal, docks, keep-above, splash/notification,
// active fullscreen. Transients always stay directly above their parent.
// ---------------------------------------------------------------------------
xcb_window_t Engine::groupRoot(xcb_window_t w) const
{
    for (int depth = 0; depth < 16; ++depth)
    {
        auto it = clients.find(w);
        if (it == clients.end() || !it->second.transientFor ||
            !clients.count(it->second.transientFor))
            return w;
        w = it->second.transientFor;
    }
    return w;
}
std::vector<xcb_window_t> Engine::transientsOf(xcb_window_t w) const
{
    std::vector<xcb_window_t> out, queue{w};
    for (size_t i = 0; i < queue.size() && queue.size() < 64; ++i)
        for (auto s : stack)
        {
            auto it = clients.find(s);
            if (it != clients.end() && it->second.transientFor == queue[i] && s != w &&
                std::find(queue.begin(), queue.end(), s) == queue.end())
            {
                queue.push_back(s);
                out.push_back(s);
            }
        }
    return out;
}
int Engine::layerOf(const Client &b) const
{
    if (b.full && visible(b) && active && groupRoot(active) == groupRoot(b.win))
        return 5;
    if (b.kind == Kind::Splash || b.kind == Kind::Notification)
        return 4;
    if (b.above)
        return 3;
    if (b.below)
        return 0;
    return 1;
}
void Engine::restack()
{
    if (!c)
        return;
    auto stackMode = [&](xcb_window_t w, uint32_t mode)
    { xcb_configure_window(c, w, XCB_CONFIG_WINDOW_STACK_MODE, &mode); };
    // Lower widgets first, then the desktop itself; ordinary frames remain above both.
    for (int pass : {0, 1})
        for (auto w : layers)
            if (layerKind[w] == pass)
                stackMode(w, XCB_STACK_MODE_BELOW);
    std::vector<xcb_window_t> order;
    std::function<void(xcb_window_t)> emit = [&](xcb_window_t w)
    {
        order.push_back(w);
        for (auto t : stack)
        {
            auto it = clients.find(t);
            if (it != clients.end() && it->second.transientFor == w && t != w &&
                std::find(order.begin(), order.end(), t) == order.end())
                emit(t);
        }
    };
    for (auto w : stack)
    {
        auto &b = clients.at(w);
        if (b.transientFor && clients.count(b.transientFor))
            continue;
        emit(w);
    }
    for (auto w : stack)
        if (std::find(order.begin(), order.end(), w) == order.end())
            order.push_back(w);
    std::map<xcb_window_t, int> layer;
    for (auto w : order)
    {
        auto &b = clients.at(w);
        int l = layerOf(b);
        if (b.transientFor && layer.count(b.transientFor))
            l = std::max(l, layer[b.transientFor]);
        layer[w] = l;
    }
    std::vector<xcb_window_t> z;
    for (int pass : {1, 0})
        for (auto w : layers)
            if (layerKind[w] == pass)
                z.push_back(w);
    auto raiseLayer = [&](int l)
    {
        for (auto w : order)
            if (layer[w] == l)
            {
                auto &b = clients.at(w);
                if (visible(b))
                    stackMode(b.frame, XCB_STACK_MODE_ABOVE);
                z.push_back(w);
            }
    };
    raiseLayer(0);
    raiseLayer(1);
    for (auto w : layers)
        if (layerKind[w] == 2)
        {
            stackMode(w, XCB_STACK_MODE_ABOVE);
            z.push_back(w);
        }
    raiseLayer(3);
    raiseLayer(4);
    raiseLayer(5);
    lastStacking = z;
}

void Engine::state(Client &b)
{
    if (b.bare)
        set(b.win, "_LUVAREK_BARE", XCB_ATOM_CARDINAL, {1});
    set(b.frame, "_LUVAREK_SQUARE", XCB_ATOM_CARDINAL,
        {b.bare || b.max || b.full || b.tile ? 1u : 0u});
    std::vector<uint32_t> st;
    auto add = [&](bool on, const char *n)
    {
        if (on)
            st.push_back(atom(n));
    };
    add(b.hidden, "_NET_WM_STATE_HIDDEN");
    add(b.full, "_NET_WM_STATE_FULLSCREEN");
    add(b.max, "_NET_WM_STATE_MAXIMIZED_VERT");
    add(b.max, "_NET_WM_STATE_MAXIMIZED_HORZ");
    add(b.above, "_NET_WM_STATE_ABOVE");
    add(b.below, "_NET_WM_STATE_BELOW");
    add(b.sticky, "_NET_WM_STATE_STICKY");
    add(b.skipTaskbar(), "_NET_WM_STATE_SKIP_TASKBAR");
    add(b.skipPager || b.skipTaskbar(), "_NET_WM_STATE_SKIP_PAGER");
    add(b.attention && b.win != active, "_NET_WM_STATE_DEMANDS_ATTENTION");
    add(b.modal, "_NET_WM_STATE_MODAL");
    add(b.win == active, "_NET_WM_STATE_FOCUSED");
    set(b.win, "_NET_WM_STATE", XCB_ATOM_ATOM, st);
    set(b.win, "WM_STATE", atom("WM_STATE"), {b.hidden ? 3u : 1u, 0});
    std::vector<uint32_t> actions;
    for (auto n : {"_NET_WM_ACTION_MOVE", "_NET_WM_ACTION_MINIMIZE", "_NET_WM_ACTION_CLOSE",
                   "_NET_WM_ACTION_CHANGE_DESKTOP", "_NET_WM_ACTION_ABOVE", "_NET_WM_ACTION_BELOW",
                   "_NET_WM_ACTION_STICK", "_NET_WM_ACTION_FULLSCREEN"})
        actions.push_back(atom(n));
    if (!b.fixed())
        for (auto n : {"_NET_WM_ACTION_RESIZE", "_NET_WM_ACTION_MAXIMIZE_HORZ",
                       "_NET_WM_ACTION_MAXIMIZE_VERT"})
            actions.push_back(atom(n));
    set(b.win, "_NET_WM_ALLOWED_ACTIONS", XCB_ATOM_ATOM, actions);
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------
uint32_t Engine::pixel(uint32_t rgb) const
{
    auto channel = [](uint32_t v, uint32_t mask)
    {
        if (!mask)
            return 0u;
        auto shift = std::countr_zero(mask);
        return uint32_t((uint64_t(v) * (mask >> shift) + 127) / 255) << shift;
    };
    if (!(redMask | greenMask | blueMask))
        return rgb;
    return channel((rgb >> 16) & 255, redMask) | channel((rgb >> 8) & 255, greenMask) |
           channel(rgb & 255, blueMask);
}
bool Engine::uploadTitle(xcb_window_t win, int width, const std::vector<uint32_t> &pixels)
{
    if (width <= 0 || pixels.size() != size_t(width) * titleHeight ||
        !(bitsPerPixel == 16 || bitsPerPixel == 24 || bitsPerPixel == 32) || scanPad <= 0 ||
        !(redMask | greenMask | blueMask))
        return false;
    const size_t bytes = bitsPerPixel / 8,
                 stride = ((size_t(width) * bitsPerPixel + scanPad - 1) / scanPad) * scanPad / 8;
    // Split uploads so the X11 request limit is never exceeded.
    const size_t limit = size_t(xcb_get_maximum_request_length(c)) * 4;
    if (limit <= 64 || stride > limit - 64)
        return false;
    const size_t rows = std::min<size_t>(titleHeight, (limit - 64) / stride);
    for (size_t y = 0; y < size_t(titleHeight); y += rows)
    {
        size_t h = std::min<size_t>(rows, titleHeight - y);
        std::vector<uint8_t> data(stride * h, 0);
        for (size_t row = 0; row < h; ++row)
            for (int x = 0; x < width; ++x)
            {
                auto value = pixel(pixels[(y + row) * width + x]);
                for (size_t k = 0; k < bytes; ++k)
                    data[row * stride + x * bytes + k] =
                        uint8_t(value >> (8 * (lsb ? k : bytes - 1 - k)));
            }
        xcb_put_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, win, gc, width, h, 0, y, 0, s->root_depth,
                      data.size(), data.data());
    }
    return true;
}
int Engine::buttonAt(const Client &b, int x, int y) const
{
    if (b.bare || b.full || y < 0 || y >= titleHeight || x < 0 || x >= b.w + 2 * frameBorder)
        return -1;
    Decoration g{};
    g.width = b.w + 2 * frameBorder;
    g.buttonsLeft = buttonsLeft;
    g.slot = buttonSlot;
    g.margin = buttonMargin;
    g.rank = buttonRank;
    return g.buttonAt(x);
}
// Resize zones: the side and bottom borders, a thin band along the top of the
// title bar, and 16 px corners so thin borders remain usable.
int Engine::edgesAt(const Client &b, int x, int y) const
{
    if (b.bare || b.full || b.max || b.fixed())
        return 0;
    const int fw = frameW(b), fh = frameH(b), band = std::max(frameBorder, 1);
    int e = 0;
    if (x < band)
        e |= EdgeLeft;
    else if (x >= fw - band)
        e |= EdgeRight;
    if (y < TopEdge)
        e |= EdgeTop;
    else if (y >= fh - band)
        e |= EdgeBottom;
    if (!e)
        return 0;
    if (e & (EdgeLeft | EdgeRight))
    {
        if (y < CornerSize)
            e |= EdgeTop;
        else if (y >= fh - CornerSize)
            e |= EdgeBottom;
    }
    if (e & (EdgeTop | EdgeBottom))
    {
        if (x < CornerSize)
            e |= EdgeLeft;
        else if (x >= fw - CornerSize)
            e |= EdgeRight;
    }
    return e;
}
void Engine::setFrameCursor(Client &b, int edges)
{
    if (b.bare || b.cursorEdges == edges)
        return;
    b.cursorEdges = edges;
    uint32_t cur = cursor(edges);
    xcb_change_window_attributes(c, b.frame, XCB_CW_CURSOR, &cur);
}
bool Engine::compositorActive()
{
    if (!c)
        return false;
    auto sel = atom(("_NET_WM_CM_S" + std::to_string(screenIndex)).c_str());
    auto r = REPLY(xcb_get_selection_owner_reply_t,
                   xcb_get_selection_owner_reply(c, xcb_get_selection_owner(c, sel), nullptr));
    return r && r->owner != XCB_WINDOW_NONE;
}
void Engine::repaint()
{
    if (!c)
        return;
    for (auto &[w, b] : clients)
        if (visible(b))
            draw(b);
    xcb_flush(c);
}
void Engine::draw(Client &b)
{
    if (b.full || b.bare)
        return;
    bool selected = active == b.win;
    int width = b.w + 2 * frameBorder;
    uint32_t bg = selected ? activeColor : inactiveColor, fg = selected ? activeText : inactiveText,
             edge = selected ? activeOutline : outlineColor;
    // Paint only the exposed decoration, never the client surface.
    auto color = [&](uint32_t v)
    {
        v = pixel(v);
        xcb_change_gc(c, gc, XCB_GC_FOREGROUND, &v);
    };
    color(edge);
    xcb_rectangle_t edges[] = {
        {0, int16_t(titleHeight), uint16_t(frameBorder), uint16_t(b.h + frameBorder)},
        {int16_t(b.w + frameBorder), int16_t(titleHeight), uint16_t(frameBorder),
         uint16_t(b.h + frameBorder)},
        {0, int16_t(b.h + titleHeight), uint16_t(width), uint16_t(frameBorder)}};
    xcb_poly_fill_rectangle(c, b.frame, gc, 3, edges);
    auto n = windowTitle(b.win);
    if (n.empty())
        n = "Luvarek";
    Decoration d{width,
                 selected,
                 b.max,
                 b.hover,
                 b.pressed,
                 n,
                 bg,
                 fg,
                 edge,
                 titleHeight,
                 b.max || b.tile ? 0 : cornerRadius,
                 frameBorder,
                 buttonsLeft};
    d.slot = buttonSlot;
    d.margin = buttonMargin;
    d.rank = buttonRank;
    d.accent = accentColor;
    if (paintTitle && uploadTitle(b.frame, width, paintTitle(d)))
        return;
    // The independent protocol-test build has a native fallback, with identical hit regions.
    color(bg);
    xcb_rectangle_t r{0, 0, uint16_t(width), uint16_t(titleHeight)};
    xcb_poly_fill_rectangle(c, b.frame, gc, 1, &r);
    color(edge);
    xcb_rectangle_t line{0, 0, uint16_t(width), 1};
    xcb_poly_fill_rectangle(c, b.frame, gc, 1, &line);
    uint32_t colors[] = {pixel(fg), pixel(bg)};
    xcb_change_gc(c, gc, XCB_GC_FOREGROUND | XCB_GC_BACKGROUND, colors);
    for (char &ch : n)
    {
        if (static_cast<unsigned char>(ch) < 32 || static_cast<unsigned char>(ch) > 126)
            ch = '?';
    }
    n.resize(std::min<size_t>(n.size(),
                              std::min(255, std::max(0, (width - d.buttonArea() - 20) / 6))));
    if (!n.empty())
        xcb_image_text_8(c, n.size(), b.frame, gc, 10, 22, n.data());
    for (int i = 0; i < 3; ++i)
    {
        int x = d.buttonCenter(i), y = titleHeight / 2;
        if (i == b.hover)
        {
            color(i == 0 ? 0xc74448 : edge);
            xcb_arc_t a{int16_t(x - 11), int16_t(y - 11), 22, 22, 0, 360 * 64};
            xcb_poly_fill_arc(c, b.frame, gc, 1, &a);
        }
        color(i == 0 && i == b.hover ? 0xffffff : fg);
        auto segment = [&](int x1, int y1, int x2, int y2)
        {
            xcb_segment_t l{int16_t(x + x1), int16_t(y + y1), int16_t(x + x2), int16_t(y + y2)};
            xcb_poly_segment(c, b.frame, gc, 1, &l);
        };
        if (i == 0)
        {
            segment(-5, -5, 5, 5);
            segment(-5, 5, 5, -5);
        }
        else if (i == 2)
            segment(-5, 3, 5, 3);
        else if (b.max)
        {
            segment(-5, -1, 0, 4);
            segment(0, 4, 5, -1);
        }
        else
        {
            segment(-5, 2, 0, -3);
            segment(0, -3, 5, 2);
        }
    }
}

// ---------------------------------------------------------------------------
// Geometry and focus
// ---------------------------------------------------------------------------
void Engine::configure(Client &b)
{
    int l = left(b), t = top(b);
    xcb_configure_notify_event_t e{};
    e.response_type = XCB_CONFIGURE_NOTIFY;
    e.event = b.win;
    e.window = b.win;
    e.x = b.x + l;
    e.y = b.y + t;
    e.width = b.w;
    e.height = b.h;
    char buffer[32]{};
    std::memcpy(buffer, &e, sizeof(e));
    xcb_send_event(c, 0, b.win, XCB_EVENT_MASK_STRUCTURE_NOTIFY, buffer);
}
void Engine::geometry(Client &b, int x, int y, int w, int h)
{
    if (!b.full && !works.empty() && (b.kind == Kind::Normal || b.kind == Kind::Dialog || b.kind == Kind::Utility)) {
        const auto &a = works[monitorAt(x+w/2,y+h/2)];
        w = std::min(w,std::max(1,a.w-2*left(b)));
        h = std::min(h,std::max(1,a.h-top(b)-left(b)));
        x = std::clamp(x,a.x,std::max(a.x,a.x+a.w-w-2*left(b)));
        y = std::clamp(y,a.y,std::max(a.y,a.y+a.h-h-top(b)-left(b)));
    }
    const int oldWidth = b.w, oldHeight = b.h;
    b.x = std::clamp(x, -30000, 30000);
    b.y = std::clamp(y, -30000, 30000);
    b.w = std::clamp(w, 1, 16000);
    b.h = std::clamp(h, 1, 16000);
    int l = left(b), t = top(b);
    uint32_t fv[] = {uint32_t(b.x), uint32_t(b.y), uint32_t(b.w + 2 * l), uint32_t(b.h + t + l)};
    xcb_configure_window(c, b.frame,
                         XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH |
                             XCB_CONFIG_WINDOW_HEIGHT,
                         fv);
    uint32_t cv[] = {uint32_t(l), uint32_t(t), uint32_t(b.w), uint32_t(b.h)};
    if (!b.bare)
        xcb_configure_window(c, b.win,
                             XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH |
                                 XCB_CONFIG_WINDOW_HEIGHT,
                             cv);
    configure(b);
    // A pure move needs no new title image; exposures repaint uncovered parts.
    if (b.w != oldWidth || b.h != oldHeight)
        draw(b);
}
void Engine::grabButtons(Client &b, bool focused)
{
    xcb_ungrab_button(c, XCB_BUTTON_INDEX_ANY, b.win, XCB_MOD_MASK_ANY);
    if (!focused)
    {
        // Click to focus: freeze the click, focus, then replay it to the client.
        xcb_grab_button(c, 0, b.win, XCB_EVENT_MASK_BUTTON_PRESS, XCB_GRAB_MODE_SYNC,
                        XCB_GRAB_MODE_ASYNC, XCB_NONE, XCB_NONE, XCB_BUTTON_INDEX_ANY,
                        XCB_MOD_MASK_ANY);
        return;
    }
    // The focused window receives its clicks directly; only modifier drags are taken.
    for (uint8_t button : {1, 3})
        for (auto extra : LockCombos)
            xcb_grab_button(c, 0, b.win,
                            XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE,
                            XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC, XCB_NONE, XCB_NONE, button,
                            dragModifier | extra);
}
void Engine::focus(xcb_window_t w)
{
    auto prev = active;
    auto it = clients.find(w);
    if (it != clients.end() && visible(it->second))
        for (auto t : transientsOf(w))
        {
            auto &d = clients.at(t);
            if (d.modal && visible(d))
            {
                it = clients.find(t);
                w = t;
                break;
            }
        }
    if (it == clients.end() || !visible(it->second))
    {
        active = 0;
        xcb_set_input_focus(c, XCB_INPUT_FOCUS_POINTER_ROOT, root, XCB_CURRENT_TIME);
    }
    else
    {
        active = w;
        auto &b = it->second;
        b.attention = false;
        const auto top = groupRoot(w);
        for (auto r : {top, w})
        {
            stack.erase(std::remove(stack.begin(), stack.end(), r), stack.end());
            stack.push_back(r);
        }
        mru.erase(std::remove(mru.begin(), mru.end(), w), mru.end());
        mru.push_front(w);
        auto hints = prop(w, XCB_ATOM_WM_HINTS);
        if (hints.size() < 2 || !(hints[0] & 1) || hints[1])
            xcb_set_input_focus(c, XCB_INPUT_FOCUS_POINTER_ROOT, w, XCB_CURRENT_TIME);
        auto p = prop(w, atom("WM_PROTOCOLS"), XCB_ATOM_ATOM);
        if (std::find(p.begin(), p.end(), atom("WM_TAKE_FOCUS")) != p.end())
        {
            xcb_client_message_event_t e{};
            e.response_type = XCB_CLIENT_MESSAGE;
            e.format = 32;
            e.window = w;
            e.type = atom("WM_PROTOCOLS");
            e.data.data32[0] = atom("WM_TAKE_FOCUS");
            e.data.data32[1] = XCB_CURRENT_TIME;
            xcb_send_event(c, 0, w, 0, reinterpret_cast<char *>(&e));
        }
    }
    if (prev != active)
    {
        if (auto p = clients.find(prev); p != clients.end())
        {
            grabButtons(p->second, false);
            state(p->second);
            draw(p->second);
        }
        if (auto n = clients.find(active); n != clients.end())
        {
            grabButtons(n->second, true);
            state(n->second);
            draw(n->second);
        }
    }
    restack();
    update();
}
void Engine::focusFallback()
{
    for (auto m : mru)
        if (auto it = clients.find(m);
            it != clients.end() && visible(it->second) && it->second.kind != Kind::Notification)
        {
            focus(m);
            return;
        }
    for (auto i = stack.rbegin(); i != stack.rend(); ++i)
        if (visible(clients.at(*i)) && clients.at(*i).kind != Kind::Notification)
        {
            focus(*i);
            return;
        }
    focus(0);
}
void Engine::close(Client &b)
{
    auto p = prop(b.win, atom("WM_PROTOCOLS"), XCB_ATOM_ATOM);
    if (std::find(p.begin(), p.end(), atom("WM_DELETE_WINDOW")) == p.end())
    {
        xcb_kill_client(c, b.win);
        return;
    }
    xcb_client_message_event_t e{};
    e.response_type = XCB_CLIENT_MESSAGE;
    e.format = 32;
    e.window = b.win;
    e.type = atom("WM_PROTOCOLS");
    e.data.data32[0] = atom("WM_DELETE_WINDOW");
    e.data.data32[1] = XCB_CURRENT_TIME;
    xcb_send_event(c, 0, b.win, 0, reinterpret_cast<char *>(&e));
}
void Engine::hideOne(Client &b)
{
    if (b.hidden)
        return;
    b.hidden = true;
    unmap(b);
    state(b);
}
void Engine::showOne(Client &b)
{
    b.hidden = false;
    state(b);
    if (!b.bare)
        xcb_map_window(c, b.win);
    if (visible(b))
        xcb_map_window(c, b.frame);
}
// Minimizing any member minimizes the whole transient group, as in KWin.
void Engine::hide(Client &b)
{
    const auto top = groupRoot(b.win);
    hideOne(clients.at(top));
    for (auto t : transientsOf(top))
        hideOne(clients.at(t));
    if (!active || !clients.count(active) || !visible(clients.at(active)))
        focusFallback();
    update();
}
void Engine::show(Client &b)
{
    if (showingDesktop)
    {
        showingDesktop = false;
        shownBefore.clear();
        set(root, "_NET_SHOWING_DESKTOP", XCB_ATOM_CARDINAL, {0});
    }
    const auto top = groupRoot(b.win);
    auto &g = clients.at(top);
    if (!g.sticky && g.desktop != current)
        desktop(g.desktop);
    showOne(g);
    for (auto t : transientsOf(top))
        showOne(clients.at(t));
    focus(b.win);
}
void Engine::ensureDesktopCount(int minimum)
{
    minimum = std::clamp(minimum, 1, 12);
    if (minimum <= desktops) return;
    xcb_grab_server(c);
    desktops = minimum;
    set(root, "_NET_NUMBER_OF_DESKTOPS", XCB_ATOM_CARDINAL, {uint32_t(desktops)});
    std::string names;
    for (int i=1;i<=desktops;++i) { names += std::to_string(i); names += '\0'; }
    name(root, "_NET_DESKTOP_NAMES", names);
    workarea();
    xcb_ungrab_server(c);
    xcb_flush(c);
}
void Engine::desktop(int d)
{
    if (d < 0 || d >= desktops || d == current)
        return;
    xcb_grab_server(c); // Keep workspace visibility and EWMH identity coherent for the compositor.
    current = d;
    if (showingDesktop)
    {
        showingDesktop = false;
        shownBefore.clear();
        set(root, "_NET_SHOWING_DESKTOP", XCB_ATOM_CARDINAL, {0});
    }
    for (auto &[w, b] : clients)
    {
        if (visible(b))
            xcb_map_window(c, b.frame);
        else
            unmap(b);
    }
    set(root, "_NET_CURRENT_DESKTOP", XCB_ATOM_CARDINAL, {uint32_t(current)});
    xcb_ungrab_server(c);
    xcb_flush(c);
    if (active && clients.count(active) && visible(clients.at(active)))
        focus(active);
    else
        focusFallback();
}
void Engine::setSticky(Client &b, bool on)
{
    const auto top = groupRoot(b.win);
    std::vector<xcb_window_t> group{top};
    for (auto t : transientsOf(top))
        group.push_back(t);
    for (auto w : group)
    {
        auto &m = clients.at(w);
        m.sticky = on;
        if (!on)
            m.desktop = current;
        set(m.win, "_NET_WM_DESKTOP", XCB_ATOM_CARDINAL, {on ? 0xffffffffu : uint32_t(m.desktop)});
        state(m);
    }
}
void Engine::moveDesktop(Client &b, uint32_t d)
{
    if (d == 0xffffffffu)
    {
        setSticky(b, true);
        return;
    }
    if (d >= uint32_t(desktops))
        return;
    const auto top = groupRoot(b.win);
    std::vector<xcb_window_t> group{top};
    for (auto t : transientsOf(top))
        group.push_back(t);
    for (auto w : group)
    {
        auto &m = clients.at(w);
        m.sticky = false;
        m.desktop = int(d);
        set(m.win, "_NET_WM_DESKTOP", XCB_ATOM_CARDINAL, {d});
        state(m);
        if (visible(m))
            xcb_map_window(c, m.frame);
        else
            unmap(m);
    }
    if (active && clients.count(active) && !visible(clients.at(active)))
        focusFallback();
}
void Engine::maximize(Client &b, bool on, int monitor)
{
    if (b.full || on == b.max)
        return;
    if (on)
    {
        if (b.fixed())
            return;
        if (!b.tile)
        {
            b.oldx = b.x;
            b.oldy = b.y;
            b.oldw = b.w;
            b.oldh = b.h;
        }
        b.tile = 0;
        b.max = true;
        const auto &a = works[monitor >= 0 ? monitor : monitorFor(b)];
        geometry(b, a.x, a.y, a.w - 2 * left(b), a.h - top(b) - left(b));
    }
    else
    {
        b.max = false;
        geometry(b, b.oldx, b.oldy, b.oldw, b.oldh);
    }
    state(b);
    draw(b);
}
void Engine::fullscreen(Client &b, bool on)
{
    if (on == b.full)
        return;
    if (on)
    {
        if (b.max)
            maximize(b, false);
        b.oldx = b.x;
        b.oldy = b.y;
        b.oldw = b.w;
        b.oldh = b.h;
        const auto m = mons[monitorFor(b)];
        b.full = true;
        set(b.win, "_NET_FRAME_EXTENTS", XCB_ATOM_CARDINAL, {0, 0, 0, 0});
        geometry(b, m.x, m.y, m.w, m.h);
    }
    else
    {
        b.full = false;
        extents(b);
        geometry(b, b.oldx, b.oldy, b.oldw, b.oldh);
    }
    state(b);
    restack();
}
Engine::Rect Engine::snapTarget(int snap, int monitor) const
{
    const auto &a = works[std::clamp(monitor, 0, int(works.size()) - 1)];
    const int half = a.w / 2, halfH = a.h / 2;
    switch (snap)
    {
    case 1:
        return {a.x, a.y, half, a.h};
    case 2:
        return {a.x + half, a.y, a.w - half, a.h};
    case 3:
        return {a.x, a.y, half, halfH};
    case 4:
        return {a.x + half, a.y, a.w - half, halfH};
    case 5:
        return {a.x, a.y + halfH, half, a.h - halfH};
    case 6:
        return {a.x + half, a.y + halfH, a.w - half, a.h - halfH};
    default:
        return a;
    }
}
Engine::Rect Engine::visibleRect(const Client &b) const
{
    return {b.x + b.gtkL, b.y + b.gtkT, frameW(b) - b.gtkL - b.gtkR, frameH(b) - b.gtkT - b.gtkB};
}
void Engine::setVisibleRect(Client &b, const Rect &t)
{
    geometry(b, t.x - b.gtkL, t.y - b.gtkT, t.w - 2 * left(b) + b.gtkL + b.gtkR,
             t.h - top(b) - left(b) + b.gtkT + b.gtkB);
}
void Engine::tile(Client &b, int side, int monitor)
{
    if (b.full || b.fixed() || side < 1 || side > 6)
        return;
    if (!b.max && !b.tile)
    {
        b.oldx = b.x;
        b.oldy = b.y;
        b.oldw = b.w;
        b.oldh = b.h;
    }
    b.max = false;
    b.tile = side;
    setVisibleRect(b, snapTarget(side, monitor >= 0 ? monitor : monitorFor(b)));
    state(b);
    draw(b);
}
// dev28: Super+arrows move between halves, quarters and maximized, as people expect
// from other desktops: Up from a left half gives the top-left quarter, and so on.
void Engine::tileStep(Client &b, Bind action)
{
    if (b.full)
        return;
    const int t = b.tile;
    int next = -1; // -1 nothing, 0 restore, 1-6 tile, 7 maximize, 8 minimize
    switch (action)
    {
    case Bind::TileLeft:
        next = t == 2 ? 0 : t == 4 ? 3 : t == 6 ? 5 : t == 3 || t == 5 ? t : 1;
        break;
    case Bind::TileRight:
        next = t == 1 ? 0 : t == 3 ? 4 : t == 5 ? 6 : t == 4 || t == 6 ? t : 2;
        break;
    case Bind::Maximize:
        next = t == 1 ? 3 : t == 2 ? 4 : t == 5 ? 1 : t == 6 ? 2 : t == 3 || t == 4 ? -1 : 7;
        break;
    case Bind::RestoreOrMinimize:
        next = b.max ? 0 : t == 3 ? 1 : t == 4 ? 2 : t == 1 ? 5 : t == 2 ? 6 : t ? 0 : 8;
        break;
    default:
        return;
    }
    if (next == 0)
        restore(b);
    else if (next >= 1 && next <= 6)
    {
        if (b.max)
        {
            // Keep the size it had before it was maximized for a later restore.
            b.max = false;
            b.tile = 0;
            const int ox = b.oldx, oy = b.oldy, ow = b.oldw, oh = b.oldh;
            tile(b, next);
            b.oldx = ox;
            b.oldy = oy;
            b.oldw = ow;
            b.oldh = oh;
        }
        else
            tile(b, next);
    }
    else if (next == 7)
        maximize(b, true);
    else if (next == 8)
        hide(b);
}
void Engine::setFrameMetrics(int border, int title)
{
    border = std::clamp(border, 0, 12);
    title = std::clamp(title, 26, 56);
    if (border == frameBorder && title == titleHeight)
        return;
    // Maximized and tiled windows keep the area they cover; the others keep their
    // content size and their frame grows or shrinks around it.
    std::map<xcb_window_t, Rect> keep;
    for (auto &[w, b] : clients)
        if (!b.full && !b.bare && (b.max || b.tile))
            keep[w] = visibleRect(b);
    frameBorder = border;
    titleHeight = title;
    if (!c)
        return;
    for (auto &[w, b] : clients)
    {
        if (b.full || b.bare)
            continue;
        extents(b);
        if (keep.count(w))
            setVisibleRect(b, keep[w]);
        else
            geometry(b, b.x, b.y, b.w, b.h);
        draw(b);
    }
    xcb_flush(c);
}
void Engine::restore(Client &b)
{
    if (b.max)
        maximize(b, false);
    else if (b.tile)
    {
        b.tile = 0;
        geometry(b, b.oldx, b.oldy, b.oldw, b.oldh);
        state(b);
        draw(b);
    }
}
void Engine::moveToMonitor(Client &b, int direction)
{
    if (mons.size() < 2)
        return;
    std::vector<int> order(mons.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = int(i);
    std::sort(order.begin(), order.end(),
              [&](int a, int z) {
                  return mons[a].x < mons[z].x || (mons[a].x == mons[z].x && mons[a].y < mons[z].y);
              });
    const int from = monitorFor(b);
    const int pos = int(std::find(order.begin(), order.end(), from) - order.begin());
    const int next = pos + direction;
    if (next < 0 || next >= int(order.size()))
        return;
    const int to = order[next];
    const auto &src = works[from], &dst = works[to];
    auto shift = [&](int &x, int &y)
    {
        x = x - src.x + dst.x;
        y = y - src.y + dst.y;
    };
    if (b.full)
    {
        shift(b.oldx, b.oldy);
        const auto &m = mons[to];
        geometry(b, m.x, m.y, m.w, m.h);
    }
    else if (b.max)
    {
        shift(b.oldx, b.oldy);
        geometry(b, dst.x, dst.y, dst.w - 2 * left(b), dst.h - top(b) - left(b));
    }
    else if (b.tile)
    {
        shift(b.oldx, b.oldy);
        tile(b, b.tile, to);
    }
    else
    {
        int x = b.x, y = b.y;
        shift(x, y);
        x = std::clamp(x, dst.x, std::max(dst.x, dst.x + dst.w - frameW(b)));
        y = std::clamp(y, dst.y, std::max(dst.y, dst.y + dst.h - frameH(b)));
        geometry(b, x, y, b.w, b.h);
    }
}
void Engine::showDesktop(bool on)
{
    if (on != showingDesktop)
    {
        if (on)
        {
            shownBefore.clear();
            for (auto w : stack)
            {
                auto &b = clients.at(w);
                if (visible(b) && b.kind != Kind::Notification)
                    shownBefore.push_back(w);
            }
            for (auto w : shownBefore)
                hideOne(clients.at(w));
            showingDesktop = true;
            focus(0);
        }
        else
        {
            showingDesktop = false;
            auto list = shownBefore;
            shownBefore.clear();
            for (auto w : list)
                if (clients.count(w))
                    showOne(clients.at(w));
            focusFallback();
        }
    }
    set(root, "_NET_SHOWING_DESKTOP", XCB_ATOM_CARDINAL, {showingDesktop ? 1u : 0u});
    update();
}

// ---------------------------------------------------------------------------
// Interactive move and resize
// ---------------------------------------------------------------------------
void Engine::startDrag(Client &b, int mode, int edges, int rx, int ry, bool clickToEnd)
{
    if (b.full || (mode == 2 && (b.fixed() || !edges)))
        return;
    if (drag.win)
        endDrag(false);
    drag = {};
    drag.win = b.win;
    drag.mode = mode;
    drag.edges = edges;
    drag.rx = rx;
    drag.ry = ry;
    drag.x = b.x;
    drag.y = b.y;
    drag.w = b.w;
    drag.h = b.h;
    drag.clickToEnd = clickToEnd;
    drag.started = clickToEnd;
    if (mode == 1 && (b.max || b.tile))
        drag.restoreOnMove = true;
    if (mode == 2 && b.tile && !b.max &&
        (edges == EdgeLeft || edges == EdgeRight || edges == EdgeTop || edges == EdgeBottom))
    {
        // dev28: the edge between two tiled windows moves both of them.
        const Rect me = visibleRect(b);
        drag.vx = me.x;
        drag.vy = me.y;
        drag.vw = me.w;
        drag.vh = me.h;
        const int monitor = monitorFor(b);
        for (auto &[w, n] : clients)
        {
            if (w == b.win || !n.tile || n.max || n.full || !visible(n) || monitorFor(n) != monitor)
                continue;
            const Rect r = visibleRect(n);
            const bool overlapV = r.y < me.y + me.h && r.y + r.h > me.y;
            const bool overlapH = r.x < me.x + me.w && r.x + r.w > me.x;
            int edge = 0;
            if (edges == EdgeRight && overlapV && std::abs(r.x - (me.x + me.w)) <= 3)
                edge = EdgeLeft;
            else if (edges == EdgeLeft && overlapV && std::abs(r.x + r.w - me.x) <= 3)
                edge = EdgeRight;
            else if (edges == EdgeBottom && overlapH && std::abs(r.y - (me.y + me.h)) <= 3)
                edge = EdgeTop;
            else if (edges == EdgeTop && overlapH && std::abs(r.y + r.h - me.y) <= 3)
                edge = EdgeBottom;
            if (edge)
                drag.neighbours.push_back({w, edge, r.x, r.y, r.w, r.h});
        }
    }
    if (mode == 2 && (b.max || b.tile) && drag.neighbours.empty())
    {
        // Resizing a maximized or tiled window keeps its size and drops the state.
        b.max = false;
        b.tile = 0;
        state(b);
        draw(b);
    }
    grabPointer();
}
bool Engine::grabPointer()
{
    auto r =
        REPLY(xcb_grab_pointer_reply_t,
              xcb_grab_pointer_reply(
                  c,
                  xcb_grab_pointer(c, 0, root,
                                   XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE |
                                       XCB_EVENT_MASK_POINTER_MOTION,
                                   XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC, XCB_NONE,
                                   cursor(drag.mode == 1 ? 16 : drag.edges), XCB_CURRENT_TIME),
                  nullptr));
    drag.grabbed = r && r->status == XCB_GRAB_STATUS_SUCCESS;
    if (!drag.clickToEnd)
    {
        // The button may already be up (a fast click, or a late _NET_WM_MOVERESIZE).
        auto q = REPLY(xcb_query_pointer_reply_t,
                       xcb_query_pointer_reply(c, xcb_query_pointer(c, root), nullptr));
        if (q && !(q->mask & ButtonsMask) && (drag.grabbed || drag.grabTries > 0))
        {
            endDrag(false);
            return false;
        }
    }
    return drag.grabbed;
}
void Engine::dragMotion(int rx, int ry)
{
    auto it = clients.find(drag.win);
    if (it == clients.end())
    {
        endDrag(false);
        return;
    }
    auto &b = it->second;
    const int dx = rx - drag.rx, dy = ry - drag.ry;
    if (!drag.started)
    {
        if (std::abs(dx) < DragThreshold && std::abs(dy) < DragThreshold)
            return;
        drag.started = true;
        if (drag.restoreOnMove && (b.max || b.tile))
        {
            // Pull a maximized or tiled window off: restore its size under the pointer.
            const double ratio =
                std::clamp(double(drag.rx - b.x) / std::max(1, frameW(b)), 0.0, 1.0);
            const int ow = b.oldw > 0 ? b.oldw : b.w, oh = b.oldh > 0 ? b.oldh : b.h;
            b.max = false;
            b.tile = 0;
            drag.x = drag.rx - int(ratio * (ow + 2 * left(b)));
            drag.y = b.y;
            drag.w = ow;
            drag.h = oh;
            state(b);
        }
    }
    if (drag.mode == 1)
    {
        int nx = drag.x + dx, ny = drag.y + dy;
        const int mi = monitorAt(rx, ry);
        const auto &a = works[mi];
        const int vx = nx + b.gtkL, vy = ny + b.gtkT;
        const int vw = drag.w + 2 * left(b) - b.gtkL - b.gtkR,
                  vh = drag.h + top(b) + left(b) - b.gtkT - b.gtkB;
        // Magnetic work-area edges.
        if (std::abs(vx - a.x) < SnapDistance)
            nx = a.x - b.gtkL;
        else if (std::abs(vx + vw - (a.x + a.w)) < SnapDistance)
            nx = a.x + a.w - vw - b.gtkL;
        if (std::abs(vy - a.y) < SnapDistance)
            ny = a.y - b.gtkT;
        else if (std::abs(vy + vh - (a.y + a.h)) < SnapDistance)
            ny = a.y + a.h - vh - b.gtkT;
        geometry(b, nx, ny, drag.w, drag.h);
        // Quick tiling at the outer screen edges (not between two monitors).
        auto onScreen = [&](int px, int py)
        {
            return std::any_of(mons.begin(), mons.end(),
                               [&](const Rect &m) { return m.contains(px, py); });
        };
        const auto &m = mons[mi];
        int snap = 0;
        if (!b.fixed())
        {
            // dev28: the corners give quarters. A corner reaches an eighth of the side
            // (at most 100 px), so halves stay easy to hit.
            const int cornerY = std::min(100, m.h / 8), cornerX = std::min(100, m.w / 8);
            const bool atLeft = rx <= m.x + 1 && !onScreen(m.x - 4, ry);
            const bool atRight = rx >= m.x + m.w - 2 && !onScreen(m.x + m.w + 3, ry);
            const bool atTop = ry <= m.y + 1 && !onScreen(rx, m.y - 4);
            const bool atBottom = ry >= m.y + m.h - 2 && !onScreen(rx, m.y + m.h + 3);
            const bool nearTop = ry < m.y + cornerY, nearBottom = ry >= m.y + m.h - cornerY;
            const bool nearLeft = rx < m.x + cornerX, nearRight = rx >= m.x + m.w - cornerX;
            if (atLeft)
                snap = nearTop ? 3 : nearBottom ? 5 : 1;
            else if (atRight)
                snap = nearTop ? 4 : nearBottom ? 6 : 2;
            else if (atTop)
                snap = nearLeft ? 3 : nearRight ? 4 : 7;
            else if (atBottom && (nearLeft || nearRight))
                snap = nearLeft ? 5 : 6;
        }
        if (snap != drag.snap || mi != drag.snapMonitor)
        {
            drag.snap = snap;
            drag.snapMonitor = mi;
            if (snap)
            {
                const auto r = snapTarget(snap, mi);
                outline(&r);
            }
            else
                outline(nullptr);
        }
        return;
    }
    int x = drag.x, y = drag.y, w = drag.w, h = drag.h;
    if (drag.edges & EdgeLeft)
        w = drag.w - dx;
    if (drag.edges & EdgeRight)
        w = drag.w + dx;
    if (drag.edges & EdgeTop)
        h = drag.h - dy;
    if (drag.edges & EdgeBottom)
        h = drag.h + dy;
    int minw = std::max(b.minW, 60), minh = std::max(b.minH, 30);
    if (b.maxW)
        minw = std::min(minw, b.maxW);
    if (b.maxH)
        minh = std::min(minh, b.maxH);
    w = std::max(w, minw);
    h = std::max(h, minh);
    constrain(b, w, h, true);
    if (!drag.neighbours.empty())
    {
        // Keep every neighbour at least MinTile wide or tall: limit our edge first.
        constexpr int MinTile = 120;
        for (const auto &n : drag.neighbours)
        {
            if (drag.edges == EdgeRight)
                w = std::min(w, drag.w + (n.x + n.w - MinTile) - (drag.vx + drag.vw));
            else if (drag.edges == EdgeLeft)
                w = std::min(w, drag.w + drag.vx - (n.x + MinTile));
            else if (drag.edges == EdgeBottom)
                h = std::min(h, drag.h + (n.y + n.h - MinTile) - (drag.vy + drag.vh));
            else if (drag.edges == EdgeTop)
                h = std::min(h, drag.h + drag.vy - (n.y + MinTile));
        }
        w = std::max(w, minw);
        h = std::max(h, minh);
    }
    // The opposite edge stays where it was.
    if (drag.edges & EdgeLeft)
        x = drag.x + drag.w - w;
    if (drag.edges & EdgeTop)
        y = drag.y + drag.h - h;
    geometry(b, x, y, w, h);
    if (drag.neighbours.empty())
        return;
    const Rect me = visibleRect(b);
    for (const auto &n : drag.neighbours)
    {
        auto nb = clients.find(n.win);
        if (nb == clients.end())
            continue;
        Rect r{n.x, n.y, n.w, n.h};
        if (n.edge == EdgeLeft)
            r = {me.x + me.w, n.y, n.x + n.w - (me.x + me.w), n.h};
        else if (n.edge == EdgeRight)
            r = {n.x, n.y, me.x - n.x, n.h};
        else if (n.edge == EdgeTop)
            r = {n.x, me.y + me.h, n.w, n.y + n.h - (me.y + me.h)};
        else if (n.edge == EdgeBottom)
            r = {n.x, n.y, n.w, me.y - n.y};
        setVisibleRect(nb->second, r);
    }
}
void Engine::endDrag(bool commit)
{
    const auto win = drag.win;
    const int snap = drag.snap, monitor = drag.snapMonitor, mode = drag.mode;
    const int startX = drag.x, startY = drag.y, startW = drag.w, startH = drag.h;
    const bool grabbed = drag.grabbed;
    drag = {};
    if (grabbed)
        xcb_ungrab_pointer(c, XCB_CURRENT_TIME);
    outline(nullptr);
    auto it = clients.find(win);
    if (!commit || it == clients.end() || mode != 1 || !snap)
        return;
    auto &b = it->second;
    if (snap == 7)
        maximize(b, true, monitor);
    else
        tile(b, snap, monitor);
    // Restoring returns to where the window was before it was dragged to the edge.
    if (b.max || b.tile)
    {
        b.oldx = startX;
        b.oldy = startY;
        b.oldw = startW;
        b.oldh = startH;
    }
}
void Engine::outline(const Rect *r)
{
    if (!r)
    {
        for (auto w : outlineWins)
            if (w)
                xcb_unmap_window(c, w);
        return;
    }
    if (!outlineWins[0])
        for (auto &w : outlineWins)
        {
            w = xcb_generate_id(c);
            uint32_t values[] = {pixel(activeOutline), 1};
            xcb_create_window(c, XCB_COPY_FROM_PARENT, w, root, 0, 0, 1, 1, 0,
                              XCB_WINDOW_CLASS_INPUT_OUTPUT, s->root_visual,
                              XCB_CW_BACK_PIXEL | XCB_CW_OVERRIDE_REDIRECT, values);
        }
    const int t = 4;
    const Rect parts[4] = {{r->x, r->y, r->w, t},
                           {r->x, r->y + r->h - t, r->w, t},
                           {r->x, r->y, t, r->h},
                           {r->x + r->w - t, r->y, t, r->h}};
    for (int i = 0; i < 4; ++i)
    {
        uint32_t color = pixel(activeOutline);
        xcb_change_window_attributes(c, outlineWins[i], XCB_CW_BACK_PIXEL, &color);
        uint32_t v[] = {uint32_t(parts[i].x), uint32_t(parts[i].y),
                        uint32_t(std::max(1, parts[i].w)), uint32_t(std::max(1, parts[i].h)),
                        XCB_STACK_MODE_ABOVE};
        xcb_configure_window(c, outlineWins[i],
                             XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH |
                                 XCB_CONFIG_WINDOW_HEIGHT | XCB_CONFIG_WINDOW_STACK_MODE,
                             v);
        xcb_map_window(c, outlineWins[i]);
        xcb_clear_area(c, 0, outlineWins[i], 0, 0, 0, 0);
    }
}

// ---------------------------------------------------------------------------
// Public operations for the Qt side
// ---------------------------------------------------------------------------
Engine::MenuState Engine::menuState(const Client &b) const
{
    MenuState m;
    m.maximized = b.max;
    m.above = b.above;
    m.sticky = b.sticky;
    m.resizable = !b.fixed();
    m.desktop = b.desktop;
    m.desktops = desktops;
    return m;
}
void Engine::openMenu(Client &b, int x, int y)
{
    if (windowMenu)
        windowMenu(b.win, x, y, menuState(b));
}
void Engine::perform(xcb_window_t win, Action action, int argument)
{
    auto it = clients.find(win);
    if (!c || it == clients.end())
        return;
    auto &b = it->second;
    switch (action)
    {
    case Action::Minimize:
        hide(b);
        break;
    case Action::ToggleMaximize:
        if (b.tile)
            restore(b);
        else
            maximize(b, !b.max);
        break;
    case Action::ToggleAbove:
        b.above = !b.above;
        if (b.above)
            b.below = false;
        state(b);
        restack();
        break;
    case Action::ToggleSticky:
        setSticky(b, !b.sticky);
        break;
    case Action::Close:
        close(b);
        break;
    case Action::Move:
    case Action::Resize:
    {
        if (b.full || (action == Action::Resize && b.fixed()))
            break;
        restore(b);
        const bool move = action == Action::Move;
        const int px = move ? b.x + frameW(b) / 2 : b.x + frameW(b) - 1;
        const int py = move ? b.y + std::max(1, top(b) / 2) : b.y + frameH(b) - 1;
        xcb_warp_pointer(c, XCB_NONE, root, 0, 0, 0, 0, int16_t(px), int16_t(py));
        startDrag(b, move ? 1 : 2, move ? 0 : (EdgeRight | EdgeBottom), px, py, true);
        break;
    }
    case Action::ToDesktop:
        moveDesktop(b, uint32_t(argument));
        break;
    }
    update();
    xcb_flush(c);
}
Engine::Icon Engine::icon(xcb_window_t w, int preferred)
{
    Icon out;
    if (!c)
        return out;
    auto r =
        REPLY(xcb_get_property_reply_t,
              xcb_get_property_reply(
                  c, xcb_get_property(c, 0, w, atom("_NET_WM_ICON"), XCB_ATOM_CARDINAL, 0, 1 << 20),
                  nullptr));
    if (!r || r->format != 32)
        return out;
    auto p = static_cast<const uint32_t *>(xcb_get_property_value(r.get()));
    const size_t n = size_t(xcb_get_property_value_length(r.get())) / 4;
    size_t best = 0, bestW = 0, bestH = 0;
    bool found = false;
    for (size_t i = 0; i + 2 <= n;)
    {
        const size_t iw = p[i], ih = p[i + 1];
        if (!iw || !ih || iw > 1024 || ih > 1024 || i + 2 + iw * ih > n)
            break;
        const bool better =
            !found ||
            (bestW < size_t(preferred) ? iw > bestW : iw >= size_t(preferred) && iw < bestW);
        if (better)
        {
            best = i + 2;
            bestW = iw;
            bestH = ih;
            found = true;
        }
        i += 2 + iw * ih;
    }
    if (!found)
        return out;
    out.width = int(bestW);
    out.height = int(bestH);
    out.argb.assign(p + best, p + best + bestW * bestH);
    return out;
}
std::vector<Engine::WindowInfo> Engine::switchInfos()
{
    std::vector<WindowInfo> list;
    for (auto w : switchList)
    {
        auto it = clients.find(w);
        if (it == clients.end())
            continue;
        WindowInfo info;
        info.win = w;
        info.frame = it->second.frame;
        info.title = windowTitle(w);
        info.wmClass = windowClass(w);
        info.minimized = it->second.hidden;
        list.push_back(std::move(info));
    }
    return list;
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------
void Engine::keys()
{
    overviewKeyPending = 0;
    auto setup = xcb_get_setup(c);
    auto count = setup->max_keycode - setup->min_keycode + 1;
    auto r = REPLY(xcb_get_keyboard_mapping_reply_t,
                   xcb_get_keyboard_mapping_reply(
                       c, xcb_get_keyboard_mapping(c, setup->min_keycode, count), nullptr));
    if (!r)
        return;
    auto syms = xcb_get_keyboard_mapping_keysyms(r.get());
    keysymsPerCode = r->keysyms_per_keycode;
    minKeycode = setup->min_keycode;
    keysyms.assign(syms, syms + xcb_get_keyboard_mapping_keysyms_length(r.get()));
    xcb_ungrab_key(c, XCB_GRAB_ANY, root, XCB_MOD_MASK_ANY);
    for (int i = 0; i < count; ++i)
    {
        auto code = uint8_t(setup->min_keycode + i);
        const uint32_t sym = keysym(code, 0);
                for (const auto &binding : bindings)
            if (binding.sym == sym && !(binding.sym == XK_Super_L && !binding.mods))
                for (auto extra : LockCombos)
                    xcb_grab_key(c, 0, root, binding.mods | extra, code, XCB_GRAB_MODE_ASYNC,
                                 XCB_GRAB_MODE_ASYNC);
    }
}
void Engine::setBindings(std::vector<Binding> next)
{
    bindings = std::move(next);
    if (c)
    {
        keys();
        xcb_flush(c);
    }
}
void Engine::run(Bind action)
{
    Client *a = clients.count(active) ? &clients.at(active) : nullptr;
    switch (action)
    {
    case Bind::Menu:
        if (launchMenu)
            launchMenu();
        break;
    case Bind::Run:
        if (launchRun)
            launchRun();
        break;
    case Bind::Close:
        if (a)
            close(*a);
        break;
    case Bind::WindowMenu:
        // Opened on key release: a popup cannot grab the keyboard while F3 is held.
        if (a)
            menuKeyPending = a->win;
        break;
    case Bind::PrevDesktop:
        desktop((current + desktops - 1) % desktops);
        break;
    case Bind::NextDesktop:
        desktop((current + 1) % desktops);
        break;
    case Bind::Logout:
        if (launchLogout)
            launchLogout();
        break;
    case Bind::Lock:
        if (launchLock)
            launchLock();
        break;
    case Bind::ScreenshotFull:
    case Bind::ScreenshotWindow:
    case Bind::ScreenshotArea:
        if (launchScreenshot)
            launchScreenshot(action == Bind::ScreenshotFull     ? "--full"
                             : action == Bind::ScreenshotWindow ? "--window"
                                                                : "--area");
        break;
            case Bind::Custom: // handled where the key arrives
        break;
        case Bind::Clipboard:
        if (launchClipboard)
            launchClipboard();
        break;
    case Bind::Overview:
        if (launchOverview)
            launchOverview();
        break;
    case Bind::Switch:
        startSwitch(false);
        break;
    case Bind::SwitchBack:
        startSwitch(true);
        break;
    case Bind::TileLeft:
    case Bind::TileRight:
    case Bind::Maximize:
    case Bind::RestoreOrMinimize:
        if (a)
            tileStep(*a, action);
        break;
    case Bind::ShowDesktop:
        showDesktop(!showingDesktop);
        break;
    case Bind::MonitorLeft:
        if (a)
            moveToMonitor(*a, -1);
        break;
    case Bind::MonitorRight:
        if (a)
            moveToMonitor(*a, 1);
        break;
    }
}
void Engine::key(xcb_key_press_event_t *e)
{
    const uint32_t sym = keysym(e->detail, 0);
    const uint16_t mods = e->state & ModMask;
    // A passive core grab may consume the XI2 raw press. Do not also treat Super as a tap.
    if (sym != XK_Super_L && sym != XK_Super_R)
        tapClean = false;
    if (switching)
    {
        if (sym == XK_Tab)
            stepSwitch(mods & XCB_MOD_MASK_SHIFT ? -1 : 1);
        else if (sym == XK_Left || sym == XK_Up)
            stepSwitch(-1);
        else if (sym == XK_Right || sym == XK_Down)
            stepSwitch(1);
        else if (sym == XK_Escape)
            endSwitch(false);
        else if (sym == XK_Return || sym == XK_KP_Enter)
            endSwitch(true);
        return;
    }
        for (const auto &binding : bindings)
        if (binding.sym == sym && binding.mods == mods)
        {
            if (binding.action == Bind::Overview)
            {
                // The panel refuses to open while any client has grabbed the keyboard.
                // A passive XGrabKey is active until its trigger key is released.
                overviewKeyPending = e->detail;
                tapClean = false;
                tapSym = 0;
            }
            else if (binding.action == Bind::Custom)
            {
                if (launchCustom)
                    launchCustom(binding.custom);
            }
            else
                run(binding.action);
            return;
        }
}
void Engine::finishOverviewKey()
{
    if (!overviewKeyPending)
        return;
    overviewKeyPending = 0;
    if (switching || drag.mode != 0)
        return;
    // Release only our own grab, never a different client's. Synchronize before
    // asking the separate panel process to open its keyboard-driven overview.
    xcb_ungrab_keyboard(c, XCB_CURRENT_TIME);
    auto sync = REPLY(xcb_get_input_focus_reply_t,
                      xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
    if (sync)
        run(Bind::Overview);
}
void Engine::keyRelease(xcb_key_release_event_t *e)
{
    if (detectableRepeat && overviewKeyPending == e->detail)
        finishOverviewKey();
    // Without detectable autorepeat, dispatch() checks the physical key state
    // after processing the entire batch, not between synthetic release/press pairs.
    const uint32_t sym = keysym(e->detail, 0), alt = keysym(e->detail, 1);
    auto isAlt = [](uint32_t k)
    { return k == XK_Alt_L || k == XK_Alt_R || k == XK_Meta_L || k == XK_Meta_R; };
    if (switching && (isAlt(sym) || (!sym && isAlt(alt))))
        endSwitch(true);
    if (menuKeyPending && sym == XK_F3)
    {
        const auto w = menuKeyPending;
        menuKeyPending = 0;
        if (auto it = clients.find(w); it != clients.end())
            openMenu(it->second, it->second.x + left(it->second) + 4,
                     it->second.y + top(it->second));
    }
}
void Engine::startSwitch(bool back)
{
    std::vector<xcb_window_t> list;
    auto eligible = [&](xcb_window_t w)
    {
        auto it = clients.find(w);
        return it != clients.end() && !it->second.skipTaskbar() &&
               (it->second.sticky || it->second.desktop == current) &&
               std::find(list.begin(), list.end(), w) == list.end();
    };
    for (auto w : mru)
        if (eligible(w))
            list.push_back(w);
    for (auto i = stack.rbegin(); i != stack.rend(); ++i)
        if (eligible(*i))
            list.push_back(*i);
    if (list.empty())
        return;
    if (list.size() == 1)
    {
        show(clients.at(list[0]));
        return;
    }
    const int first = list[0] == groupRoot(active) || list[0] == active ? 1 : 0;
    const int index = back ? int(list.size()) - 1 : first;
    auto g =
        REPLY(xcb_grab_keyboard_reply_t,
              xcb_grab_keyboard_reply(c,
                                      xcb_grab_keyboard(c, 0, root, XCB_CURRENT_TIME,
                                                        XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC),
                                      nullptr));
    if (!g || g->status != XCB_GRAB_STATUS_SUCCESS)
    {
        show(clients.at(list[index]));
        return;
    }
    switching = true;
    switchList = list;
    switchIndex = index;
    // A quick Alt+Tab may release Alt before the grab: switch at once.
    auto q = REPLY(xcb_query_pointer_reply_t,
                   xcb_query_pointer_reply(c, xcb_query_pointer(c, root), nullptr));
    if (q && !(q->mask & XCB_KEY_BUT_MASK_MOD_1))
    {
        endSwitch(true);
        return;
    }
    if (switcherShow)
        switcherShow(switchInfos(), switchIndex);
}
void Engine::stepSwitch(int delta)
{
    const int n = int(switchList.size());
    if (!switching || !n)
        return;
    switchIndex = ((switchIndex + delta) % n + n) % n;
    if (switcherSelect)
        switcherSelect(switchIndex);
}
void Engine::endSwitch(bool commit)
{
    if (!switching)
        return;
    switching = false;
    xcb_ungrab_keyboard(c, XCB_CURRENT_TIME);
    if (switcherHide)
        switcherHide();
    const auto list = switchList;
    const int index = switchIndex;
    switchList.clear();
    if (commit && index >= 0 && index < int(list.size()))
        if (auto it = clients.find(list[index]); it != clients.end())
            show(it->second);
}

// ---------------------------------------------------------------------------
// Event dispatch
// ---------------------------------------------------------------------------
void Engine::raw(xcb_generic_event_t *ev)
{
    auto *g = reinterpret_cast<xcb_ge_generic_event_t *>(ev);
    if (g->event_type == XCB_INPUT_RAW_BUTTON_PRESS)
    {
        tapClean = false; // Super+drag moves windows: no tap
        return;
    }
    if (g->event_type != XCB_INPUT_RAW_KEY_PRESS && g->event_type != XCB_INPUT_RAW_KEY_RELEASE)
        return;
    auto *e = reinterpret_cast<xcb_input_raw_key_press_event_t *>(ev);
    const uint32_t code = e->detail;
    const uint32_t sym = code < 256 ? keysym(uint8_t(code), 0) : 0;
    const bool super = sym == XK_Super_L || sym == XK_Super_R;
    if (g->event_type == XCB_INPUT_RAW_KEY_PRESS)
    {
        if (e->flags & XCB_INPUT_KEY_EVENT_FLAGS_KEY_REPEAT)
            return;
        if (super && !tapSym)
        {
            tapSym = sym;
            tapTime = e->time;
            // Ctrl+Super is no tap. Raw releases of keys the core grab took are not always
            // delivered, so the modifiers are asked for here instead of being tracked.
            auto p = REPLY(xcb_query_pointer_reply_t,
                           xcb_query_pointer_reply(c, xcb_query_pointer(c, root), nullptr));
            tapClean = p && !(p->mask & (XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL |
                                         XCB_MOD_MASK_1 | ButtonsMask));
        }
        else
            tapClean = false;
        return;
    }
    if (!super || !tapSym)
        return;
    const bool tap = tapClean && e->time - tapTime < 600 && !switching && drag.mode == 0;
    tapSym = 0;
    tapClean = false;
    if (!tap)
        return;
    for (const auto &binding : bindings)
        if (binding.sym == XK_Super_L && !binding.mods)
        {
            if (binding.action == Bind::Custom)
            {
                if (launchCustom)
                    launchCustom(binding.custom);
            }
            else
                run(binding.action);
            return;
        }
}
void Engine::event(xcb_generic_event_t *ev)
{
    const uint8_t type = ev->response_type & 0x7f;
    if (type == XCB_GE_GENERIC && xiOpcode >= 0 &&
        reinterpret_cast<xcb_ge_generic_event_t *>(ev)->extension == xiOpcode)
    {
        raw(ev);
        return;
    }
    if (randrBase >= 0 && type == randrBase + XCB_RANDR_SCREEN_CHANGE_NOTIFY)
    {
        monitors();
        workarea();
        return;
    }
    switch (type)
    {
    case XCB_MAP_REQUEST:
    {
        auto e = reinterpret_cast<xcb_map_request_event_t *>(ev);
        if (clients.count(e->window))
            show(clients.at(e->window));
        else
            manage(e->window, false);
        break;
    }
    case XCB_CONFIGURE_REQUEST:
    {
        auto e = reinterpret_cast<xcb_configure_request_event_t *>(ev);
        auto it = clients.find(e->window);
        if (it != clients.end())
        {
            auto &b = it->second;
            if (b.max || b.full || b.tile || drag.win == b.win)
            {
                configure(b);
                break;
            }
            int x = (e->value_mask & XCB_CONFIG_WINDOW_X) ? e->x - left(b) : b.x;
            int y = (e->value_mask & XCB_CONFIG_WINDOW_Y) ? e->y - top(b) : b.y;
            int w = (e->value_mask & XCB_CONFIG_WINDOW_WIDTH) ? e->width : b.w;
            int h = (e->value_mask & XCB_CONFIG_WINDOW_HEIGHT) ? e->height : b.h;
            constrain(b, w, h, false);
            geometry(b, x, y, w, h);
            if ((e->value_mask & XCB_CONFIG_WINDOW_STACK_MODE) &&
                e->stack_mode == XCB_STACK_MODE_ABOVE && visible(b))
                focus(b.win);
        }
        else
        {
            uint32_t v[7];
            int i = 0;
            for (auto [bit, val] : std::initializer_list<std::pair<uint16_t, uint32_t>>{
                     {XCB_CONFIG_WINDOW_X, uint32_t(e->x)},
                     {XCB_CONFIG_WINDOW_Y, uint32_t(e->y)},
                     {XCB_CONFIG_WINDOW_WIDTH, e->width},
                     {XCB_CONFIG_WINDOW_HEIGHT, e->height},
                     {XCB_CONFIG_WINDOW_BORDER_WIDTH, e->border_width},
                     {XCB_CONFIG_WINDOW_SIBLING, e->sibling},
                     {XCB_CONFIG_WINDOW_STACK_MODE, e->stack_mode}})
                if (e->value_mask & bit)
                    v[i++] = val;
            xcb_configure_window(c, e->window, e->value_mask, v);
            if ((e->value_mask & XCB_CONFIG_WINDOW_STACK_MODE) &&
                std::find(layers.begin(), layers.end(), e->window) != layers.end())
                restack();
        }
        break;
    }
    case XCB_UNMAP_NOTIFY:
    {
        auto e = reinterpret_cast<xcb_unmap_notify_event_t *>(ev);
        auto it = clients.find(e->window);
        if (it != clients.end() && it->second.bare && e->event == root && !e->from_configure)
        {
            if (it->second.ignoredUnmaps)
                --it->second.ignoredUnmaps;
            else
                release(e->window, false, false);
        }
        else if (it != clients.end() && !it->second.bare && e->event == it->second.frame &&
                 !e->from_configure)
        {
            auto a = REPLY(xcb_get_window_attributes_reply_t,
                           xcb_get_window_attributes_reply(
                               c, xcb_get_window_attributes(c, e->window), nullptr));
            release(e->window, !a, false);
        }
        else if (e->event == root)
        {
            auto i = std::find(layers.begin(), layers.end(), e->window);
            if (i != layers.end())
            {
                layers.erase(i);
                layerKind.erase(e->window);
                workarea();
                restack();
                update();
            }
        }
        break;
    }
    case XCB_REPARENT_NOTIFY:
    {
        auto e = reinterpret_cast<xcb_reparent_notify_event_t *>(ev);
        auto i = clients.find(e->window);
        if (i != clients.end() && e->parent != (i->second.bare ? root : i->second.frame))
        {
            auto tree = REPLY(xcb_query_tree_reply_t,
                              xcb_query_tree_reply(c, xcb_query_tree(c, e->window), nullptr));
            if (tree && tree->parent != (i->second.bare ? root : i->second.frame))
                release(e->window, false, false);
        }
        break;
    }
    case XCB_DESTROY_NOTIFY:
    {
        auto e = reinterpret_cast<xcb_destroy_notify_event_t *>(ev);
        release(e->window, true, false);
        auto i = std::find(layers.begin(), layers.end(), e->window);
        if (i != layers.end())
        {
            layers.erase(i);
            layerKind.erase(e->window);
            workarea();
            restack();
            update();
        }
        break;
    }
    case XCB_EXPOSE:
    {
        auto e = reinterpret_cast<xcb_expose_event_t *>(ev);
        if (auto b = frame(e->window); b && e->count == 0)
            draw(*b);
        break;
    }
    case XCB_PROPERTY_NOTIFY:
    {
        auto e = reinterpret_cast<xcb_property_notify_event_t *>(ev);
        if (auto i = clients.find(e->window); i != clients.end())
        {
            auto &b = i->second;
            if (e->atom == atom("_NET_WM_NAME") || e->atom == XCB_ATOM_WM_NAME)
                draw(b);
            else if (e->atom == XCB_ATOM_WM_NORMAL_HINTS)
                readHints(b);
            else if (e->atom == XCB_ATOM_WM_TRANSIENT_FOR)
            {
                readTransient(b);
                state(b);
                restack();
            }
            else if (e->atom == atom("_GTK_FRAME_EXTENTS"))
                readGtkExtents(b);
            else if (e->atom == XCB_ATOM_WM_HINTS)
            {
                auto h = prop(b.win, XCB_ATOM_WM_HINTS);
                const bool urgent = !h.empty() && (h[0] & 256);
                if (urgent != b.attention && b.win != active)
                {
                    b.attention = urgent;
                    state(b);
                }
            }
        }
        if (std::find(layers.begin(), layers.end(), e->window) != layers.end())
        {
            if (e->atom == atom("_NET_WM_STRUT") || e->atom == atom("_NET_WM_STRUT_PARTIAL"))
                workarea();
            if (e->atom == atom("_LUVAREK_DESKLET") || e->atom == atom("_NET_WM_WINDOW_TYPE"))
            {
                if (int kind = computeLayerKind(e->window); kind >= 0)
                    layerKind[e->window] = kind;
                restack();
            }
        }
        break;
    }
    case XCB_CONFIGURE_NOTIFY:
    {
        auto e = reinterpret_cast<xcb_configure_notify_event_t *>(ev);
        if (e->window == root)
        {
            monitors();
            workarea();
        }
        break;
    }
    case XCB_BUTTON_PRESS:
    {
        auto e = reinterpret_cast<xcb_button_press_event_t *>(ev);
        if (drag.win)
        {
            if (drag.clickToEnd)
                endDrag(true);
            break;
        }
        if (switching)
            break;
        if (auto it = clients.find(e->event); it != clients.end())
        {
            // Passive grab on the client: click to focus, or a modifier drag.
            const bool modDrag =
                (e->state & dragModifier) && (e->detail == 1 || e->detail == 3) && !it->second.full;
            xcb_allow_events(c, modDrag ? XCB_ALLOW_ASYNC_POINTER : XCB_ALLOW_REPLAY_POINTER,
                             e->time);
            const auto win = e->event;
            focus(win);
            if (!modDrag || !clients.count(win))
                break;
            auto &b = clients.at(win);
            if (e->detail == 1)
                startDrag(b, 1, 0, e->root_x, e->root_y);
            else
            {
                const int cx = b.x + frameW(b) / 2, cy = b.y + frameH(b) / 2;
                startDrag(b, 2,
                          (e->root_x < cx ? EdgeLeft : EdgeRight) |
                              (e->root_y < cy ? EdgeTop : EdgeBottom),
                          e->root_x, e->root_y);
            }
            break;
        }
        auto b = frame(e->event);
        if (!b)
            break;
        const auto win = b->win;
        focus(win);
        if (!clients.count(win))
            break;
        b = &clients.at(win);
        if (b->full)
            break;
        const int x = e->event_x, y = e->event_y;
        const int edges = edgesAt(*b, x, y);
        const int hit = edges ? -1 : buttonAt(*b, x, y);
        if (e->detail == 1 && hit >= 0)
        {
            b->hover = b->pressed = hit;
            draw(*b);
            break;
        }
        if (e->detail == 1 && edges)
        {
            startDrag(*b, 2, edges, e->root_x, e->root_y);
            break;
        }
        if (y >= titleHeight)
            break;
        if (e->detail == 1)
        {
            if (lastClickWin == win && e->time - lastClickTime < DoubleClickMs &&
                std::abs(e->root_x - lastClickX) < 6 && std::abs(e->root_y - lastClickY) < 6)
            {
                lastClickWin = 0;
                if (b->tile)
                    restore(*b);
                else
                    maximize(*b, !b->max);
                break;
            }
            lastClickWin = win;
            lastClickTime = e->time;
            lastClickX = e->root_x;
            lastClickY = e->root_y;
            startDrag(*b, 1, 0, e->root_x, e->root_y);
        }
        else if (e->detail == 3)
            menuPending = win; // opened on release, once the implicit grab is gone
        break;
    }
    case XCB_MOTION_NOTIFY:
    {
        auto e = reinterpret_cast<xcb_motion_notify_event_t *>(ev);
        if (drag.win)
        {
            dragMotion(e->root_x, e->root_y);
            break;
        }
        if (auto b = frame(e->event))
        {
            const int edges = edgesAt(*b, e->event_x, e->event_y);
            setFrameCursor(*b, edges);
            const int hit = edges ? -1 : buttonAt(*b, e->event_x, e->event_y);
            if (hit != b->hover)
            {
                b->hover = hit;
                draw(*b);
            }
        }
        break;
    }
    case XCB_LEAVE_NOTIFY:
    {
        auto e = reinterpret_cast<xcb_leave_notify_event_t *>(ev);
        if (auto b = frame(e->event); b && b->hover != -1)
        {
            b->hover = -1;
            draw(*b);
        }
        break;
    }
    case XCB_BUTTON_RELEASE:
    {
        auto e = reinterpret_cast<xcb_button_release_event_t *>(ev);
        if (drag.win)
        {
            if (!drag.clickToEnd)
                endDrag(true);
            break;
        }
        if (e->detail == 3 && menuPending)
        {
            const auto w = menuPending;
            menuPending = 0;
            if (auto b = frame(e->event); b && b->win == w)
                openMenu(*b, e->root_x, e->root_y);
            break;
        }
        if (e->detail != 1)
            break;
        for (auto &[w, b] : clients)
            if (b.pressed != -1)
            {
                int pressed = b.pressed;
                b.pressed = -1;
                int hit = e->event == b.frame ? buttonAt(b, e->event_x, e->event_y) : -1;
                b.hover = hit;
                draw(b);
                if (hit == pressed)
                {
                    if (hit == 0)
                        close(b);
                    else if (hit == 1)
                        b.tile ? restore(b) : maximize(b, !b.max);
                    else if (hit == 2)
                        hide(b);
                }
                break;
            }
        break;
    }
    case XCB_KEY_PRESS:
        key(reinterpret_cast<xcb_key_press_event_t *>(ev));
        break;
    case XCB_KEY_RELEASE:
        keyRelease(reinterpret_cast<xcb_key_release_event_t *>(ev));
        break;
    case XCB_MAPPING_NOTIFY:
        keys();
        break;
    case XCB_CLIENT_MESSAGE:
    {
        auto e = reinterpret_cast<xcb_client_message_event_t *>(ev);
        if (e->format != 32)
            break;
        auto d = e->data.data32;
        if (e->type == atom("_NET_CURRENT_DESKTOP"))
        {
            desktop(d[0]);
            break;
        }
        if (e->type == atom("_NET_SHOWING_DESKTOP"))
        {
            showDesktop(d[0] != 0);
            break;
        }
        if (e->type == atom("_NET_REQUEST_FRAME_EXTENTS"))
        {
            auto i = clients.find(e->window);
            if (i != clients.end())
                extents(i->second);
            else if (undecorated(e->window) || readKind(e->window) == Kind::Splash ||
                     readKind(e->window) == Kind::Notification)
                set(e->window, "_NET_FRAME_EXTENTS", XCB_ATOM_CARDINAL, {0, 0, 0, 0});
            else
                set(e->window, "_NET_FRAME_EXTENTS", XCB_ATOM_CARDINAL,
                    {uint32_t(frameBorder), uint32_t(frameBorder), uint32_t(titleHeight),
                     uint32_t(frameBorder)});
            break;
        }
        auto it = clients.find(e->window);
        if (it == clients.end())
            break;
        auto &b = it->second;
        if (e->type == atom("_NET_ACTIVE_WINDOW"))
            show(b);
        else if (e->type == atom("_NET_CLOSE_WINDOW"))
            close(b);
        else if (e->type == atom("_NET_WM_DESKTOP"))
            moveDesktop(b, d[0]);
        else if (e->type == atom("WM_CHANGE_STATE") && d[0] == 3)
            hide(b);
        else if (e->type == atom("_NET_WM_MOVERESIZE"))
        {
            // Client-side decorations (GTK headerbars, Chromium, Firefox CSD).
            static const int directions[] = {
                EdgeLeft | EdgeTop,     EdgeTop,    EdgeRight | EdgeTop,   EdgeRight,
                EdgeRight | EdgeBottom, EdgeBottom, EdgeLeft | EdgeBottom, EdgeLeft};
            const uint32_t direction = d[2];
            if (direction == 11)
            {
                if (drag.win == b.win)
                    endDrag(false);
            }
            else if (direction <= 7)
                startDrag(b, 2, directions[direction], int32_t(d[0]), int32_t(d[1]));
            else if (direction == 8)
                startDrag(b, 1, 0, int32_t(d[0]), int32_t(d[1]));
            else if (direction == 9)
                perform(b.win, Action::Resize);
            else if (direction == 10)
                perform(b.win, Action::Move);
        }
        else if (e->type == atom("_NET_MOVERESIZE_WINDOW"))
        {
            if (b.max || b.full || b.tile)
                break;
            const uint32_t flags = d[0];
            int x = b.x + left(b), y = b.y + top(b), w = b.w, h = b.h;
            if (flags & (1u << 8))
                x = int32_t(d[1]);
            if (flags & (1u << 9))
                y = int32_t(d[2]);
            if (flags & (1u << 10))
                w = int(d[3]);
            if (flags & (1u << 11))
                h = int(d[4]);
            constrain(b, w, h, false);
            geometry(b, x - left(b), y - top(b), w, h);
        }
        else if (e->type == atom("_NET_WM_STATE") && d[0] <= 2)
        {
            auto on = [&](bool old) { return d[0] == 1 || (d[0] == 2 && !old); };
            bool maxRequest = false, restackNeeded = false;
            auto apply = [&](xcb_atom_t a)
            {
                if (!a)
                    return;
                if (a == atom("_NET_WM_STATE_FULLSCREEN"))
                    fullscreen(b, on(b.full));
                else if (a == atom("_NET_WM_STATE_MAXIMIZED_VERT") ||
                         a == atom("_NET_WM_STATE_MAXIMIZED_HORZ"))
                    maxRequest = true;
                else if (a == atom("_NET_WM_STATE_ABOVE"))
                {
                    b.above = on(b.above);
                    if (b.above)
                        b.below = false;
                    restackNeeded = true;
                }
                else if (a == atom("_NET_WM_STATE_BELOW"))
                {
                    b.below = on(b.below);
                    if (b.below)
                        b.above = false;
                    restackNeeded = true;
                }
                else if (a == atom("_NET_WM_STATE_STICKY"))
                    setSticky(b, on(b.sticky));
                else if (a == atom("_NET_WM_STATE_SKIP_TASKBAR"))
                    b.clientSkipTaskbar = on(b.clientSkipTaskbar);
                else if (a == atom("_NET_WM_STATE_SKIP_PAGER"))
                    b.skipPager = on(b.skipPager);
                else if (a == atom("_NET_WM_STATE_DEMANDS_ATTENTION"))
                    b.attention = on(b.attention);
                else if (a == atom("_NET_WM_STATE_MODAL"))
                    b.modal = on(b.modal);
            };
            apply(d[1]);
            if (d[2] != d[1])
                apply(d[2]);
            if (maxRequest)
            {
                if (b.tile && !on(b.max))
                    restore(b);
                else
                    maximize(b, on(b.max));
            }
            state(b);
            if (restackNeeded)
                restack();
            update();
        }
        break;
    }
    case 0:
        break; // X11 requests can race client destruction; connection errors checked below.
    default:
        break;
    }
}
bool Engine::dispatch()
{
    if (!c)
        return false;
    std::vector<xcb_generic_event_t *> batch;
    while (auto e = xcb_poll_for_event(c))
        batch.push_back(e);
    // Motion compression: only the newest pointer position of a batch matters.
    size_t lastMotion = batch.size();
    for (size_t i = 0; i < batch.size(); ++i)
        if ((batch[i]->response_type & 0x7f) == XCB_MOTION_NOTIFY)
            lastMotion = i;
    for (size_t i = 0; i < batch.size(); ++i)
    {
        const bool motion = (batch[i]->response_type & 0x7f) == XCB_MOTION_NOTIFY;
        if (!motion || i == lastMotion)
            event(batch[i]);
        std::free(batch[i]);
    }
    if (overviewKeyPending)
    {
        auto map = REPLY(xcb_query_keymap_reply_t,
                         xcb_query_keymap_reply(c, xcb_query_keymap(c), nullptr));
        const auto code = overviewKeyPending;
        if (map && !(map->keys[code / 8] & (1u << (code % 8))))
            finishOverviewKey();
        else if (!map)
            overviewKeyPending = 0;
    }
    if (drag.win && !drag.grabbed)
    {
        // A client that started _NET_WM_MOVERESIZE may still hold its own grab briefly.
        ++drag.grabTries;
        if (!grabPointer() && drag.win && drag.grabTries > 40)
            endDrag(false);
    }
    xcb_flush(c);
    return !xcb_connection_has_error(c);
}
void Engine::publishAuraColor(uint32_t rgb)
{
    if (!owns || !c) return;
    set(root, "_LUVAREK_AURA_COLOR", XCB_ATOM_CARDINAL, {rgb & 0xffffffu});
    xcb_flush(c);
}
void Engine::shutdown()
{
    if (!c)
        return;
    if (owns && !xcb_connection_has_error(c))
    {
        if (switching)
            endSwitch(false);
        if (drag.win)
            endDrag(false);
        for (auto &w : outlineWins)
            if (w)
            {
                xcb_destroy_window(c, w);
                w = 0;
            }
        while (!clients.empty())
            release(clients.begin()->first, false, true);
        for (auto n : {"_NET_SUPPORTING_WM_CHECK", "_NET_SUPPORTED", "_NET_CLIENT_LIST",
                       "_NET_CLIENT_LIST_STACKING", "_NET_ACTIVE_WINDOW", "_NET_NUMBER_OF_DESKTOPS",
                       "_NET_CURRENT_DESKTOP", "_NET_DESKTOP_NAMES", "_NET_DESKTOP_GEOMETRY",
                       "_NET_DESKTOP_VIEWPORT", "_NET_WORKAREA", "_NET_SHOWING_DESKTOP", "_LUVAREK_AURA_COLOR"})
            xcb_delete_property(c, root, atom(n));
        if (check)
            xcb_destroy_window(c, check);
        xcb_flush(c);
        auto sync = REPLY(xcb_get_input_focus_reply_t,
                          xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
    }
    if (cursorContext)
    {
        xcb_cursor_context_free(cursorContext);
        cursorContext = nullptr;
    }
    cursors.clear();
    xcb_disconnect(c);
    c = nullptr;
    owns = false;
}
} // namespace luvarek
