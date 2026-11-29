// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.hpp"
#include "../core/i18n.hpp"
#include "catalog.hpp"
#include "clockpopup.hpp"
#include "core.hpp"
#include "panelsettings.hpp"
#include "panellaunchers.hpp"
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QPointer>
#include "statusnotifier.hpp"
#include "trayapplets.hpp"
#include <QAbstractButton>
#include <QApplication>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include "palettewatcher.hpp"
#include "clipboardapplet.hpp"
#include "mpris.hpp"
#include "overview.hpp"
#include "paneledit.hpp"
#include "taskpreview.hpp"
#include "thumbnails.hpp"
#include <QLocalServer>
#include <QLocalSocket>
#include <unistd.h>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QImage>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScreen>
#include <QSet>
#include <QSettings>
#include <QSizePolicy>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>
#include <QWidgetAction>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <memory>
#include <vector>
#include <xcb/xcb.h>
#define explicit explicit_
#include <xcb/xkb.h>
#undef explicit
namespace m = luvarek::menu;
namespace pl = luvarek::panelLaunchers;
namespace
{
template <class T> using Reply = std::unique_ptr<T, decltype(&std::free)>;
#define R(T, x) Reply<T>((x), &std::free)
class X11
{
    QHash<QString, xcb_atom_t> atoms;

  public:
    xcb_connection_t *c = nullptr;
    xcb_screen_t *s = nullptr;
    int screen = 0;
    X11()
    {
        c = xcb_connect(nullptr, &screen);
        if (!c || xcb_connection_has_error(c))
            return;
        auto it = xcb_setup_roots_iterator(xcb_get_setup(c));
        for (int i = 0; i < screen && it.rem; ++i)
            xcb_screen_next(&it);
        if (it.rem)
            s = it.data;
    }
    ~X11()
    {
        if (c)
            xcb_disconnect(c);
    }
    xcb_atom_t atom(const char *name)
    {
        auto k = QString::fromLatin1(name);
        if (atoms.contains(k))
            return atoms.value(k);
        auto a = R(xcb_intern_atom_reply_t,
                   xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, strlen(name), name), nullptr));
        return atoms[k] = a ? a->atom : 0;
    }
    std::vector<uint32_t> prop(xcb_window_t w, const char *n, unsigned length = 4096)
    {
        auto a = R(xcb_get_property_reply_t,
                   xcb_get_property_reply(
                       c, xcb_get_property(c, 0, w, atom(n), XCB_GET_PROPERTY_TYPE_ANY, 0, length),
                       nullptr));
        if (!a || a->format != 32)
            return {};
        auto p = static_cast<uint32_t *>(xcb_get_property_value(a.get()));
        return {p, p + xcb_get_property_value_length(a.get()) / 4};
    }
    uint32_t value(xcb_window_t w, const char *n, uint32_t d = 0)
    {
        auto a = prop(w, n);
        return a.empty() ? d : a[0];
    }
    QString text(xcb_window_t w, const char *n)
    {
        auto a = R(xcb_get_property_reply_t,
                   xcb_get_property_reply(
                       c, xcb_get_property(c, 0, w, atom(n), XCB_GET_PROPERTY_TYPE_ANY, 0, 1024),
                       nullptr));
        if (!a || a->format != 8)
            return {};
        return QString::fromUtf8(static_cast<const char *>(xcb_get_property_value(a.get())),
                                 xcb_get_property_value_length(a.get()));
    }
    void set(xcb_window_t w, const char *n, xcb_atom_t type, const std::vector<uint32_t> &v)
    {
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom(n), type, 32, v.size(), v.data());
        xcb_flush(c);
    }
    void message(xcb_window_t destination, xcb_window_t w, const char *n,
                 const std::vector<uint32_t> &d, uint32_t mask)
    {
        xcb_client_message_event_t e{};
        e.response_type = XCB_CLIENT_MESSAGE;
        e.window = w;
        e.format = 32;
        e.type = atom(n);
        for (size_t i = 0; i < d.size() && i < 5; ++i)
            e.data.data32[i] = d[i];
        xcb_send_event(c, 0, destination, mask, reinterpret_cast<char *>(&e));
        xcb_flush(c);
    }
    void wm(xcb_window_t w, const char *n, const std::vector<uint32_t> &d)
    {
        message(s->root, w, n, d,
                XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY);
    }
    QIcon windowIcon(xcb_window_t w)
    {
        auto a = prop(w, "_NET_WM_ICON", 262144);
        size_t best = 0;
        unsigned size = 0;
        for (size_t i = 0; i + 2 <= a.size();)
        {
            auto width = a[i], height = a[i + 1];
            uint64_t count = uint64_t(width) * height;
            if (!width || !height || count > a.size() - i - 2)
                break;
            if (width <= 256 && height <= 256 &&
                (!size || std::abs(int(width) - 32) < std::abs(int(size) - 32)))
            {
                best = i;
                size = width;
            }
            i += 2 + count;
        }
        if (size)
        {
            QImage im(reinterpret_cast<const uchar *>(a.data() + best + 2), a[best], a[best + 1],
                      QImage::Format_ARGB32);
            return QIcon(QPixmap::fromImage(im.copy()));
        }
        return {};
    }
};
// The owner and all XEmbed slots belong to the connection reading ClientMessage.
// Give each legacy client its own native slot, matching its visual/depth. A
// ParentRelative background across two different depths is invalid on X11.
class Tray : public QWidget
{
    struct Slot
    {
        xcb_window_t window = 0;
        xcb_visualid_t visual = 0;
        xcb_colormap_t colormap = 0;
        int depth = 0;
    };
    X11 &x;
    xcb_window_t host = 0;
    xcb_atom_t selection = 0;
    QList<xcb_window_t> icons;
    QHash<xcb_window_t, Slot> iconSlots;
    QSet<xcb_window_t> hidden;
    int extent = 24;
    static constexpr int spacing = 6, padding = 2;
    bool owner = false;

    int native(int value) const
    {
        return qRound(value * devicePixelRatioF());
    }
    uint32_t background(xcb_visualid_t visual, int depth) const
    {
        const auto color = palette().color(QPalette::Window);
        for (auto d = xcb_screen_allowed_depths_iterator(x.s); d.rem; xcb_depth_next(&d))
            for (auto v = xcb_depth_visuals_iterator(d.data); v.rem; xcb_visualtype_next(&v))
                if (v.data->visual_id == visual)
                {
                    auto channel = [](int n, uint32_t mask)
                    {
                        if (!mask)
                            return 0u;
                        unsigned shift = 0;
                        while (!(mask & (1u << shift)))
                            ++shift;
                        return (uint32_t((uint64_t(n) * (mask >> shift) + 127) / 255) << shift) &
                               mask;
                    };
                    const auto r = v.data->red_mask, g = v.data->green_mask, b = v.data->blue_mask;
                    if (!(r | g | b))
                        return x.s->black_pixel;
                    // A 32-bit visual needs an opaque panel-colored slot, not a
                    // black/transparent pixel that leaves stale icon edges.
                    return channel(color.red(), r) | channel(color.green(), g) |
                           channel(color.blue(), b) | (depth == 32 ? ~(r | g | b) : 0u);
                }
        return x.s->black_pixel;
    }
    Slot createSlot(xcb_window_t parent, xcb_visualid_t visual, int depth, int width, int height)
    {
        Slot slot;
        slot.visual = visual;
        slot.depth = depth;
        if (visual == x.s->root_visual)
            slot.colormap = x.s->default_colormap;
        else
        {
            slot.colormap = xcb_generate_id(x.c);
            auto error = R(xcb_generic_error_t,
                           xcb_request_check(
                               x.c, xcb_create_colormap_checked(x.c, XCB_COLORMAP_ALLOC_NONE,
                                                                slot.colormap, x.s->root, visual)));
            if (error)
                return {};
        }
        slot.window = xcb_generate_id(x.c);
        const uint32_t values[] = {background(visual, depth), 0, 1,
                                   XCB_EVENT_MASK_STRUCTURE_NOTIFY |
                                       XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY |
                                       XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT,
                                   slot.colormap};
        auto err = R(xcb_generic_error_t,
                     xcb_request_check(x.c, xcb_create_window_checked(
                                                x.c, depth, slot.window, parent, 0, 0, width,
                                                height, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, visual,
                                                XCB_CW_BACK_PIXEL | XCB_CW_BORDER_PIXEL |
                                                    XCB_CW_OVERRIDE_REDIRECT | XCB_CW_EVENT_MASK |
                                                    XCB_CW_COLORMAP,
                                                values)));
        if (err)
        {
            if (slot.colormap != x.s->default_colormap)
                xcb_free_colormap(x.c, slot.colormap);
            return {};
        }
        return slot;
    }
    void destroySlot(const Slot &slot)
    {
        if (slot.window)
            xcb_destroy_window(x.c, slot.window);
        if (slot.colormap && slot.colormap != x.s->default_colormap)
            xcb_free_colormap(x.c, slot.colormap);
    }
    void paintBackground(const Slot &slot)
    {
        if (!slot.window)
            return;
        uint32_t pixel = background(slot.visual, slot.depth);
        xcb_change_window_attributes(x.c, slot.window, XCB_CW_BACK_PIXEL, &pixel);
        xcb_clear_area(x.c, 0, slot.window, 0, 0, 0, 0);
    }
    void layoutIcons()
    {
        const int count = int(icons.size() - hidden.size());
        const int logicalWidth =
            count > 0 ? 2 * padding + count * extent + (count - 1) * spacing : 1;
        setFixedSize(logicalWidth, extent + 2 * padding);
        if (!host)
            return;
        uint32_t hostSize[] = {uint32_t(native(logicalWidth)),
                               uint32_t(native(extent + 2 * padding))};
        xcb_configure_window(x.c, host, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT,
                             hostSize);
        int n = 0;
        for (auto w : icons)
        {
            if (hidden.contains(w) || !iconSlots.contains(w))
                continue;
            const auto slot = iconSlots.value(w);
            const uint32_t size = uint32_t(native(extent));
            const uint32_t pos[] = {uint32_t(native(padding + n * (extent + spacing))),
                                    uint32_t(native(padding)), size, size};
            ++n;
            xcb_configure_window(x.c, slot.window,
                                 XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y |
                                     XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT,
                                 pos);
            const uint32_t geometry[] = {0, 0, size, size, 0};
            xcb_configure_window(x.c, w,
                                 XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y |
                                     XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT |
                                     XCB_CONFIG_WINDOW_BORDER_WIDTH,
                                 geometry);
        }
        xcb_flush(x.c);
    }
    void detach(xcb_window_t w, const Slot &slot)
    {
        auto tree =
            R(xcb_query_tree_reply_t, xcb_query_tree_reply(x.c, xcb_query_tree(x.c, w), nullptr));
        if (tree && tree->parent == slot.window)
        {
            xcb_unmap_window(x.c, w);
            xcb_reparent_window(x.c, w, x.s->root, 0, 0);
        }
        xcb_change_save_set(x.c, XCB_SET_MODE_DELETE, w);
    }
    void removeIcon(xcb_window_t w, bool detachClient)
    {
        if (!iconSlots.contains(w))
            return;
        const auto slot = iconSlots.take(w);
        if (detachClient)
            detach(w, slot);
        icons.removeAll(w);
        hidden.remove(w);
        destroySlot(slot);
        layoutIcons();
    }
    void mapped(xcb_window_t w)
    {
        if (!iconSlots.contains(w))
            return;
        const auto slot = iconSlots.value(w);
        auto info = x.prop(w, "_XEMBED_INFO");
        if (info.size() >= 2 && !(info[1] & 1))
        {
            hidden.insert(w);
            xcb_unmap_window(x.c, w);
            xcb_unmap_window(x.c, slot.window);
        }
        else
        {
            hidden.remove(w);
            layoutIcons();
            xcb_map_window(x.c, slot.window);
            xcb_map_window(x.c, w);
        }
        layoutIcons();
    }
    void dock(xcb_window_t w)
    {
        if (!w || w == host || iconSlots.contains(w))
            return;
        auto a =
            R(xcb_get_window_attributes_reply_t,
              xcb_get_window_attributes_reply(x.c, xcb_get_window_attributes(x.c, w), nullptr));
        auto g = R(xcb_get_geometry_reply_t,
                   xcb_get_geometry_reply(x.c, xcb_get_geometry(x.c, w), nullptr));
        if (!a || !g || a->_class == XCB_WINDOW_CLASS_INPUT_ONLY)
            return;
        auto slot = createSlot(host, a->visual, g->depth, native(extent), native(extent));
        if (!slot.window)
            return;
        uint32_t mask = XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_PROPERTY_CHANGE;
        xcb_change_window_attributes(x.c, w, XCB_CW_EVENT_MASK, &mask);
        auto save =
            R(xcb_generic_error_t,
              xcb_request_check(x.c, xcb_change_save_set_checked(x.c, XCB_SET_MODE_INSERT, w)));
        if (save)
        {
            destroySlot(slot);
            return;
        }
        auto err =
            R(xcb_generic_error_t,
              xcb_request_check(x.c, xcb_reparent_window_checked(x.c, w, slot.window, 0, 0)));
        if (err)
        {
            xcb_change_save_set(x.c, XCB_SET_MODE_DELETE, w);
            destroySlot(slot);
            return;
        }
        iconSlots.insert(w, slot);
        icons << w;
        // The XEmbed client receives its own slot as the embedder, never the
        // manager's selection window. Protocol version zero is supported.
        x.message(w, w, "_XEMBED", {XCB_CURRENT_TIME, 0, 0, slot.window, 0}, 0);
        mapped(w);
    }
    void configureClient(xcb_window_t w)
    {
        if (!iconSlots.contains(w))
            return;
        auto g = R(xcb_get_geometry_reply_t,
                   xcb_get_geometry_reply(x.c, xcb_get_geometry(x.c, w), nullptr));
        const int size = native(extent);
        if (g && (g->x || g->y || g->width != size || g->height != size || g->border_width))
        {
            const uint32_t values[] = {0, 0, uint32_t(size), uint32_t(size), 0};
            xcb_configure_window(x.c, w,
                                 XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y |
                                     XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT |
                                     XCB_CONFIG_WINDOW_BORDER_WIDTH,
                                 values);
        }
        else
        {
            // A refused client resize still gets a synthetic ConfigureNotify.
            xcb_configure_notify_event_t e{};
            e.response_type = XCB_CONFIGURE_NOTIFY;
            e.event = w;
            e.window = w;
            e.width = size;
            e.height = size;
            char bytes[32]{};
            std::memcpy(bytes, &e, sizeof(e));
            xcb_send_event(x.c, 0, w, XCB_EVENT_MASK_STRUCTURE_NOTIFY, bytes);
        }
    }

  public:
    Tray(X11 &connection, QWidget *parent = nullptr) : QWidget(parent), x(connection)
    {
        setAttribute(Qt::WA_NativeWindow);
        setAutoFillBackground(true);
        setFixedSize(1, extent + 2 * padding);
        auto container = xcb_window_t(winId());
        QGuiApplication::sync();
        // Advertise the normal root visual. Non-default/ARGB legacy clients
        // still work through their own matching-visual slots.
        auto h = createSlot(container, x.s->root_visual, x.s->root_depth, 1,
                            native(extent + 2 * padding));
        host = h.window;
        if (!host)
            return;
        xcb_map_window(x.c, host);
        xcb_flush(x.c);
    }
    void setExtent(int size)
    {
        extent = size;
        layoutIcons();
        paintBackground({host, x.s->root_visual, x.s->default_colormap, x.s->root_depth});
        for (const auto &slot : iconSlots)
            paintBackground(slot);
        xcb_flush(x.c);
    }
    bool start()
    {
        if (owner)
            return true;
        if (!host)
            return false;
        auto name = QByteArray("_NET_SYSTEM_TRAY_S") + QByteArray::number(x.screen);
        selection = x.atom(name.constData());
        auto existing =
            R(xcb_get_selection_owner_reply_t,
              xcb_get_selection_owner_reply(x.c, xcb_get_selection_owner(x.c, selection), nullptr));
        if (!existing || existing->owner != XCB_NONE)
            return false;
        x.set(host, "_NET_SYSTEM_TRAY_ORIENTATION", XCB_ATOM_CARDINAL, {0});
        x.set(host, "_NET_SYSTEM_TRAY_VISUAL", XCB_ATOM_VISUALID, {x.s->root_visual});
        xcb_set_selection_owner(x.c, host, selection, XCB_CURRENT_TIME);
        auto check =
            R(xcb_get_selection_owner_reply_t,
              xcb_get_selection_owner_reply(x.c, xcb_get_selection_owner(x.c, selection), nullptr));
        if (!check || check->owner != host)
            return false;
        owner = true;
        x.message(x.s->root, x.s->root, "MANAGER", {XCB_CURRENT_TIME, selection, host},
                  XCB_EVENT_MASK_STRUCTURE_NOTIFY);
        return true;
    }
    // Called by the panel manager for every event of the shared connection.
    void handle(xcb_generic_event_t *ev)
    {
        {
            auto kind = ev->response_type & 0x7f;
            if (kind == XCB_CLIENT_MESSAGE && owner)
            {
                auto *e = reinterpret_cast<xcb_client_message_event_t *>(ev);
                if (e->window == host && e->type == x.atom("_NET_SYSTEM_TRAY_OPCODE") &&
                    e->format == 32 && e->data.data32[1] == 0)
                    dock(e->data.data32[2]);
            }
            else if (kind == XCB_DESTROY_NOTIFY)
            {
                removeIcon(reinterpret_cast<xcb_destroy_notify_event_t *>(ev)->window, false);
            }
            else if (kind == XCB_REPARENT_NOTIFY)
            {
                auto *e = reinterpret_cast<xcb_reparent_notify_event_t *>(ev);
                if (iconSlots.contains(e->window) && e->parent != iconSlots.value(e->window).window)
                {
                    auto tree =
                        R(xcb_query_tree_reply_t,
                          xcb_query_tree_reply(x.c, xcb_query_tree(x.c, e->window), nullptr));
                    if (tree && tree->parent != iconSlots.value(e->window).window)
                    {
                        xcb_change_save_set(x.c, XCB_SET_MODE_DELETE, e->window);
                        removeIcon(e->window, false);
                    }
                }
            }
            else if (kind == XCB_SELECTION_CLEAR)
            {
                if (reinterpret_cast<xcb_selection_clear_event_t *>(ev)->selection == selection)
                {
                    owner = false;
                    const auto previous = icons;
                    for (auto w : previous)
                        removeIcon(w, true);
                }
            }
            else if (kind == XCB_PROPERTY_NOTIFY)
            {
                auto *e = reinterpret_cast<xcb_property_notify_event_t *>(ev);
                if (iconSlots.contains(e->window) && e->atom == x.atom("_XEMBED_INFO"))
                    mapped(e->window);
            }
            else if (kind == XCB_MAP_REQUEST)
            {
                auto w = reinterpret_cast<xcb_map_request_event_t *>(ev)->window;
                if (iconSlots.contains(w))
                    mapped(w);
            }
            else if (kind == XCB_CONFIGURE_REQUEST)
            {
                configureClient(reinterpret_cast<xcb_configure_request_event_t *>(ev)->window);
            }
        }
    }
    ~Tray() override
    {
        for (auto w : icons)
        {
            const auto slot = iconSlots.value(w);
            detach(w, slot);
            destroySlot(slot);
        }
        if (owner)
        {
            auto a = R(xcb_get_selection_owner_reply_t,
                       xcb_get_selection_owner_reply(x.c, xcb_get_selection_owner(x.c, selection),
                                                     nullptr));
            if (a && a->owner == host)
                xcb_set_selection_owner(x.c, XCB_NONE, selection, XCB_CURRENT_TIME);
        }
        if (host)
            xcb_destroy_window(x.c, host);
        xcb_flush(x.c);
    }
};
QString blendName(QColor a, QColor b, int percent)
{
    return QColor((a.red() * (100 - percent) + b.red() * percent) / 100,
                  (a.green() * (100 - percent) + b.green() * percent) / 100,
                  (a.blue() * (100 - percent) + b.blue() * percent) / 100)
        .name();
}
// A panel is a continuous surface, not a collection of application dialog buttons.
QIcon launcherIcon(const QString &name, const QPalette &palette)
{
    auto themed = m::findIcon(name);
    if (themed.isNull() && name == "system-software-install")
        for (const auto &alternate :
             {"system-package-manager", "package-manager", "applications-system"})
        {
            themed = m::findIcon(QString::fromLatin1(alternate));
            if (!themed.isNull())
                break;
        }
    if (!themed.isNull())
        return themed;
    QPixmap pix(44, 44);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    QPen pen(palette.color(QPalette::WindowText), 1.55, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    if (name == "system-file-manager")
    {
        QPainterPath path;
        path.moveTo(2, 6);
        path.lineTo(8, 6);
        path.lineTo(10, 8);
        path.lineTo(20, 8);
        path.lineTo(20, 18);
        path.lineTo(2, 18);
        path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(2, 10), QPointF(20, 10));
    }
    else if (name == "system-software-install")
    {
        p.drawRoundedRect(QRectF(3, 6, 16, 14), 2, 2);
        p.drawLine(QPointF(7, 6), QPointF(7, 3));
        p.drawLine(QPointF(15, 6), QPointF(15, 3));
        p.drawLine(QPointF(7, 3), QPointF(15, 3));
    }
    else if (name == "web-browser")
    {
        p.drawEllipse(QRectF(2.5, 2.5, 17, 17));
        p.drawEllipse(QRectF(7, 2.5, 8, 17));
        p.drawLine(QPointF(3, 11), QPointF(19, 11));
    }
    else if (name == "utilities-terminal")
    {
        p.drawRoundedRect(QRectF(2, 4, 18, 14), 2, 2);
        p.drawLine(QPointF(5, 8), QPointF(9, 11));
        p.drawLine(QPointF(9, 11), QPointF(5, 14));
        p.drawLine(QPointF(12, 14), QPointF(17, 14));
    }
    else
    {
        p.drawRoundedRect(QRectF(3, 3, 16, 16), 2, 2);
        p.drawLine(QPointF(3, 7), QPointF(19, 7));
        p.drawLine(QPointF(6, 5), QPointF(7, 5));
    }
    p.end();
    pix.setDevicePixelRatio(2);
    return QIcon(pix);
}
QString panelStyle(const QPalette &pal)
{
    const auto bg = pal.color(QPalette::Window);
    const auto fg = pal.color(QPalette::WindowText);
    const auto accent = pal.color(QPalette::Highlight);
    const QColor amber(0xe0, 0x9a, 0x2e);
    return QStringLiteral(
               "QToolButton[panelControl=\"true\"], QPushButton[panelControl=\"true\"] {"
               " background: transparent; border: 0; border-bottom: 2px solid transparent; "
               "border-radius: 0; color: %1; padding: 2px 6px; margin: 0; }"
               "QToolButton[panelControl=\"true\"]:hover, QPushButton[panelControl=\"true\"]:hover "
               "{ background: %2; }"
               "QToolButton[panelControl=\"true\"]:pressed, "
               "QPushButton[panelControl=\"true\"]:pressed { background: %3; }"
               "QToolButton[panelControl=\"true\"]:checked, "
               "QPushButton[panelControl=\"true\"]:checked { background: %4; border-bottom: 2px "
               "solid %5; }"
               "QToolButton[panelControl=\"true\"][attention=\"true\"] { background: %6; "
               "border-bottom: 2px solid %7; }"
               "QToolButton[panelControl=\"true\"][panelRole=\"launcher\"] { padding: 0 2px; }"
               "QToolButton[panelControl=\"true\"][panelRole=\"tray\"] { padding: 0; border: 0; "
               "margin: 0; }")
        .arg(fg.name(), blendName(bg, fg, 9), blendName(bg, accent, 27), blendName(bg, accent, 16),
             accent.name(), blendName(bg, amber, 30), amber.name());
}

// ---------------------------------------------------------------------------
// Desktop entries: icons, names and commands for running windows.
// ---------------------------------------------------------------------------
QString iconKey(QString value)
{
    value = value.trimmed().toCaseFolded();
    if (value.endsWith(".desktop"))
        value.chop(8);
    return value;
}
QString commandBase(const QString &command)
{
    const auto args = luvarek::commandLine(command);
    return args.isEmpty() ? QString() : iconKey(QFileInfo(args.first()).fileName());
}
class AppIndex
{
  public:
    struct Entry
    {
        QString icon, name, exec, id;
    };
    const Entry *find(const QStringList &keys)
    {
        load();
        for (const auto &k : keys)
            if (auto it = entries.constFind(iconKey(k)); it != entries.constEnd())
                return &it.value();
        return nullptr;
    }

  private:
    QHash<QString, Entry> entries;
    QElapsedTimer age;
    void load()
    {
        if (age.isValid() && age.elapsed() < 60000)
            return;
        age.start();
        entries.clear();
        auto add = [this](const QString &key, const Entry &e)
        {
            const auto k = iconKey(key);
            if (!k.isEmpty() && !entries.contains(k))
                entries.insert(k, e);
        };
        for (const auto &a : m::scan(true))
        {
            QSettings d(a.path, QSettings::IniFormat);
            d.beginGroup("Desktop Entry");
            Entry e{a.icon, a.name, a.exec, a.id};
            add(d.value("StartupWMClass").toString(), e);
            add(a.id, e);
            add(a.name, e);
            const auto id = iconKey(a.id);
            if (id.contains('.'))
                add(id.section('.', -1), e);
            add(commandBase(a.exec), e);
        }
    }
};

// ---------------------------------------------------------------------------
// Window model, updated from PropertyNotify events (no polling).
// ---------------------------------------------------------------------------
struct WinInfo
{
    xcb_window_t id = 0;
    QString title, instance, cls, gtkId, exe;
    uint32_t desktop = 0;
        bool sticky = false, hidden = false, skip = false, attention = false, above = false,
         maximized = false, fullscreen = false;
    uint32_t pid = 0; // dev30: to find its media player
    QPoint center{-1, -1};
    bool geometryDirty = true, iconDirty = true;
    QIcon icon;
    QStringList keys() const
    {
        QStringList k;
        for (const auto &v : {gtkId, cls, instance, exe})
            if (!v.isEmpty())
                k << v;
        return k;
    }
    QString group() const
    {
        if (!cls.isEmpty())
            return iconKey(cls);
        if (!instance.isEmpty())
            return iconKey(instance);
        if (!exe.isEmpty())
            return iconKey(exe);
        return "window:" + QString::number(id);
    }
};
class WindowModel
{
  public:
    explicit WindowModel(X11 &connection) : x(connection)
    {
        debounce.setSingleShot(true);
        debounce.setInterval(15);
        QObject::connect(&debounce, &QTimer::timeout, [this] { notify(); });
    }
    X11 &x;
    QHash<xcb_window_t, WinInfo> windows;
    QList<xcb_window_t> order;
    xcb_window_t active = 0;
    uint32_t current = 0, count = 1;
    std::vector<std::function<void()>> listeners;
    void start()
    {
        uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
        xcb_change_window_attributes(x.c, x.s->root, XCB_CW_EVENT_MASK, &mask);
        resync();
    }
    // Full re-read; also used as a slow safety net.
    void resync()
    {
        readRoot();
        readClientList(true);
        schedule();
    }
    void handle(xcb_generic_event_t *ev)
    {
        const auto kind = ev->response_type & 0x7f;
        if (kind == XCB_PROPERTY_NOTIFY)
        {
            auto *e = reinterpret_cast<xcb_property_notify_event_t *>(ev);
            if (e->window == x.s->root)
            {
                if (e->atom == x.atom("_NET_CLIENT_LIST"))
                    readClientList(false);
                else if (e->atom == x.atom("_NET_ACTIVE_WINDOW") ||
                         e->atom == x.atom("_NET_CURRENT_DESKTOP") ||
                         e->atom == x.atom("_NET_NUMBER_OF_DESKTOPS"))
                    readRoot();
                else
                    return;
                schedule();
                return;
            }
            auto it = windows.find(e->window);
            if (it == windows.end())
                return;
            auto &w = it.value();
            if (e->atom == x.atom("_NET_WM_NAME") || e->atom == XCB_ATOM_WM_NAME)
                readTitle(w);
            else if (e->atom == x.atom("_NET_WM_STATE"))
                readState(w);
            else if (e->atom == x.atom("_NET_WM_DESKTOP"))
                readDesktop(w);
            else if (e->atom == x.atom("_NET_WM_ICON"))
                w.iconDirty = true;
            else if (e->atom == XCB_ATOM_WM_CLASS)
            {
                readClass(w);
                w.iconDirty = true;
            }
            else if (e->atom == XCB_ATOM_WM_HINTS)
                readState(w);
            else
                return;
            schedule();
        }
        else if (kind == XCB_CONFIGURE_NOTIFY)
        {
            auto *e = reinterpret_cast<xcb_configure_notify_event_t *>(ev);
            if (auto it = windows.find(e->window); it != windows.end())
            {
                it->geometryDirty = true;
                schedule();
            }
        }
    }
    QPoint center(WinInfo &w)
    {
        if (!w.geometryDirty)
            return w.center;
        w.geometryDirty = false;
        auto g = R(xcb_get_geometry_reply_t,
                   xcb_get_geometry_reply(x.c, xcb_get_geometry(x.c, w.id), nullptr));
        auto t = R(xcb_translate_coordinates_reply_t,
                   xcb_translate_coordinates_reply(
                       x.c, xcb_translate_coordinates(x.c, w.id, x.s->root, 0, 0), nullptr));
        w.center =
            g && t ? QPoint(t->dst_x + g->width / 2, t->dst_y + g->height / 2) : QPoint(-1, -1);
        return w.center;
    }

  private:
    QTimer debounce;
    void schedule()
    {
        if (!debounce.isActive())
            debounce.start();
    }
    void notify()
    {
        for (auto &f : listeners)
            f();
    }
    void readRoot()
    {
        const auto root = x.s->root;
        count = std::clamp(x.value(root, "_NET_NUMBER_OF_DESKTOPS", 2), 1u, 32u);
        current = std::min(x.value(root, "_NET_CURRENT_DESKTOP"), count - 1);
        active = x.value(root, "_NET_ACTIVE_WINDOW");
    }
    void readClientList(bool refreshAll)
    {
        const auto list = x.prop(x.s->root, "_NET_CLIENT_LIST");
        QSet<xcb_window_t> seen;
        order.clear();
        for (auto id : list)
        {
            seen.insert(id);
            const bool known = windows.contains(id);
            if (!known)
            {
                // Listen first, then read, so no change can slip in between.
                uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
                xcb_change_window_attributes(x.c, id, XCB_CW_EVENT_MASK, &mask);
            }
            if (!known || refreshAll)
            {
                WinInfo w = known ? windows.value(id) : WinInfo{};
                w.id = id;
                if (!readType(w))
                {
                    windows.remove(id);
                    continue;
                }
                readTitle(w);
                readClass(w);
                readDesktop(w);
                readState(w);
                if (!known)
                {
                                        const auto pid = x.value(id, "_NET_WM_PID");
                    w.pid = pid;
                    if (pid)
                        w.exe =
                            QFileInfo(
                                QFileInfo("/proc/" + QString::number(pid) + "/exe").symLinkTarget())
                                .fileName();
                }
                w.geometryDirty = true;
                windows.insert(id, w);
            }
            if (windows.contains(id))
                order << id;
        }
        for (auto it = windows.begin(); it != windows.end();)
            it = seen.contains(it.key()) ? std::next(it) : windows.erase(it);
        xcb_flush(x.c);
    }
    bool readType(WinInfo &w)
    {
        const auto types = x.prop(w.id, "_NET_WM_WINDOW_TYPE");
        for (auto t : types)
            if (t == x.atom("_NET_WM_WINDOW_TYPE_DOCK") ||
                t == x.atom("_NET_WM_WINDOW_TYPE_DESKTOP"))
                return false;
        return true;
    }
    void readTitle(WinInfo &w)
    {
        w.title = x.text(w.id, "_NET_WM_NAME");
        if (w.title.isEmpty())
            w.title = x.text(w.id, "WM_NAME");
    }
    void readClass(WinInfo &w)
    {
        const auto parts = x.text(w.id, "WM_CLASS").split(QChar(u'\0'), Qt::SkipEmptyParts);
        w.instance = parts.value(0);
        w.cls = parts.value(1);
        w.gtkId = x.text(w.id, "_GTK_APPLICATION_ID");
    }
    void readDesktop(WinInfo &w)
    {
        const auto d = x.value(w.id, "_NET_WM_DESKTOP", current);
        w.sticky = d == 0xffffffffu;
        w.desktop = w.sticky ? current : d;
    }
    void readState(WinInfo &w)
    {
        const auto st = x.prop(w.id, "_NET_WM_STATE");
        auto has = [&](const char *n)
        { return std::find(st.begin(), st.end(), x.atom(n)) != st.end(); };
        w.hidden = has("_NET_WM_STATE_HIDDEN");
        w.skip = has("_NET_WM_STATE_SKIP_TASKBAR");
        w.above = has("_NET_WM_STATE_ABOVE");
                w.maximized = has("_NET_WM_STATE_MAXIMIZED_VERT") && has("_NET_WM_STATE_MAXIMIZED_HORZ");
        w.fullscreen = has("_NET_WM_STATE_FULLSCREEN");
        const auto hints = x.prop(w.id, "WM_HINTS");
        w.attention =
            has("_NET_WM_STATE_DEMANDS_ATTENTION") || (!hints.empty() && (hints[0] & 256));
        if (has("_NET_WM_STATE_STICKY"))
            w.sticky = true;
    }
};

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------
// Task group or launcher: draws a window-count badge and a running indicator.
class TaskButton final : public QToolButton
{
  public:
    int windowCount = 0;
    bool running = false;
        std::function<void(QMouseEvent *)> middle;
    std::function<void(int)> wheel;
    std::function<void()> dragLauncher;
    QPoint dragOrigin;
    bool draggingLauncher = false;
    // dev30: the window preview opens after a rest on the button and replaces the tooltip.
    std::function<void()> hoverEnter, hoverLeave;
    std::function<bool()> suppressTip;
    using QToolButton::QToolButton;

  protected:
    void enterEvent(QEnterEvent *e) override
    {
        QToolButton::enterEvent(e);
        if (hoverEnter)
            hoverEnter();
    }
    void leaveEvent(QEvent *e) override
    {
        QToolButton::leaveEvent(e);
        if (hoverLeave)
            hoverLeave();
    }
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::ToolTip && suppressTip && suppressTip())
            return true;
        return QToolButton::event(e);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        draggingLauncher = false;
        if (dragLauncher && e->button() == Qt::LeftButton) dragOrigin=e->position().toPoint();
        QToolButton::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (dragLauncher && !draggingLauncher && (e->buttons() & Qt::LeftButton) &&
            (e->position().toPoint()-dragOrigin).manhattanLength() >= QApplication::startDragDistance())
        {
            draggingLauncher=true;setDown(false);
            const auto action=dragLauncher;action();return;
        }
        QToolButton::mouseMoveEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (draggingLauncher && e->button()==Qt::LeftButton){draggingLauncher=false;setDown(false);e->accept();return;}
        if (e->button() == Qt::MiddleButton && middle && rect().contains(e->pos()))
        {
            middle(e);
            return;
        }
        QToolButton::mouseReleaseEvent(e);
    }
    void wheelEvent(QWheelEvent *e) override
    {
        if (wheel && e->angleDelta().y())
        {
            wheel(e->angleDelta().y() > 0 ? -1 : 1);
            e->accept();
            return;
        }
        QToolButton::wheelEvent(e);
    }
    void paintEvent(QPaintEvent *e) override
    {
        QToolButton::paintEvent(e);
        if (windowCount < 2 && !running)
            return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto accent = palette().color(QPalette::Highlight);
        const int icon = iconSize().width();
        const int left = toolButtonStyle() == Qt::ToolButtonIconOnly ? (width() - icon) / 2 : 6;
        const int top = (height() - icon) / 2;
        if (windowCount >= 2)
        {
            QFont f = font();
            f.setPixelSize(std::max(8, icon / 3));
            f.setBold(true);
            p.setFont(f);
            const QString label = windowCount > 9 ? "9+" : QString::number(windowCount);
            const int h = f.pixelSize() + 4,
                      w = std::max(h, QFontMetrics(f).horizontalAdvance(label) + 6);
            const QRectF badge(left + icon - w + 3, top - 2, w, h);
            p.setPen(Qt::NoPen);
            p.setBrush(accent);
            p.drawRoundedRect(badge, h / 2.0, h / 2.0);
            p.setPen(palette().color(QPalette::HighlightedText));
            p.drawText(badge, Qt::AlignCenter, label);
        }
        if (running)
        {
            p.setPen(Qt::NoPen);
            p.setBrush(accent);
            const double r = 2.5;
            p.drawEllipse(QPointF(left + icon / 2.0, height() - 4.0), r, r);
        }
    }
};
// Time with the date below when the panel is tall enough, as in Plasma.
class ClockButton final : public QPushButton
{
  public:
    bool showDate = true;
    void refresh()
    {
        const auto now = QDateTime::currentDateTime();
        const auto locale = QLocale::system();
        time = locale.toString(now.time(), format.isEmpty() ? QStringLiteral("HH:mm") : format);
        date = locale.toString(now.date(), QStringLiteral("ddd d MMM"));
        setToolTip(locale.toString(now.date(), QLocale::LongFormat));
        const QFontMetrics fm(font());
        QFont small = font();
        small.setPointSizeF(std::max(6.0, font().pointSizeF() * 0.85));
        const QFontMetrics sm(small);
        const int w = twoLines() ? std::max(fm.horizontalAdvance(time), sm.horizontalAdvance(date))
                                 : fm.horizontalAdvance(oneLine());
        setMinimumWidth(w + 18);
        update();
    }
    QString format;

  protected:
    void paintEvent(QPaintEvent *e) override
    {
        QPushButton::paintEvent(e);
        QPainter p(this);
        p.setPen(palette().color(QPalette::WindowText));
        if (!twoLines())
        {
            p.drawText(rect(), Qt::AlignCenter, oneLine());
            return;
        }
        QFont big = font();
        big.setBold(true);
        QFont small = font();
        small.setPointSizeF(std::max(6.0, font().pointSizeF() * 0.85));
        const int h1 = QFontMetrics(big).height(), h2 = QFontMetrics(small).height();
        const int y = (height() - h1 - h2) / 2;
        p.setFont(big);
        p.drawText(QRect(0, y, width(), h1), Qt::AlignCenter, time);
        p.setFont(small);
        p.drawText(QRect(0, y + h1, width(), h2), Qt::AlignCenter, date);
    }

  private:
    QString time, date;
    bool twoLines() const
    {
        return showDate && height() >= 36;
    }
    QString oneLine() const
    {
        return showDate ? time + "  " + date : time;
    }
};
class WorkspaceArea final : public QWidget
{
  public:
    std::function<void()> activate;
    explicit WorkspaceArea(QWidget *parent = nullptr) : QWidget(parent)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setAttribute(Qt::WA_StyledBackground);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && activate)
        {
            activate();
            e->accept();
        }
        else
            QWidget::mousePressEvent(e);
    }
};

class PanelManager;
// ---------------------------------------------------------------------------
// One panel per screen. Only the primary one hosts the system trays.
// ---------------------------------------------------------------------------
class Panel : public QWidget
{
  public:
    luvarek::KeyboardApplet *keyboard = nullptr; // set up by PanelManager::pushKeyboard
    Panel(PanelManager &manager, QScreen *screen, bool primary, int index);
    ~Panel() override;
    void applyConfig();
    void refresh();
        void startTrays();
    void openClipboard() // dev29: Super+V
    {
        if (clipboard && clipboard->isVisibleTo(trayBox))
            clipboard->openPopup();
    }
    void forgetClipboard() // dev36: Config → Clear saved history
    {
        if (clipboard)
            clipboard->forget();
    }
        void restyle(); // dev27-fix2: the theme changed while running
    void mediaChanged(); // dev30: a player started, stopped or changed track
    void closePreview()
    {
        hoverTimer.stop();
        if (preview)
            preview->hide();
    }
    Tray *tray = nullptr;
    QScreen *screenRef;
    const bool primary;
    const int index;

  protected:
    void contextMenuEvent(QContextMenuEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;

  private:
    PanelManager &mgr;
    X11 &x;
    QHBoxLayout *bar, *tasks, *launcherLayout;
    QToolButton *menuButton;
    luvarek::BatteryApplet *battery = nullptr;
        luvarek::VolumeApplet *volume = nullptr;
    luvarek::ClipboardApplet *clipboard = nullptr; // dev29
    ClockButton *clock;
    luvarek::ClockPopup *clockPopup = nullptr;
    StatusTray *statusTray = nullptr;
        QWidget *launcherBox = nullptr, *taskBox = nullptr, *trayBox = nullptr;
    // Panel pieces arranged by Config.
    luvarek::CpuMonitor *cpu = nullptr;
    QList<QWidget *> spacers, separators;
    QWidget *pieceWidget(const QString &id, int occurrence);
    void arrangePieces();
    QList<WorkspaceArea *> desktopAreas;
    QList<QHBoxLayout *> desktopLayouts;
    QHash<QString, TaskButton *> groupButtons; // "desktop|group"
    QList<TaskButton *> launchers;
    TaskButton *emptyLauncher=nullptr;
    QList<QString> launcherBases;
    bool top = false;
    int height = 38;
    int shownDesktop = -1;
    QTimer clockTimer;
    void flat(QAbstractButton *b, const char *role);
    void taskPresentation(QToolButton *b);
    void position();
    void reserve();
    void openMenu();
    void rebuildLaunchers();
    int launcherInsertion(const QPoint &pos) const;
    void editLauncher(std::optional<luvarek::PanelLauncher> original={}, luvarek::PanelLauncher initial={}, int at=-1);
    void moveLauncher(const luvarek::PanelLauncher &a,int at,bool relative=false);
    void beginLauncherDrag(const luvarek::PanelLauncher &a,TaskButton *b);
    void rebuildWorkspaces(int count);
    void styleWorkspaces();
    void scheduleClock();
    bool onThisScreen(WinInfo &w);
    int regionDesktop(int region) const;
    void resizeEvent(QResizeEvent *e) override
    {
        QWidget::resizeEvent(e);
        QTimer::singleShot(0, this, [this] { refresh(); });
    }
        QList<xcb_window_t> windowsFor(const QString &group, int desktop, bool anyDesktop);
    // dev30: the window preview of a task button.
    luvarek::TaskPreview *preview = nullptr;
    TaskButton *previewButton = nullptr;
    std::function<QList<xcb_window_t>()> previewSource;
    QTimer hoverTimer, previewRefresh;
    int previewRounds = 0;
    void hoverTask(TaskButton *b, std::function<QList<xcb_window_t>()> source);
    void leaveTask();
    void openPreview();
    void refreshPreview();
    QList<luvarek::PreviewItem> previewItems(const QList<xcb_window_t> &list);
    std::optional<luvarek::MediaPlayer> playerFor(const QList<xcb_window_t> &list);
    void groupClicked(const QList<xcb_window_t> &list, QWidget *anchor);
    void groupMenu(const QList<xcb_window_t> &list, int launcher, const QPoint &at);
};

class PanelManager
{
  public:
        explicit PanelManager(X11 &connection) : x(connection), model(connection)
    {
        cfg = luvarek::PanelSettings::read();
        lastIconTheme = QIcon::themeName();
        // dev30: window pictures and media players for the task previews.
        thumbs = std::make_unique<luvarek::Thumbnails>(x.c, x.s ? x.s->root : 0);
        players = new luvarek::MprisPlayers(QDBusConnection::sessionBus(), qApp);
        QObject::connect(players, &luvarek::MprisPlayers::changed, qApp,
                         [this]
                         {
                             for (auto &p : panels)
                                 p->mediaChanged();
                         });
        // Every few seconds a picture of the active window, so a window minimized later
        // still has one; redirections unused for 30 s are undone.
        QObject::connect(&thumbTimer, &QTimer::timeout, qApp,
                         [this]
                         {
                             if (!cfg.previews || !thumbs->available())
                                 return;
                             if (auto it = model.windows.find(model.active);
                                 it != model.windows.end() && !it->hidden && !it->fullscreen)
                                 thumbs->snapshot(model.active, luvarek::TaskPreview::Thumb);
                             thumbs->expire(30000);
                         });
        thumbTimer.start(5000);
                model.listeners.push_back(
            [this]
            {
                QSet<xcb_window_t> alive;
                for (auto it = model.windows.cbegin(); it != model.windows.cend(); ++it)
                    alive.insert(it.key());
                thumbs->retain(alive);
                if (overview && overview->isOpen())
                    overview->refresh();
            });
        setupOverview();
        notifier = new QSocketNotifier(xcb_get_file_descriptor(x.c), QSocketNotifier::Read);
        QObject::connect(notifier, &QSocketNotifier::activated, [this] { dispatch(); });
        // XCB replies can queue events that never wake the socket notifier.
        QObject::connect(&drain, &QTimer::timeout, [this] { dispatch(); });
        drain.start(250);
        QObject::connect(&safety, &QTimer::timeout, [this] { model.resync(); });
        safety.start(60000);
        model.listeners.push_back([this] { refreshAll(); });
        // dev27-fix2: a theme applied from Config reaches the running panel.
        new luvarek::PaletteWatcher(
            [this]
            {
                for (auto &p : panels)
                    p->restyle();
            });
        trace = qEnvironmentVariableIsSet("LUVAREK_PANEL_TRACE");
        auto *app = qApp;
        QObject::connect(app, &QGuiApplication::screenAdded, [this](QScreen *) { syncScreens(); });
        QObject::connect(app, &QGuiApplication::screenRemoved,
                         [this](QScreen *) { syncScreens(); });
        QObject::connect(app, &QGuiApplication::primaryScreenChanged,
                         [this](QScreen *) { syncScreens(); });
        QDir().mkpath(luvarek::configDir());
        configWatch.addPath(luvarek::configDir());
        auto reload = [this]
        {
            QTimer::singleShot(100,
                               [this]
                               {
                                   const auto path = luvarek::configDir() + "/panel.conf";
                                   if (QFileInfo::exists(path) &&
                                       !configWatch.files().contains(path))
                                       configWatch.addPath(path);
                                   const auto desktop = luvarek::configDir() + "/desktop.conf";
                                   if (QFileInfo::exists(desktop) && !configWatch.files().contains(desktop))
                                       configWatch.addPath(desktop);
                                   luvarek::applyUserAppearance();
                                   const bool iconsChanged = lastIconTheme != QIcon::themeName();
                                   if (iconsChanged) {
                                       lastIconTheme = QIcon::themeName();
                                       for (auto it = model.windows.begin(); it != model.windows.end(); ++it)
                                           it->iconDirty = true;
                                   }
                                   const auto next = luvarek::PanelSettings::read();
                                   if (next == cfg) {
                                       if (iconsChanged) {
                                           for (auto &p : panels) p->restyle();
                                           refreshAll();
                                       }
                                       return;
                                   }
                                   const bool screensChanged = next.allScreens != cfg.allScreens;
                                                                      const bool keysChanged = next.mediaKeys != cfg.mediaKeys;
                                   cfg = next;
                                   applyCorner();
                                   if (keysChanged)
                                       cfg.mediaKeys ? grabMediaKeys() : ungrabMediaKeys();
                                   if (screensChanged)
                                       syncScreens();
                                   for (auto &p : panels)
                                       p->applyConfig();
                                   refreshAll();
                               });
        };
        QObject::connect(&configWatch, &QFileSystemWatcher::directoryChanged, reload);
        QObject::connect(&configWatch, &QFileSystemWatcher::fileChanged, reload);
        for (const auto &file : {QStringLiteral("/panel.conf"), QStringLiteral("/desktop.conf")})
            if (QFileInfo::exists(luvarek::configDir() + file))
                configWatch.addPath(luvarek::configDir() + file);
    }
        ~PanelManager()
    {
        notifier->setEnabled(false);
        panels.clear();
        thumbs.reset(); // undoes its redirections while the connection is still open
        delete notifier;
    }
        std::unique_ptr<luvarek::Thumbnails> thumbs;
    luvarek::MprisPlayers *players = nullptr;
    QTimer thumbTimer;
    // dev30: the overview and the top-left corner that opens it.
    luvarek::Overview *overview = nullptr;
    QTimer cornerTimer;
    int cornerTicks = 0;
    bool cornerArmed = true;
    void toggleOverview()
    {
        for (auto &p : panels)
            p->closePreview();
        overview->toggle();
        if (trace && overview->isOpen())
        {
            std::cout << "LUVAREK_OVERVIEW open " << overview->shown().size() << std::endl;
            QTimer::singleShot(100, qApp, [this] { traceOverview(); });
        }
    }
    void traceOverview()
    {
        if (!overview->isOpen())
            return;
        for (auto id : overview->shown())
        {
            const QRect r = overview->cardRect(id);
            std::cout << "LUVAREK_OVERVIEW card " << id << " " << r.center().x() << ","
                      << r.center().y() << std::endl;
        }
        for (int d = 0; d < int(model.count); ++d)
        {
            const QRect r = overview->desktopRect(d);
            if (r.isValid())
                std::cout << "LUVAREK_OVERVIEW desktop " << d << " " << r.center().x() << ","
                          << r.center().y() << std::endl;
        }
    }
    QRect clientGeometry(xcb_window_t w)
    {
        auto g = R(xcb_get_geometry_reply_t,
                   xcb_get_geometry_reply(x.c, xcb_get_geometry(x.c, w), nullptr));
        auto t = R(xcb_translate_coordinates_reply_t,
                   xcb_translate_coordinates_reply(
                       x.c, xcb_translate_coordinates(x.c, w, x.s->root, 0, 0), nullptr));
        return g && t ? QRect(t->dst_x, t->dst_y, g->width, g->height) : QRect();
    }
    void setupOverview()
    {
        overview = new luvarek::Overview(qApp);
        overview->state = [this]
        {
            luvarek::OverviewState st;
            st.desktops = int(model.count);
            st.current = int(model.current);
            for (auto id : model.order)
            {
                auto it = model.windows.find(id);
                if (it == model.windows.end() || it->skip)
                    continue;
                luvarek::OverviewWindow w;
                w.id = id;
                w.app = groupTitle(*it);
                w.title = it->title.isEmpty() ? w.app : it->title;
                w.icon = iconFor(*it, qApp->palette(), qApp->style());
                w.geometry = clientGeometry(id);
                w.desktop = int(it->desktop);
                w.sticky = it->sticky;
                w.minimized = it->hidden;
                w.active = id == model.active;
                st.windows << w;
            }
            return st;
        };
        overview->picture = [this](xcb_window_t id, QSize size)
        {
            QImage img = thumbs->grab(id, size);
            return img.isNull() ? thumbs->cached(id) : img;
        };
        overview->prepare = [this](xcb_window_t id) { thumbs->prepare(id); };
        overview->activate = [this](xcb_window_t id)
        { x.wm(id, "_NET_ACTIVE_WINDOW", {2, XCB_CURRENT_TIME, 0}); };
        overview->closeWindow = [this](xcb_window_t id)
        { x.wm(id, "_NET_CLOSE_WINDOW", {XCB_CURRENT_TIME, 2}); };
        overview->moveToDesktop = [this](xcb_window_t id, int d)
        {
            x.wm(id, "_NET_WM_DESKTOP", {uint32_t(d), 2});
            if (trace)
                std::cout << "LUVAREK_OVERVIEW moved " << id << " " << d << std::endl;
        };
        overview->switchDesktop = [this](int d)
        { x.wm(x.s->root, "_NET_CURRENT_DESKTOP", {uint32_t(d), XCB_CURRENT_TIME}); };
        overview->runText = [](const QString &text)
        { QProcess::startDetached(luvarek::sibling("luvarek-run"), {"--text", text}); };
        overview->keyboardFree = [this]
        {
            auto g = R(xcb_grab_keyboard_reply_t,
                       xcb_grab_keyboard_reply(x.c,
                                               xcb_grab_keyboard(x.c, 0, x.s->root, XCB_CURRENT_TIME,
                                                                 XCB_GRAB_MODE_ASYNC,
                                                                 XCB_GRAB_MODE_ASYNC),
                                               nullptr));
            const bool ok = g && g->status == XCB_GRAB_STATUS_SUCCESS;
            if (ok)
                xcb_ungrab_keyboard(x.c, XCB_CURRENT_TIME);
            xcb_flush(x.c);
            return ok;
        };
        overview->backdrop = [this](const QRect &r) -> QImage
        {
            if (x.s->root_depth != 24 && x.s->root_depth != 32)
                return {};
            auto img = R(xcb_get_image_reply_t,
                         xcb_get_image_reply(x.c,
                                             xcb_get_image(x.c, XCB_IMAGE_FORMAT_Z_PIXMAP,
                                                           x.s->root, int16_t(r.x()), int16_t(r.y()),
                                                           uint16_t(r.width()), uint16_t(r.height()),
                                                           ~0u),
                                             nullptr));
            if (!img || r.height() <= 0)
                return {};
            const int stride = xcb_get_image_data_length(img.get()) / r.height();
            if (stride < r.width() * 4)
                return {};
            return QImage(xcb_get_image_data(img.get()), r.width(), r.height(), stride,
                          QImage::Format_RGB32)
                .copy();
        };
        overview->composited = [this]
        {
            const QByteArray name = "_NET_WM_CM_S" + QByteArray::number(x.screen);
            auto o = R(xcb_get_selection_owner_reply_t,
                       xcb_get_selection_owner_reply(
                           x.c, xcb_get_selection_owner(x.c, x.atom(name.constData())), nullptr));
            return o && o->owner;
        };
        overview->closed = [this]
        {
            if (trace)
                std::cout << "LUVAREK_OVERVIEW closed" << std::endl;
        };
        QObject::connect(&cornerTimer, &QTimer::timeout, qApp, [this] { checkCorner(); });
    }
    void applyCorner()
    {
        if (cfg.hotCorner)
            cornerTimer.start(100);
        else
            cornerTimer.stop();
    }
    // The pointer resting in the top-left corner of a screen (an outer corner: not where
    // two monitors meet) opens or closes the overview; it must leave before it acts again.
    void checkCorner()
    {
        auto p = R(xcb_query_pointer_reply_t,
                   xcb_query_pointer_reply(x.c, xcb_query_pointer(x.c, x.s->root), nullptr));
        if (!p)
            return;
        const QPoint at(p->root_x, p->root_y);
        bool inCorner = false, near = false;
        for (QScreen *s : QGuiApplication::screens())
        {
            const QPoint c = s->geometry().topLeft();
            if (QGuiApplication::screenAt(c - QPoint(1, 0)) ||
                QGuiApplication::screenAt(c - QPoint(0, 1)))
                continue;
            inCorner |= at.x() <= c.x() + 1 && at.y() <= c.y() + 1 && at.x() >= c.x() &&
                        at.y() >= c.y();
            near |= (at - c).manhattanLength() < 12;
        }
        const bool buttons = p->mask & (XCB_BUTTON_MASK_1 | XCB_BUTTON_MASK_2 | XCB_BUTTON_MASK_3);
        if (!near)
            cornerArmed = true;
        if (!inCorner || buttons || !cornerArmed)
        {
            cornerTicks = 0;
            return;
        }
        if (auto it = model.windows.find(model.active);
            it != model.windows.end() && it->fullscreen && !it->hidden)
            return; // games and videos keep the corner
        if (++cornerTicks >= 2)
        {
            cornerTicks = 0;
            cornerArmed = false;
            toggleOverview();
        }
    }
                void openClipboard()
    {
        for (auto &p : panels)
            if (p->primary)
                p->openClipboard();
    }
    void forgetClipboard() // dev36: every panel's copy, so none writes the old list back
    {
        for (auto &p : panels)
            p->forgetClipboard();
    }
        void start()
    {
        applyCorner();
        model.start();
        syncScreens();
        if (cfg.mediaKeys)
            grabMediaKeys();
        startKeyboard();
    }
    // dev26: the keyboard layout indicator follows XKB (group changes and setxkbmap).
    void startKeyboard()
    {
        auto *use = xcb_xkb_use_extension_reply(
            x.c, xcb_xkb_use_extension(x.c, XCB_XKB_MAJOR_VERSION, XCB_XKB_MINOR_VERSION), nullptr);
        const bool ok = use && use->supported;
        std::free(use);
        if (!ok)
            return;
        xkbEvent = xcb_get_extension_data(x.c, &xcb_xkb_id)->first_event;
        const uint16_t events = XCB_XKB_EVENT_TYPE_STATE_NOTIFY |
                                XCB_XKB_EVENT_TYPE_NEW_KEYBOARD_NOTIFY |
                                XCB_XKB_EVENT_TYPE_NAMES_NOTIFY;
        xcb_xkb_select_events(x.c, XCB_XKB_ID_USE_CORE_KBD, events, 0, events, 0, 0, nullptr);
        xcb_flush(x.c);
        readKeyboard();
    }
    void readKeyboard()
    {
        if (!xkbEvent || !x.s)
            return;
        // _XKB_RULES_NAMES = rules \0 model \0 layout \0 variant \0 options
        const auto names = x.text(x.s->root, "_XKB_RULES_NAMES").split(QChar('\0'));
        layouts = names.value(2).split(',', Qt::SkipEmptyParts);
        auto *state =
            xcb_xkb_get_state_reply(x.c, xcb_xkb_get_state(x.c, XCB_XKB_ID_USE_CORE_KBD), nullptr);
        if (state)
            group = state->group;
        std::free(state);
        pushKeyboard();
    }
    void pushKeyboard()
    {
        if (trace && xkbEvent)
            std::cout << "LUVAREK_PANEL_KEYBOARD " << layouts.join(',').toStdString() << " "
                      << group << std::endl;
        for (auto &p : panels)
            if (p->keyboard)
            {
                if (!p->keyboard->select)
                    p->keyboard->select = [this](int g)
                    {
                        xcb_xkb_latch_lock_state(x.c, XCB_XKB_ID_USE_CORE_KBD, 0, 0, 1, uint8_t(g),
                                                 0, 0, 0);
                        xcb_flush(x.c);
                    };
                p->keyboard->setState(layouts, group);
            }
    }
    // dev25: volume and brightness keys, with the on-screen display. Grabbed on the
    // root window with any modifier; if another program (xbindkeys, a volume daemon)
    // has them already, the grab fails and that program keeps them.
    void grabMediaKeys()
    {
        ungrabMediaKeys();
        struct Key
        {
            xcb_keysym_t sym;
            luvarek::MediaKey key;
        };
        static const Key wanted[] = {{0x1008FF13, luvarek::MediaKey::VolumeUp},
                                     {0x1008FF11, luvarek::MediaKey::VolumeDown},
                                     {0x1008FF12, luvarek::MediaKey::Mute},
                                     {0x1008FF02, luvarek::MediaKey::BrightnessUp},
                                     {0x1008FF03, luvarek::MediaKey::BrightnessDown}};
        if (!x.s)
            return;
        const xcb_setup_t *setup = xcb_get_setup(x.c);
        const auto min = setup->min_keycode, max = setup->max_keycode;
        auto *reply = xcb_get_keyboard_mapping_reply(
            x.c, xcb_get_keyboard_mapping(x.c, min, uint8_t(max - min + 1)), nullptr);
        if (!reply)
            return;
        const int per = reply->keysyms_per_keycode;
        const xcb_keysym_t *syms = xcb_get_keyboard_mapping_keysyms(reply);
        const int count = xcb_get_keyboard_mapping_keysyms_length(reply);
        for (int i = 0; per > 0 && i < count; ++i)
            for (const auto &k : wanted)
            {
                const auto code = xcb_keycode_t(min + i / per);
                if (syms[i] != k.sym || mediaKeys.contains(code))
                    continue;
                auto cookie = xcb_grab_key_checked(x.c, 1, x.s->root, XCB_MOD_MASK_ANY, code,
                                                   XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
                if (auto *error = xcb_request_check(x.c, cookie))
                {
                    std::cerr << "luvarek-panel: keysym 0x" << std::hex << k.sym << std::dec
                              << " is grabbed by another program\n";
                    std::free(error);
                    continue;
                }
                mediaKeys.insert(code, k.key);
            }
        std::free(reply);
        xcb_flush(x.c);
        if (trace)
            std::cout << "LUVAREK_PANEL_MEDIA_KEYS " << mediaKeys.size() << std::endl;
    }
    void ungrabMediaKeys()
    {
        if (!x.s)
            return;
        for (auto it = mediaKeys.cbegin(); it != mediaKeys.cend(); ++it)
            xcb_ungrab_key(x.c, it.key(), x.s->root, XCB_MOD_MASK_ANY);
        mediaKeys.clear();
        xcb_flush(x.c);
    }
    void dispatch()
    {
        while (auto *ev = xcb_poll_for_event(x.c))
        {
            const uint8_t type = ev->response_type & ~0x80;
            if (type == XCB_KEY_PRESS)
            {
                const auto code = reinterpret_cast<xcb_key_press_event_t *>(ev)->detail;
                if (mediaKeys.contains(code))
                {
                    const auto key = mediaKeys.value(code);
                    // Outside the event loop over X events: brightnessctl is synchronous.
                    QTimer::singleShot(0, [key] { luvarek::handleMediaKey(key); });
                }
            }
            else if (type == XCB_MAPPING_NOTIFY && !mediaKeys.isEmpty())
                QTimer::singleShot(0, [this] { grabMediaKeys(); });
            else if (xkbEvent && type == xkbEvent)
            {
                // All XKB events start with {response_type, xkbType, …}.
                const uint8_t xkbType =
                    reinterpret_cast<xcb_xkb_state_notify_event_t *>(ev)->xkbType;
                if (xkbType == XCB_XKB_STATE_NOTIFY)
                {
                    const int g = reinterpret_cast<xcb_xkb_state_notify_event_t *>(ev)->group;
                    if (g != group)
                    {
                        group = g;
                        pushKeyboard();
                    }
                }
                else
                    QTimer::singleShot(50, [this] { readKeyboard(); });
            }
            if (auto *t = trayOwner())
                t->handle(ev);
            model.handle(ev);
            std::free(ev);
        }
        xcb_flush(x.c);
    }
    void refreshAll()
    {
        for (auto &p : panels)
            p->refresh();
    }
    bool multiScreen() const
    {
        return panels.size() > 1;
    }
    void pin(const WinInfo &w)
    {
        const auto *entry = index.find(w.keys());
        luvarek::PanelLauncher launcher;
        launcher.name = entry ? entry->name : (w.cls.isEmpty() ? w.title : w.cls);
        launcher.icon = entry ? entry->icon : iconKey(w.cls);
        launcher.command = entry ? entry->exec : w.exe;
        if (entry) {
            for (const auto &app : m::scan(true)) if (app.id==entry->id) {launcher=pl::fromApp(app);break;}
            if (launcher.command==entry->exec)
                launcher.command=launcher.command.remove(QRegularExpression(" ?%[a-zA-Z]")).trimmed();
        }
        if (!launcher.command.isEmpty() && !pl::add(launcher))
            QMessageBox::warning(nullptr,"Luvarek",pl::label(9));
    }
    void unpin(const luvarek::PanelLauncher &launcher)
    {
        if (!pl::remove(launcher)) QMessageBox::warning(nullptr,"Luvarek",pl::label(9));
    }
    QString commandFor(const WinInfo &w)
    {
        const auto *entry = index.find(w.keys());
        QString cmd = entry ? entry->exec : w.exe;
        return cmd.remove(QRegularExpression(" ?%[a-zA-Z]")).trimmed();
    }
    QIcon iconFor(WinInfo &w, const QPalette &palette, QStyle *style)
    {
        if (!w.iconDirty)
            return w.icon;
        w.iconDirty = false;
        // As Plasma does: the icon of the application's .desktop entry in the current
        // icon theme first, so the taskbar matches the menu, the launchers and the
        // theme. The window's own _NET_WM_ICON is only a fallback for programs
        // without an entry (it is a fixed bitmap, often not in the theme's style).
        w.icon = {};
        if (const auto *entry = index.find(w.keys()))
            w.icon = m::findIcon(entry->icon);
        if (w.icon.isNull())
            w.icon = x.windowIcon(w.id);
        for (const auto &k : w.keys())
            if (w.icon.isNull())
                w.icon = m::findIcon(iconKey(k));
        if (w.icon.isNull())
            for (const auto &k : w.keys())
                if (iconKey(k).contains("essoraterm") || iconKey(k).contains("essora-term"))
                    w.icon = launcherIcon("utilities-terminal", palette);
        if (w.icon.isNull())
            w.icon = m::findIcon("application-x-executable");
        if (w.icon.isNull())
            w.icon = style->standardIcon(QStyle::SP_FileIcon);
        return w.icon;
    }
    QString groupTitle(const WinInfo &w)
    {
        const auto *entry = index.find(w.keys());
        if (entry && !entry->name.isEmpty())
            return entry->name;
        return w.cls.isEmpty() ? w.title : w.cls;
    }
    bool matchesLauncher(const WinInfo &w, const QString &base)
    {
        if (base.isEmpty())
            return false;
        for (const auto &k : w.keys())
            if (iconKey(k) == base)
                return true;
        if (const auto *entry = index.find(w.keys()))
            return commandBase(entry->exec) == base;
        return false;
    }
    void launch(const QString &command)
    {
        auto args = luvarek::commandLine(command);
        if (args.isEmpty())
            return;
        const auto program = args.takeFirst();
        if (!QProcess::startDetached(program, args))
            QMessageBox::warning(nullptr, "Luvarek", m::tr("error"));
    }
    void announceReady()
    {
        if (!ready)
        {
            ready = true;
            std::cout << "LUVAREK_PANEL_READY" << std::endl;
        }
    }
    void traceLine(const QString &line)
    {
        if (trace)
            std::cout << line.toStdString() << std::endl;
    }
    X11 &x;
    WindowModel model;
    AppIndex index;
    luvarek::PanelSettings cfg;
    bool trace = false;

  private:
    QSocketNotifier *notifier = nullptr;
    QTimer drain, safety;
    QFileSystemWatcher configWatch;
    QString lastIconTheme;
    std::vector<std::unique_ptr<Panel>> panels;
    bool ready = false;
    QHash<xcb_keycode_t, luvarek::MediaKey> mediaKeys;
    uint8_t xkbEvent = 0;
    QStringList layouts;
    int group = 0;
    Tray *trayOwner()
    {
        for (auto &p : panels)
            if (p->primary)
                return p->tray;
        return nullptr;
    }
    void syncScreens()
    {
        auto *primaryScreen = QGuiApplication::primaryScreen();
        QList<QScreen *> wanted;
        if (primaryScreen)
            wanted << primaryScreen;
        if (cfg.allScreens)
            for (auto *s : QGuiApplication::screens())
                if (s != primaryScreen)
                    wanted << s;
        // Keep panels whose screen and role are unchanged (the tray keeps its icons).
        for (auto it = panels.begin(); it != panels.end();)
        {
            const bool keep = wanted.contains((*it)->screenRef) &&
                              ((*it)->screenRef == primaryScreen) == (*it)->primary;
            it = keep ? std::next(it) : panels.erase(it);
        }
        int index = 0;
        for (auto *s : wanted)
        {
            const bool exists = std::any_of(panels.begin(), panels.end(),
                                            [s](const auto &p) { return p->screenRef == s; });
            if (!exists)
            {
                auto panel = std::make_unique<Panel>(*this, s, s == primaryScreen, index);
                if (panel->primary)
                    panel->startTrays();
                panels.push_back(std::move(panel));
            }
            ++index;
        }
        std::sort(panels.begin(), panels.end(),
                  [](const auto &a, const auto &b) { return a->primary > b->primary; });
        refreshAll();
        announceReady();
        pushKeyboard();
    }
};

Panel::Panel(PanelManager &manager, QScreen *screen, bool isPrimary, int panelIndex)
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus),
      screenRef(screen), primary(isPrimary), index(panelIndex), mgr(manager), x(manager.x)
{
        setAttribute(Qt::WA_X11NetWmWindowTypeDock);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAutoFillBackground(true);
    setAcceptDrops(true);
    hoverTimer.setSingleShot(true); // dev30: the rest before a task preview opens
    QObject::connect(&hoverTimer, &QTimer::timeout, this, [this] { openPreview(); });
    setWindowTitle(primary ? "Luvarek Panel" : "Luvarek Panel " + QString::number(index + 1));
    setScreen(screen);
    const auto &cfg = mgr.cfg;
    top = cfg.position == "top";
    height = cfg.effectiveHeight();
    bar = new QHBoxLayout(this);
    bar->setContentsMargins(6, 2, 6, 2);
    bar->setSizeConstraint(QLayout::SetNoConstraint);
    bar->setSpacing(5);
    setStyleSheet(panelStyle(palette()));
    menuButton = new QToolButton;
    flat(menuButton, "menu");
    menuButton->setText("LUVAREK");
    menuButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    menuButton->setToolTip(m::tr("menu"));
    bar->addWidget(menuButton);
    QObject::connect(menuButton, &QToolButton::clicked, this, [this] { openMenu(); });
    launcherBox = new QWidget;
    launcherLayout = new QHBoxLayout(launcherBox);
    launcherLayout->setContentsMargins(0, 0, 0, 0);
    launcherLayout->setSpacing(2);
    bar->addWidget(launcherBox);
    taskBox = new QWidget;
    taskBox->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    tasks = new QHBoxLayout(taskBox);
    tasks->setContentsMargins(0, 0, 0, 0);
    tasks->setSpacing(0);
    bar->addWidget(taskBox, 1);
    if (primary)
    {
        trayBox = new QWidget;
        auto *trayLayout = new QHBoxLayout(trayBox);
        trayLayout->setContentsMargins(0, 0, 0, 0);
        trayLayout->setSpacing(6);
        tray = new Tray(x, trayBox);
        trayLayout->addWidget(tray, 0, Qt::AlignVCenter);
        statusTray = new StatusTray(trayBox);
        trayLayout->addWidget(statusTray, 0, Qt::AlignVCenter);
        // Tray applets: volume (pactl) and battery (UPower, /sys as fallback). Each
        // hides itself without its backend. dev26: no notification bell, by request.
        auto onTop = [this] { return top; };
        keyboard = new luvarek::KeyboardApplet(trayBox);
        trayLayout->addWidget(keyboard, 0, Qt::AlignVCenter);
        volume = new luvarek::VolumeApplet(trayBox);
        volume->panelOnTop = onTop;
        trayLayout->addWidget(volume, 0, Qt::AlignVCenter);
                battery = new luvarek::BatteryApplet(trayBox);
        battery->panelOnTop = onTop;
        trayLayout->addWidget(battery, 0, Qt::AlignVCenter);
        // dev29: clipboard history.
        clipboard = new luvarek::ClipboardApplet(trayBox);
        clipboard->panelOnTop = onTop;
        trayLayout->insertWidget(trayLayout->indexOf(keyboard), clipboard, 0, Qt::AlignVCenter);
        bar->addWidget(trayBox);
    }
    clock = new ClockButton;
    clockPopup = new luvarek::ClockPopup(this);
    flat(clock, "clock");
    bar->addWidget(clock);
    QObject::connect(clock, &QPushButton::clicked, this,
                     [this]
                     {
                         // Calendar and news (Google News · Essora), next to this clock.
                         if (clockPopup->isVisible() || clockPopup->justClosed())
                         {
                             clockPopup->hide();
                             return;
                         }
                         clockPopup->showAt(QRect(clock->mapToGlobal(QPoint(0, 0)), clock->size()),
                                            top);
                     });
        // CPU monitor (only shown when it is in the layout).
    cpu = new luvarek::CpuMonitor(this);
    cpu->hide();
    clockTimer.setSingleShot(true);
    QObject::connect(&clockTimer, &QTimer::timeout, this,
                     [this]
                     {
                         clock->refresh();
                         scheduleClock();
                     });
    applyConfig();
    auto w = xcb_window_t(winId());
    QGuiApplication::sync();
    x.set(w, "_NET_WM_WINDOW_TYPE", XCB_ATOM_ATOM, {x.atom("_NET_WM_WINDOW_TYPE_DOCK")});
    x.set(w, "_NET_WM_DESKTOP", XCB_ATOM_CARDINAL, {0xffffffffu});
    reserve();
    show();
    QTimer::singleShot(0, this, [this] { reserve(); });
    QObject::connect(screen, &QScreen::geometryChanged, this,
                     [this]
                     {
                         position();
                         QTimer::singleShot(0, this, [this] { reserve(); });
                     });
    clock->refresh();
    scheduleClock();
}
Panel::~Panel()
{
    delete preview;
    delete statusTray;
    delete tray;
    tray = nullptr;
}
void Panel::startTrays()
{
    QTimer::singleShot(0, this,
                       [this]
                       {
                           reserve();
                           if (tray && !tray->start())
                               std::cerr << "Luvarek: XEmbed tray selection unavailable\n";
                           if (statusTray)
                               statusTray->start();
                       });
}
void Panel::flat(QAbstractButton *b, const char *role)
{
    b->setProperty("panelControl", true);
    b->setProperty("panelRole", QString::fromLatin1(role));
    b->setFocusPolicy(Qt::NoFocus);
    b->setFixedHeight(height - 4);
    if (auto *tool = qobject_cast<QToolButton *>(b))
        tool->setAutoRaise(true);
    if (auto *push = qobject_cast<QPushButton *>(b))
        push->setFlat(true);
}
void Panel::taskPresentation(QToolButton *b)
{
    const auto &cfg = mgr.cfg;
    flat(b, "task");
    b->setIconSize(QSize(cfg.icons, cfg.icons));
    const bool only = cfg.taskMode == "icon";
    b->setToolButtonStyle(only ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    b->setMinimumWidth(0);
    b->setMaximumWidth(only ? cfg.icons + 16 : 210);
    if (only)
        b->setFixedWidth(cfg.icons + 16);
    b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
}
void Panel::position()
{
    const auto &cfg = mgr.cfg;
    auto r = screenRef->geometry();
    int w = r.width() * cfg.width / 100;
    int offset = cfg.alignment == "left"    ? 0
                 : cfg.alignment == "right" ? r.width() - w
                                            : (r.width() - w) / 2;
    setFixedSize(w, height);
    move(r.x() + offset, top ? r.y() : r.bottom() - height + 1);
}
void Panel::reserve()
{
    auto w = xcb_window_t(winId());
    auto g =
        R(xcb_get_geometry_reply_t, xcb_get_geometry_reply(x.c, xcb_get_geometry(x.c, w), nullptr));
    auto pos = R(xcb_translate_coordinates_reply_t,
                 xcb_translate_coordinates_reply(
                     x.c, xcb_translate_coordinates(x.c, w, x.s->root, 0, 0), nullptr));
    auto root = R(xcb_get_geometry_reply_t,
                  xcb_get_geometry_reply(x.c, xcb_get_geometry(x.c, x.s->root), nullptr));
    if (!g || !pos || !root)
        return;
    std::vector<uint32_t> strut(12, 0);
    int left = std::clamp(int(pos->dst_x), 0, int(root->width) - 1),
        right = std::clamp(int(pos->dst_x) + g->width - 1, 0, int(root->width) - 1);
    if (top)
    {
        strut[2] = std::clamp(int(pos->dst_y) + g->height, 0, int(root->height));
        strut[8] = left;
        strut[9] = right;
    }
    else
    {
        strut[3] = std::clamp(int(root->height) - pos->dst_y, 0, int(root->height));
        strut[10] = left;
        strut[11] = right;
    }
    // _NET_WM_STRUT_PARTIAL ranges limit the reservation to this monitor.
    x.set(w, "_NET_WM_STRUT_PARTIAL", XCB_ATOM_CARDINAL, strut);
    x.set(w, "_NET_WM_STRUT", XCB_ATOM_CARDINAL,
          std::vector<uint32_t>(strut.begin(), strut.begin() + 4));
}
void Panel::openMenu()
{
    auto p = menuButton->mapToGlobal(QPoint(0, top ? menuButton->height() : 0));
    if (!QProcess::startDetached(
            luvarek::sibling("luvarek-menu"),
            {top ? "--at" : "--above", QString::number(p.x()), QString::number(p.y())}))
        QMessageBox::warning(this, "Luvarek", m::tr("error"));
}
void Panel::scheduleClock()
{
    // Wake exactly at the next minute instead of polling.
    const auto now = QTime::currentTime();
    clockTimer.start(std::max(200, (60 - now.second()) * 1000 - now.msec() + 30));
}
void Panel::rebuildLaunchers()
{
    const auto &cfg = mgr.cfg;
    closePreview();previewButton=nullptr;previewSource={};previewRefresh.stop();
    if(emptyLauncher){launcherLayout->removeWidget(emptyLauncher);emptyLauncher->hide();emptyLauncher->deleteLater();emptyLauncher=nullptr;}
    for (auto *b : launchers) { launcherLayout->removeWidget(b); b->hide(); b->deleteLater(); }
    launchers.clear();
    launcherBases.clear();
    for (int i = 0; i < cfg.programs.size(); ++i)
    {
        const auto a = cfg.programs.at(i);
        auto *b = new TaskButton;
        flat(b, "launcher");
        b->setFixedWidth(cfg.icons + 10);
        b->setIconSize(QSize(cfg.icons, cfg.icons));
        auto im = m::findIcon(luvarek::launcherIconName(a.icon));
        const auto base = commandBase(a.command);
        if (im.isNull())
            if (const auto *entry = mgr.index.find({base, a.name}))
                im = m::findIcon(luvarek::launcherIconName(entry->icon));
        if (im.isNull())
            for (const auto &fallback : luvarek::defaultLaunchers())
                if (commandBase(fallback.command) == base) {
                    im = launcherIcon(fallback.icon, palette());
                    break;
                }
        if (im.isNull()) im = launcherIcon("application-x-executable", palette());
        b->setIcon(im);
        b->setToolTip(a.name.isEmpty() ? a.command : a.name);
        launcherLayout->addWidget(b);
        launchers << b;
        launcherBases << commandBase(a.command);
        const auto command = a.command;
        b->dragLauncher=[this,a,b]{beginLauncherDrag(a,b);};
        // Pinned and running behave like one Plasma task: click activates, middle click
        // (or Shift+click) always starts a new instance.
        QObject::connect(
            b, &QToolButton::clicked, this,
            [this, i, command, b]
            {
                b->setChecked(!b->isChecked()); // state follows the model
                const auto running =
                    windowsFor(QString("launcher:%1").arg(i), int(mgr.model.current), false);
                if (running.isEmpty() || (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier))
                    mgr.launch(command);
                else
                    groupClicked(running, b);
            });
                b->middle = [this, command](QMouseEvent *) { mgr.launch(command); };
        // dev30: a pinned program that is running shows its windows like a task.
        auto running = [this, i]
        { return windowsFor(QString("launcher:%1").arg(i), int(mgr.model.current), false); };
        b->hoverEnter = [this, b, running]
        {
            if (!running().isEmpty())
                hoverTask(b, running);
        };
        b->hoverLeave = [this] { leaveTask(); };
        b->suppressTip = [this, running]
        { return mgr.cfg.previews && mgr.thumbs->available() && !running().isEmpty(); };
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(
            b, &QWidget::customContextMenuRequested, this,
            [this, i, b](const QPoint &p)
            {
                closePreview();
                groupMenu(windowsFor(QString("launcher:%1").arg(i), int(mgr.model.current), false),
                          i, b->mapToGlobal(p));
            });
    }
    launcherBox->setMinimumWidth(launchers.isEmpty() ? 36 : 0);
    launcherBox->setVisible(cfg.launchers);
    // A final launcher can be removed without losing the drop target. Click the + to add one.
    if (launchers.isEmpty()) {
        auto *b=new TaskButton;flat(b,"launcher");b->setText("+");b->setToolButtonStyle(Qt::ToolButtonTextOnly);b->setToolTip(pl::label(5));
        b->setFixedWidth(32);launcherLayout->addWidget(b);emptyLauncher=b;
        connect(b,&QToolButton::clicked,this,[this]{editLauncher();});
    }

}
// Direct launcher operations never enter the structural panel editor.
int Panel::launcherInsertion(const QPoint &pos) const
{
    if (!mgr.cfg.launchers) return int(mgr.cfg.programs.size());
    for(int i=0;i<launchers.size();++i)
        if(pos.x()<launchers[i]->mapTo(this,launchers[i]->rect().center()).x())return i;
    return int(launchers.size());
}
void Panel::moveLauncher(const luvarek::PanelLauncher &a,int at,bool relative)
{
    auto next=luvarek::PanelSettings::read();int from=pl::indexOf(next.programs,a);if(from<0)return;
    if(relative)at=from+at;else if(at>from)--at;
    at=std::clamp(at,0,int(next.programs.size())-1);
    if(from!=at){next.programs.move(from,at);if(!pl::store(next))QMessageBox::warning(nullptr,"Luvarek",pl::label(9));}
}
void Panel::beginLauncherDrag(const luvarek::PanelLauncher &a,TaskButton *b)
{
    closePreview();
    auto *drag=new QDrag(this);auto *mime=new QMimeData;
    mime->setData("application/x-luvarek-launcher",a.command.toUtf8());
    drag->setMimeData(mime);drag->setPixmap(b->icon().pixmap(b->iconSize()));
    drag->exec(Qt::MoveAction);
}
void Panel::editLauncher(std::optional<luvarek::PanelLauncher> original,luvarek::PanelLauncher initial,int at)
{
    closePreview();
    QDialog dialog;dialog.setWindowTitle(pl::label(original?2:5));dialog.resize(490,180);
    auto *outer=new QVBoxLayout(&dialog);auto *form=new QFormLayout;
    auto *name=new QLineEdit(initial.name);auto *command=new QLineEdit(initial.command);
    auto *icon=new QLineEdit(initial.icon.isEmpty()?QStringLiteral("application-x-executable"):initial.icon);
    auto *iconRow=new QWidget;auto *row=new QHBoxLayout(iconRow);row->setContentsMargins(0,0,0,0);
    auto *previewIcon=new QLabel;previewIcon->setFixedSize(32,32);auto *browse=new QPushButton("…");browse->setAccessibleName(pl::label(8));
    row->addWidget(previewIcon);row->addWidget(icon,1);row->addWidget(browse);
    form->addRow(pl::label(6),name);form->addRow(pl::label(7),command);form->addRow(pl::label(8),iconRow);outer->addLayout(form);
    auto updateIcon=[&]{previewIcon->setPixmap(m::icon(icon->text()).pixmap(32,32));};
    connect(icon,&QLineEdit::textChanged,&dialog,updateIcon);updateIcon();
    connect(browse,&QPushButton::clicked,&dialog,[&]{auto file=QFileDialog::getOpenFileName(&dialog,pl::label(8),QDir::homePath(),"Images (*.svg *.svgz *.png *.xpm *.jpg *.jpeg *.webp *.ico *.bmp)");if(!file.isEmpty())icon->setText(file);});
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);outer->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(QProcess::splitCommand(command->text()).isEmpty()){command->setFocus();return;}dialog.accept();});
    if(dialog.exec()!=QDialog::Accepted)return;
    luvarek::PanelLauncher result{name->text().trimmed(),command->text().trimmed(),icon->text().trimmed()};
    if(result.name.isEmpty())result.name=QFileInfo(QProcess::splitCommand(result.command).value(0)).fileName();
    if(!original){if(!pl::add(result,at))QMessageBox::warning(nullptr,"Luvarek",pl::label(9));return;}
    auto next=luvarek::PanelSettings::read();int index=pl::indexOf(next.programs,*original);int duplicate=pl::indexOf(next.programs,result);
    if(index<0||(duplicate>=0&&duplicate!=index)){QMessageBox::warning(nullptr,"Luvarek",pl::label(9));return;}
    next.programs[index]=result;if(!pl::store(next))QMessageBox::warning(nullptr,"Luvarek",pl::label(9));
}
static bool launcherDrop(const QMimeData *data,QObject *source)
{
    if(dynamic_cast<Panel*>(source)&&data->hasFormat("application/x-luvarek-launcher"))return true;
    for(const auto &url:data->urls()){
        if(!url.isLocalFile())continue;QFileInfo f(url.toLocalFile());const auto ext=f.suffix().toLower();
        if(f.isFile()&&(ext=="desktop"||ext=="sh"||ext=="appimage"||f.isExecutable()))return true;
    }return false;
}
void Panel::dragEnterEvent(QDragEnterEvent *e)
{
    if(launcherDrop(e->mimeData(),e->source())){closePreview();e->setDropAction(dynamic_cast<Panel*>(e->source())?Qt::MoveAction:Qt::CopyAction);e->accept();}
}
void Panel::dragMoveEvent(QDragMoveEvent *e)
{
    if(launcherDrop(e->mimeData(),e->source())){e->setDropAction(dynamic_cast<Panel*>(e->source())?Qt::MoveAction:Qt::CopyAction);e->accept();}
}
void Panel::dropEvent(QDropEvent *e)
{
    if(!launcherDrop(e->mimeData(),e->source()))return;
    int at=launcherInsertion(e->position().toPoint());
    if(dynamic_cast<Panel*>(e->source())&&e->mimeData()->hasFormat("application/x-luvarek-launcher")){
        luvarek::PanelLauncher a{{},QString::fromUtf8(e->mimeData()->data("application/x-luvarek-launcher")),{}};
        // Leave the drag event before changing the UI or its configuration.
        QTimer::singleShot(0,this,[this,a,at]{moveLauncher(a,at);});e->setDropAction(Qt::MoveAction);e->accept();return;
    }
    const auto urls=e->mimeData()->urls();e->setDropAction(Qt::CopyAction);e->accept();
    QTimer::singleShot(0,this,[this,urls,at]() mutable {
        for(const auto &url:urls){
            if(!url.isLocalFile())continue;QFileInfo f(url.toLocalFile());if(!f.isFile())continue;
            const auto ext=f.suffix().toLower();
            if(ext=="desktop"){
                const auto a=pl::fromApp(m::readDesktopFile(f.absoluteFilePath()));
                if(!a.name.isEmpty()&&!a.command.isEmpty()){if(pl::add(a,at))++at;else QMessageBox::warning(nullptr,"Luvarek",pl::label(9));}
            }else if(ext=="sh"||ext=="appimage"||f.isExecutable()){
                const auto command=(ext=="sh"&&!f.isExecutable()?QStringLiteral("sh "):QString())+pl::quote(f.absoluteFilePath());
                editLauncher({}, {f.completeBaseName(),command,"application-x-executable"},at++);
            }
        }
    });
}
void Panel::rebuildWorkspaces(int count)
{
    for (auto *b : groupButtons)
        delete b;
    groupButtons.clear();
    for (auto *a : desktopAreas)
        delete a;
    desktopAreas.clear();
    desktopLayouts.clear();
    shownDesktop = -1;
    for (int i = 0; i < count; ++i)
    {
        auto *area = new WorkspaceArea(taskBox);
        area->setObjectName("workspaceArea" + QString::number(i));
        area->setToolTip(m::tr("desktop") + " " + QString::number(i + 1));
        area->activate = [this, i]
        {
            if (mgr.cfg.workspaces)
                x.wm(x.s->root, "_NET_CURRENT_DESKTOP", {uint32_t(i), XCB_CURRENT_TIME});
        };
        auto *layout = new QHBoxLayout(area);
        layout->setContentsMargins(3, 0, 3, 0);
        layout->setSpacing(1);
        layout->setAlignment(Qt::AlignLeft);
        tasks->addWidget(area, 1);
        desktopAreas << area;
        desktopLayouts << layout;
    }
}
// The active workspace is marked by a thin accent line and a faint tint,
// not by a solid accent block.
void Panel::styleWorkspaces()
{
    const auto bg = palette().color(QPalette::Window), fg = palette().color(QPalette::WindowText),
               accent = palette().color(QPalette::Highlight);
    const bool marked = mgr.cfg.workspaces && desktopAreas.size() > 1;
    const QString edge = top ? "border-bottom" : "border-top";
    for (int i = 0; i < desktopAreas.size(); ++i)
    {
        auto *area = desktopAreas[i];
        const bool selected = marked && i == int(mgr.model.current);
        const bool last = i == desktopAreas.size() - 1;
        area->setStyleSheet(
            QString("QWidget#%1 { background: %2; %3: 2px solid %4; border-right: %5; }")
                .arg(area->objectName(), selected ? blendName(bg, accent, 8) : "transparent", edge,
                     selected ? accent.name() : "transparent",
                     marked && !last ? "1px solid " + blendName(bg, fg, 14) : "0"));
    }
}
int Panel::regionDesktop(int region) const
{
    return mgr.cfg.workspaces ? region : int(mgr.model.current);
}
bool Panel::onThisScreen(WinInfo &w)
{
    if (!mgr.multiScreen() || !mgr.cfg.screenTasks)
        return true;
    const auto c = mgr.model.center(w);
    auto *s = c.x() < 0 ? nullptr : QGuiApplication::screenAt(c);
    // Off-screen or unknown windows belong to the primary panel.
    return s ? s == screenRef : primary;
}
// "launcher:N" selects the windows matching launcher N; otherwise a group key.
QList<xcb_window_t> Panel::windowsFor(const QString &group, int desktop, bool anyDesktop)
{
    QList<xcb_window_t> list;
    const bool launcher = group.startsWith("launcher:");
    const int li = launcher ? group.mid(9).toInt() : -1;
    for (auto id : mgr.model.order)
    {
        auto it = mgr.model.windows.find(id);
        if (it == mgr.model.windows.end() || it->skip)
            continue;
        auto &w = it.value();
        if (!anyDesktop && !w.sticky && int(w.desktop) != desktop)
            continue;
        if (!onThisScreen(w))
            continue;
        if (launcher ? mgr.matchesLauncher(w, launcherBases.value(li)) : w.group() == group)
            list << id;
    }
    return list;
}
void Panel::groupClicked(const QList<xcb_window_t> &list, QWidget *anchor)
{
    auto &model = mgr.model;
    // dev30: several windows and previews on: their pictures to choose from, as Plasma.
    if (list.size() > 1 && mgr.cfg.previews && mgr.thumbs->available())
    {
        if (auto *b = dynamic_cast<TaskButton *>(anchor))
        {
            if (preview && preview->isVisible() && previewButton == b)
                closePreview();
            else
            {
                previewButton = b;
                previewSource = [list] { return list; };
                openPreview();
            }
            return;
        }
    }
    closePreview();
    if (list.size() == 1)
    {
        const auto w = list.first();
        if (model.active == w && !model.windows.value(w).hidden)
            x.wm(w, "WM_CHANGE_STATE", {3});
        else
            x.wm(w, "_NET_ACTIVE_WINDOW", {2, XCB_CURRENT_TIME, 0});
        return;
    }
    // Several windows: a list to choose from (Plasma's text list without compositing).
    QMenu menu;
    for (auto id : list)
    {
        auto &w = model.windows[id];
        auto title = w.title.isEmpty() ? mgr.groupTitle(w) : w.title;
        if (w.hidden)
            title = luvarek::ltr("%1 (minimized)").arg(title);
        auto *a = menu.addAction(mgr.iconFor(w, palette(), style()),
                                 QFontMetrics(menu.font()).elidedText(title, Qt::ElideMiddle, 420));
        a->setCheckable(true);
        a->setChecked(id == model.active);
        QObject::connect(a, &QAction::triggered, this,
                         [this, id] { x.wm(id, "_NET_ACTIVE_WINDOW", {2, XCB_CURRENT_TIME, 0}); });
    }
    auto p = anchor->mapToGlobal(QPoint(0, top ? anchor->height() : 0));
    if (!top)
        p.ry() -= menu.sizeHint().height();
    menu.exec(p);
}
void Panel::hoverTask(TaskButton *b, std::function<QList<xcb_window_t>()> source)
{
    if (!mgr.cfg.previews || !mgr.thumbs->available())
        return;
    previewButton = b;
    previewSource = std::move(source);
    if (preview && preview->isVisible())
        openPreview(); // moving along the taskbar: no new wait
    else
        hoverTimer.start(450);
}
void Panel::leaveTask()
{
    hoverTimer.stop();
    if (preview)
        preview->hideSoon();
}
QList<luvarek::PreviewItem> Panel::previewItems(const QList<xcb_window_t> &list)
{
    QList<luvarek::PreviewItem> items;
    for (auto id : list)
    {
        auto it = mgr.model.windows.find(id);
        if (it == mgr.model.windows.end())
            continue;
        luvarek::PreviewItem item;
        item.id = id;
        item.title = it->title.isEmpty() ? mgr.groupTitle(*it) : it->title;
        item.icon = mgr.iconFor(*it, palette(), style());
        item.active = id == mgr.model.active;
        item.minimized = it->hidden;
        item.image = mgr.thumbs->grab(id, luvarek::TaskPreview::Thumb);
        if (item.image.isNull())
            item.image = mgr.thumbs->cached(id);
        items << item;
    }
    return items;
}
std::optional<luvarek::MediaPlayer> Panel::playerFor(const QList<xcb_window_t> &list)
{
    for (auto id : list)
        if (auto it = mgr.model.windows.find(id); it != mgr.model.windows.end())
            if (auto p = mgr.players->forWindow(it->pid, it->keys()))
                return p;
    return std::nullopt;
}
void Panel::openPreview()
{
    hoverTimer.stop();
    if (!previewButton || !previewSource || !previewButton->isVisible())
        return;
    const auto list = previewSource();
    if (list.isEmpty())
    {
        closePreview();
        return;
    }
    if (!preview)
    {
        preview = new luvarek::TaskPreview;
        preview->activate = [this](xcb_window_t id)
        { x.wm(id, "_NET_ACTIVE_WINDOW", {2, XCB_CURRENT_TIME, 0}); };
        preview->closeWindow = [this](xcb_window_t id)
        { x.wm(id, "_NET_CLOSE_WINDOW", {XCB_CURRENT_TIME, 2}); };
        preview->media = [this](const QString &service, int action)
        {
            if (action < 0)
                mgr.players->previous(service);
            else if (action > 0)
                mgr.players->next(service);
            else
                mgr.players->playPause(service);
        };
        preview->hidden = [this] { previewRefresh.stop(); };
        previewRefresh.setInterval(150);
        QObject::connect(&previewRefresh, &QTimer::timeout, this, [this] { refreshPreview(); });
    }
    preview->setPalette(palette());
        preview->showFor(previewButton, top, previewItems(list), playerFor(list));
    if (mgr.trace)
        QTimer::singleShot(50, this,
                           [this]
                           {
                               if (!preview || !preview->isVisible())
                                   return;
                               const QPoint play = preview->playButtonCenter();
                               std::cout << "LUVAREK_PREVIEW windows=" << preview->windows().size()
                                         << " player=" << preview->hasPlayer() << " play="
                                         << play.x() << "," << play.y() << std::endl;
                           });
    // Covered windows repaint once redirected: a second picture soon, then one a second.
    previewRounds = 0;
    previewRefresh.start(150);
}
void Panel::refreshPreview()
{
    if (!preview || !preview->isVisible() || !previewSource)
        return;
    if (++previewRounds == 1)
        previewRefresh.setInterval(1000);
    const auto list = previewSource();
    if (list.isEmpty())
    {
        closePreview();
        return;
    }
    preview->updateItems(previewItems(list));
}
void Panel::mediaChanged()
{
    if (preview && preview->isVisible() && previewSource)
        preview->setPlayer(playerFor(previewSource()));
}
void Panel::groupMenu(const QList<xcb_window_t> &list, int launcher, const QPoint &at)
{
    auto &model = mgr.model;
    QMenu menu;
    auto stateMessage = [this](xcb_window_t w, const char *a, const char *b = nullptr)
    { x.wm(w, "_NET_WM_STATE", {2, x.atom(a), b ? x.atom(b) : 0u, 2}); };
    if (list.size() == 1)
    {
        const auto id = list.first();
        const auto info = model.windows.value(id);
        menu.addSection(QFontMetrics(menu.font()).elidedText(info.title, Qt::ElideMiddle, 360));
        menu.addAction(QIcon::fromTheme(info.hidden ? "window-restore" : "window-minimize"),
                       info.hidden ? luvarek::ltr("Restore") : luvarek::ltr("Minimize"), this,
                       [this, id, info]
                       {
                           if (info.hidden)
                               x.wm(id, "_NET_ACTIVE_WINDOW", {2, XCB_CURRENT_TIME, 0});
                           else
                               x.wm(id, "WM_CHANGE_STATE", {3});
                       });
        menu.addAction(
            QIcon::fromTheme(info.maximized ? "window-restore" : "window-maximize"),
            info.maximized ? luvarek::ltr("Unmaximize") : luvarek::ltr("Maximize"), this,
            [stateMessage, id]
            { stateMessage(id, "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ"); });
        auto *above = menu.addAction(
            QIcon::fromTheme("window-keep-above"), luvarek::ltr("Keep above others"),
            this, [stateMessage, id] { stateMessage(id, "_NET_WM_STATE_ABOVE"); });
        above->setCheckable(true);
        above->setChecked(info.above);
        if (model.count > 1)
        {
            auto *desks = menu.addMenu(luvarek::ltr("Move to desktop"));
            auto *all =
                desks->addAction(luvarek::ltr("All desktops"), this,
                                 [this, id] { x.wm(id, "_NET_WM_DESKTOP", {0xffffffffu, 2}); });
            all->setCheckable(true);
            all->setChecked(info.sticky);
            desks->addSeparator();
            for (uint32_t d = 0; d < model.count; ++d)
            {
                auto *a = desks->addAction(luvarek::ltr("Desktop %1").arg(d + 1), this,
                                           [this, id, d] { x.wm(id, "_NET_WM_DESKTOP", {d, 2}); });
                a->setCheckable(true);
                a->setChecked(!info.sticky && info.desktop == d);
            }
        }
    }
    else if (!list.isEmpty())
    {
        auto *windowsMenu = menu.addMenu(luvarek::ltr("Windows"));
        for (auto id : list)
        {
            auto &w = model.windows[id];
            windowsMenu->addAction(
                mgr.iconFor(w, palette(), style()),
                QFontMetrics(menu.font()).elidedText(w.title, Qt::ElideMiddle, 360), this,
                [this, id] { x.wm(id, "_NET_ACTIVE_WINDOW", {2, XCB_CURRENT_TIME, 0}); });
        }
        menu.addAction(QIcon::fromTheme("window-minimize"), luvarek::ltr("Minimize all"),
                       this,
                       [this, list]
                       {
                           for (auto id : list)
                               x.wm(id, "WM_CHANGE_STATE", {3});
                       });
    }
    menu.addSeparator();
    QString command;
    if (launcher >= 0)
        command = mgr.cfg.programs.value(launcher).command;
    else if (!list.isEmpty())
        command = mgr.commandFor(model.windows.value(list.first()));
    if (!command.isEmpty())
        menu.addAction(QIcon::fromTheme("window-new"), luvarek::ltr("New instance"), this,
                       [this, command] { mgr.launch(command); });
    if (launcher >= 0 && launcher < mgr.cfg.programs.size()) {
        const auto a=mgr.cfg.programs.at(launcher);
        menu.addAction(QIcon::fromTheme("document-edit"),pl::label(2),this,[this,a]{editLauncher(a,a);});
        menu.addAction(QIcon::fromTheme("go-previous"),pl::label(3),this,[this,a]{moveLauncher(a,-1,true);})->setEnabled(launcher>0);
        menu.addAction(QIcon::fromTheme("go-next"),pl::label(4),this,[this,a]{moveLauncher(a,1,true);})->setEnabled(launcher+1<mgr.cfg.programs.size());
        menu.addAction(QIcon::fromTheme("list-add"),pl::label(5),this,[this]{editLauncher();});
        menu.addAction(QIcon::fromTheme("window-unpin"),pl::label(1),this,[this,a]{mgr.unpin(a);});
    }
    else if (!list.isEmpty())
        menu.addAction(QIcon::fromTheme("window-pin"), luvarek::ltr("Pin to panel"), this,
                       [this, list] { mgr.pin(mgr.model.windows.value(list.first())); });
    if (!list.isEmpty())
    {
        menu.addSeparator();
        menu.addAction(QIcon::fromTheme("window-close"),
                       list.size() == 1 ? luvarek::ltr("Close") : luvarek::ltr("Close all"),
                       this,
                       [this, list]
                       {
                           for (auto id : list)
                               x.wm(id, "_NET_CLOSE_WINDOW", {XCB_CURRENT_TIME, 2});
                       });
    }
    menu.exec(at);
}
void Panel::refresh()
{
    const auto &cfg = mgr.cfg;
    auto &model = mgr.model;
    const int groups = cfg.workspaces ? int(model.count) : 1;
    if (desktopAreas.size() != groups)
    {
        rebuildWorkspaces(groups);
        // Region widths are only known after the layout pass.
        QTimer::singleShot(0, this, [this] { refresh(); });
    }
    if (shownDesktop != int(model.current))
    {
        shownDesktop = int(model.current);
        styleWorkspaces();
    }
    // Launchers: running indicator and count for the current desktop.
    int runningLaunchers = 0;
    QSet<QString> mergedGroups;
    for (int i = 0; i < launchers.size(); ++i)
    {
        const auto list = windowsFor(QString("launcher:%1").arg(i), int(model.current), false);
        auto *b = launchers[i];
        const bool running = !list.isEmpty();
        bool activeHere = false;
        for (auto id : list)
        {
            activeHere = activeHere || id == model.active;
            if (cfg.mergeLaunchers)
                mergedGroups.insert(model.windows.value(id).group());
        }
        if (b->running != running || b->windowCount != list.size())
        {
            b->running = running;
            b->windowCount = list.size();
            b->update();
        }
        b->setCheckable(true);
        b->setChecked(activeHere);
        runningLaunchers += running;
    }
    // Task groups per workspace region.
    QHash<QString, QList<xcb_window_t>> wanted;
    QStringList orderKeys;
    int windowCount = 0;
    if (cfg.tasks)
        for (auto id : model.order)
        {
            auto &w = model.windows[id];
            if (w.skip)
                continue;
            int d = w.sticky ? int(model.current) : int(w.desktop);
            if (d >= int(model.count) || (!cfg.workspaces && d != int(model.current)))
                continue;
            if (!onThisScreen(w))
                continue;
            const int region = cfg.workspaces ? d : 0;
            // Pinned apps running on the current desktop are shown by their launcher.
            if (d == int(model.current) && cfg.launchers && mergedGroups.contains(w.group()))
                continue;
            const auto key = QString::number(region) + "|" + w.group();
            if (!wanted.contains(key))
                orderKeys << key;
            wanted[key] << id;
            ++windowCount;
        }
    for (auto it = groupButtons.begin(); it != groupButtons.end();)
    {
        if (wanted.contains(it.key()))
        {
            ++it;
            continue;
        }
        delete it.value();
        it = groupButtons.erase(it);
    }
    for (const auto &key : orderKeys)
    {
        const auto list = wanted.value(key);
        const int region = key.section('|', 0, 0).toInt();
        const auto group = key.section('|', 1);
        auto &first = model.windows[list.first()];
        auto *b = groupButtons.value(key);
        if (!b)
        {
            b = new TaskButton;
            taskPresentation(b);
            b->setCheckable(true);
            desktopLayouts[std::min(region, int(desktopLayouts.size()) - 1)]->addWidget(b);
            groupButtons.insert(key, b);
            QObject::connect(b, &QToolButton::clicked, this,
                             [this, b, group, region]
                             {
                                 b->setChecked(!b->isChecked()); // state follows the model
                                 groupClicked(windowsFor(group, regionDesktop(region), false), b);
                             });
            b->middle = [this, group, region](QMouseEvent *)
            {
                const auto list = windowsFor(group, regionDesktop(region), false);
                if (!list.isEmpty())
                    mgr.launch(mgr.commandFor(mgr.model.windows.value(list.first())));
            };
            b->wheel = [this, group, region](int step)
            {
                const auto list = windowsFor(group, regionDesktop(region), false);
                if (list.size() < 2)
                    return;
                int i = std::max<qsizetype>(0, list.indexOf(mgr.model.active));
                i = (i + step + list.size()) % list.size();
                x.wm(list[i], "_NET_ACTIVE_WINDOW", {2, XCB_CURRENT_TIME, 0});
            };
                        b->setContextMenuPolicy(Qt::CustomContextMenu);
            QObject::connect(b, &QWidget::customContextMenuRequested, this,
                             [this, b, group, region](const QPoint &p)
                             {
                                 closePreview();
                                 groupMenu(windowsFor(group, regionDesktop(region), false), -1,
                                           b->mapToGlobal(p));
                             });
            b->hoverEnter = [this, b, group, region]
            { hoverTask(b, [this, group, region] { return windowsFor(group, regionDesktop(region), false); }); };
            b->hoverLeave = [this] { leaveTask(); };
            b->suppressTip = [this] { return mgr.cfg.previews && mgr.thumbs->available(); };
        }
        bool activeIn = false, attention = false;
        for (auto id : list)
        {
            activeIn = activeIn || id == model.active;
            attention = attention || model.windows.value(id).attention;
        }
        b->setIcon(mgr.iconFor(first, palette(), style()));
        const QString title = list.size() == 1
                                  ? (first.title.isEmpty() ? mgr.groupTitle(first) : first.title)
                                  : QString("%1 (%2)").arg(mgr.groupTitle(first)).arg(list.size());
        if (b->toolTip() != title)
            b->setToolTip(title);
        // The badge already shows the count; the label keeps only the name.
        b->setProperty("label", list.size() == 1 ? title : mgr.groupTitle(first));
        if (b->windowCount != list.size())
        {
            b->windowCount = list.size();
            b->update();
        }
        if (b->isChecked() != activeIn)
            b->setChecked(activeIn);
        if (b->property("attention").toBool() != (attention && !activeIn))
        {
            b->setProperty("attention", attention && !activeIn);
            b->style()->unpolish(b);
            b->style()->polish(b);
        }
    }
    // Equal workspace widths; text elides to the available room.
    for (int i = 0; i < desktopLayouts.size(); ++i)
    {
        auto *layout = desktopLayouts[i];
        if (!layout->count())
            continue;
        const int room =
            std::max(1, (desktopAreas[i]->width() - 6 - (layout->count() - 1)) / layout->count());
        for (int j = 0; j < layout->count(); ++j)
            if (auto *button = qobject_cast<QToolButton *>(layout->itemAt(j)->widget()))
            {
                const int desired = cfg.taskMode == "icon"
                                        ? cfg.icons + 16
                                        : std::clamp(button->fontMetrics().horizontalAdvance(
                                                         button->property("label").toString()) +
                                                         cfg.icons + 22,
                                                     cfg.icons + 16, 210);
                const int w = std::min(room, desired);
                if (button->minimumWidth() != w || button->maximumWidth() != w)
                    button->setFixedWidth(w);
                const int extent = std::max(1, std::min(cfg.icons, w - 8));
                if (button->iconSize() != QSize(extent, extent))
                    button->setIconSize(QSize(extent, extent));
                if (cfg.taskMode != "icon")
                {
                    const auto label = button->fontMetrics().elidedText(
                        button->property("label").toString(), Qt::ElideRight,
                        std::max(0, w - extent - 20));
                    if (button->text() != label)
                        button->setText(label);
                }
            }
    }
    mgr.traceLine(QString("LUVAREK_PANEL_TASKS panel=%1 primary=%2 groups=%3 windows=%4 "
                          "launchersRunning=%5 desktop=%6")
                      .arg(index)
                      .arg(primary ? 1 : 0)
                      .arg(groupButtons.size())
                      .arg(windowCount)
                      .arg(runningLaunchers)
                      .arg(model.current));
}
void Panel::contextMenuEvent(QContextMenuEvent *e)
{
        QMenu menu;
    menu.addAction(
        luvarek::ltr("Configure panel"),
        [] { QProcess::startDetached(luvarek::sibling("luvarek-config"), {"--page", "panel"}); });
    menu.exec(e->globalPos());
}
void Panel::restyle()
{
    // The style sheet fixes the colours it was built with, and palette() reports those:
    // build the new one from the application palette.
    setStyleSheet(QString());
    setStyleSheet(panelStyle(QApplication::palette()));
    applyConfig();
    styleWorkspaces();
    refresh();
    update();
}
void Panel::applyConfig()
{
    const auto &cfg = mgr.cfg;
    top = cfg.position == "top";
    height = cfg.effectiveHeight();
    const auto logo = QIcon(cfg.icon.isEmpty() ? luvarek::defaultMenuIcon() : cfg.icon);
    menuButton->setIcon(logo.isNull() ? launcherIcon("system-file-manager", palette()) : logo);
    menuButton->setText(cfg.text);
    menuButton->setIconSize(QSize(cfg.menuSize, cfg.menuSize));
    menuButton->setToolButtonStyle(cfg.mode == "icon"   ? Qt::ToolButtonIconOnly
                                   : cfg.mode == "text" ? Qt::ToolButtonTextOnly
                                                        : Qt::ToolButtonTextBesideIcon);
    flat(menuButton, "menu");
    menuButton->setVisible(cfg.menu);
    rebuildLaunchers();
    shownDesktop = -1;
    for (auto *b : groupButtons)
        taskPresentation(b);
    taskBox->setVisible(cfg.tasks || cfg.workspaces);
    if (trayBox)
    {
        trayBox->setVisible(cfg.tray);
        tray->setExtent(cfg.icons);
        statusTray->setExtent(cfg.icons);
        // Same size as the status icons beside them.
        const int applet = std::min(cfg.icons, std::max(16, height - 14));
                volume->setMixer(cfg.mixer);
        clipboard->setOptions(cfg.clipboard, cfg.clipboardSize, cfg.clipboardRemember);
        for (QToolButton *b :
             {static_cast<QToolButton *>(keyboard), static_cast<QToolButton *>(volume),
              static_cast<QToolButton *>(battery), static_cast<QToolButton *>(clipboard)})
        {
            const bool shown = b->isVisibleTo(trayBox);
            flat(b, "tray");
            b->setIconSize(QSize(applet, applet));
            b->setVisible(shown);
        }
    }
    flat(clock, "clock");
    clock->showDate = cfg.clockDate;
    clock->format = QSettings(m::config() + "/panel.conf", QSettings::IniFormat)
                        .value("Panel/ClockFormat", "HH:mm")
                        .toString();
    clock->setVisible(cfg.clock);
    clock->refresh();
        clockPopup->setNews(cfg.news, cfg.newsRegion);
    clockPopup->setNewsName(cfg.newsName);
    arrangePieces();
    bar->activate();
        position();
    QGuiApplication::sync();
    reserve();
}
QWidget *Panel::pieceWidget(const QString &id, int occurrence)
{
    if (id == "menu")
        return menuButton;
    if (id == "launchers")
        return launcherBox;
    if (id == "tasks")
        return taskBox;
    if (id == "tray")
        return trayBox; // only the main panel has one
    if (id == "clock")
        return clock;
    if (id == "cpu")
        return cpu;
    if (id == "spacer")
    {
        while (spacers.size() <= occurrence)
        {
            auto *w = new QWidget(this);
            w->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            spacers << w;
        }
        return spacers[occurrence];
    }
    if (id == "separator")
    {
        while (separators.size() <= occurrence)
            separators << new luvarek::PanelSeparator(this);
        return separators[occurrence];
    }
    return nullptr;
}
// dev31: the bar holds the pieces in the order of the layout; what is not there is hidden.
void Panel::arrangePieces()
{
    while (auto *item = bar->takeAt(0))
        delete item; // the widgets stay
    QSet<QWidget *> used;
    QHash<QString, int> seen;
    for (const auto &id : mgr.cfg.layout)
    {
        QWidget *w = pieceWidget(id, seen[id]++);
        if (!w)
            continue;
        used.insert(w);
        const bool grows = id == "tasks" || id == "spacer";
        bar->addWidget(w, grows ? 1 : 0);
        if (id == "spacer")
            w->setMinimumWidth(0);
        if (id == "cpu" || id == "spacer" || id == "separator")
            w->show();
    }
    for (QWidget *w : {static_cast<QWidget *>(menuButton), launcherBox, taskBox, trayBox,
                       static_cast<QWidget *>(clock), static_cast<QWidget *>(cpu)})
        if (w && !used.contains(w))
            w->hide();
    for (QWidget *w : spacers + separators)
        if (!used.contains(w))
            w->hide();
    // Visible pieces whose own switch said so above (menu, launchers…) stay as they are.
    if (launcherBox && used.contains(launcherBox))
    {
        launcherBox->setMinimumWidth(launchers.isEmpty() ? 36 : 0);
        launcherBox->show();
    }
}
} // namespace
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    luvarek::setupApplication();
    // dev29: `luvarek-panel --clipboard` (Super+V) asks the running panel to open the
    // clipboard history.
    const QString control = QStringLiteral("luvarek-panel-%1").arg(getuid());
        // dev30: `luvarek-panel --overview` (Super, Super+W) opens or closes the overview.
    // An old --edit invocation now opens the configuration GUI.
    if (app.arguments().contains("--edit"))
        return QProcess::startDetached(luvarek::sibling("luvarek-config"), {"--page", "panel"}) ? 0 : 1;
    // dev36: `luvarek-panel --clipboard-clear` (Config) makes the running panel forget the
    // clipboard history, pinned entries too; exit status 1 when no panel is running.
    const auto args = app.arguments();
    if (args.contains("--clipboard") || args.contains("--overview") || args.contains("--clipboard-clear"))
    {
        QLocalSocket s;
        s.connectToServer(control);
        if (!s.waitForConnected(500))
            return 1;
        s.write(args.contains("--overview")          ? "overview\n"
                : args.contains("--clipboard-clear") ? "clipboard-clear\n"
                                                     : "clipboard\n");
        s.waitForBytesWritten(500);
        return 0;
    }
    luvarek::installAppearance(app);
    X11 x;
    if (!x.s)
        return 1;
        PanelManager manager(x);
    manager.start();
    QLocalServer::removeServer(control);
    QLocalServer server;
    server.listen(control);
    QObject::connect(&server, &QLocalServer::newConnection, &app,
                     [&]
                     {
                         while (auto *c = server.nextPendingConnection())
                         {
                             QObject::connect(c, &QLocalSocket::readyRead, c,
                                              [&manager, c]
                                              {
                                                  const QByteArray m = c->readAll();
                                                  c->disconnectFromServer();
                                                  // Dispatch after this handler, outside socket processing.
                                                  QTimer::singleShot(
                                                      0, qApp,
                                                      [&manager, m]
                                                      {
                                                          // dev36: before "clipboard", which it starts with.
                                                          if (m.startsWith("clipboard-clear"))
                                                              manager.forgetClipboard();
                                                          else if (m.startsWith("clipboard"))
                                                              manager.openClipboard();
                                                          else if (m.startsWith("overview"))
                                                              manager.toggleOverview();
                                                      });
                                              });
                             QObject::connect(c, &QLocalSocket::disconnected, c, &QObject::deleteLater);
                         }
                     });
    return app.exec();
}
