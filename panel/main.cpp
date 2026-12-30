#include "iconshape.hpp"
#include "../core/effectsettings.hpp"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.hpp"
#include "../core/i18n.hpp"
#include "catalog.hpp"
#include "clockpopup.hpp"
#include "categorydock.hpp"
#include "dockvisual.hpp"
#include "magnifier.hpp"
#include "genesis.hpp"
#include "dockmodule.hpp"
#include "dockfactorylayout.hpp"
#include "dockindicators.hpp"
#include "xembedvisual.hpp"
#include <QRegion>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <cstdlib>
#include "core.hpp"
#include "panelsettings.hpp"
#include "paneltheme.hpp"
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
#include "../systemmonitor/metrics.hpp"
#include "../systemmonitor/monitormodel.hpp"
#include <QStorageInfo>
#include <QCoreApplication>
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
#include <utility>
#include <QSizePolicy>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleOption>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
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
    Slot hostSlot;
    xcb_visualid_t argb = XCB_NONE;
    bool moduleHost = false;
    xcb_atom_t selection = 0;
    QList<xcb_window_t> icons;
    QHash<xcb_window_t, Slot> iconSlots;
    QSet<xcb_window_t> hidden;
    int extent = 24;
    int spacing = 6;
    bool verticalTray = false;
    static constexpr int padding = 2;
    bool owner = false;

    int native(int value) const
    {
        return qRound(value * devicePixelRatioF());
    }
    // Old-style (XEmbed) icons sit on an opaque slot. Give it the colour the panel
    // really shows there: the panel style often differs from the window colour.
    // What the panel itself paints under the tray, as premultiplied ARGB.
    QRgb panelPixel() const
    {
        QWidget *panel = window();
        if (panel == this || !isVisible())
            return 0;
        QImage sample(1, 1, QImage::Format_ARGB32_Premultiplied);
        sample.fill(Qt::transparent);
        panel->render(&sample, QPoint(), QRegion(QRect(mapTo(panel, rect().center()), QSize(1, 1))),
                      QWidget::DrawWindowBackground);
        return *reinterpret_cast<const QRgb *>(sample.constBits());
    }
    QColor panelColor() const
    {
        const QColor base = palette().color(QPalette::Window);
        QImage flat(1, 1, QImage::Format_RGB32);
        flat.fill(base);
        QImage top(1, 1, QImage::Format_ARGB32_Premultiplied);
        *reinterpret_cast<QRgb *>(top.bits()) = panelPixel();
        QPainter(&flat).drawImage(0, 0, top);
        return flat.pixelColor(0, 0);
    }
    QRgb slotColor = 0;
    uint32_t background(xcb_visualid_t visual, int depth) const
    {
        const auto color = panelColor();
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
                    // A transparent ARGB slot would cut a hole through the panel.
                    if(depth==32)return panelPixel();
                    return channel(color.red(), r) | channel(color.green(), g) | channel(color.blue(), b);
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
        const QSize logical=verticalTray?QSize(extent+2*padding,logicalWidth):QSize(logicalWidth,extent+2*padding);
        setFixedSize(logical);
        // 0.1.6-dev16: without XEmbed icons the host stayed as a 1 px opaque column, the
        // "separator" left of the tray. Hidden, it takes no room and draws nothing.
        setVisible(count > 0);
        if (!host)
            return;
        uint32_t hostSize[] = {uint32_t(native(logical.width())),uint32_t(native(logical.height()))};
        xcb_configure_window(x.c, host, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT,
                             hostSize);
        int n = 0;
        for (auto w : icons)
        {
            if (hidden.contains(w) || !iconSlots.contains(w))
                continue;
            const auto slot = iconSlots.value(w);
            const uint32_t size = uint32_t(native(extent));
            const int along=padding+n*(extent+spacing);
            const uint32_t pos[] = {uint32_t(native(verticalTray?padding:along)),uint32_t(native(verticalTray?along:padding)),size,size};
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

    void createHost()
    {
        const auto container=xcb_window_t(winId());QGuiApplication::sync();
        // A dock module keeps the ARGB visual for its glass. On the ordinary panel
        // offer the opaque root visual: ARGB icons clear their own window to nothing,
        // which shows the desktop through the panel, while opaque icons inherit the
        // slot's panel-coloured background.
        const bool glass=moduleHost&&argb;
        hostSlot=createSlot(container,glass?argb:x.s->root_visual,glass?32:x.s->root_depth,1,native(extent+2*padding));
        if(!hostSlot.window&&glass)hostSlot=createSlot(container,x.s->root_visual,x.s->root_depth,1,native(extent+2*padding));
        host=hostSlot.window;
        if(host)xcb_map_window(x.c,host);
        xcb_flush(x.c);
    }
    void releaseHost()
    {
        if(owner){auto a=R(xcb_get_selection_owner_reply_t,xcb_get_selection_owner_reply(x.c,xcb_get_selection_owner(x.c,selection),nullptr));
            if(a&&a->owner==host)xcb_set_selection_owner(x.c,XCB_NONE,selection,XCB_CURRENT_TIME);}
        owner=false;
        const auto previous=icons;
        for(auto w:previous)removeIcon(w,true);
        destroySlot(hostSlot);hostSlot={};host=0;
        xcb_flush(x.c);
    }
  public:
    Tray(X11 &connection, QWidget *parent = nullptr) : QWidget(parent), x(connection)
    {
        setAttribute(Qt::WA_TranslucentBackground);setAttribute(Qt::WA_NativeWindow);
        setAttribute(Qt::WA_NoSystemBackground);setAutoFillBackground(false);
        setFixedSize(1, extent + 2 * padding);
        argb=luvarek::dock::argbVisual(x.c,x.screen);
        createHost();hide();
        // Take the selection back once another tray has released it, or if it
        // was busy at startup. start() never steals it from a live owner.
        auto *retry = new QTimer(this);
        connect(retry, &QTimer::timeout, this, [this] {
            if (!owner)
                start();
            // The panel may have been restyled or laid out since the slots were painted.
            const QRgb now = panelPixel();
            if (now != slotColor && !iconSlots.isEmpty())
            {
                slotColor = now;
                paintBackground(hostSlot);
                for (const auto &slot : iconSlots)
                    paintBackground(slot);
                for (auto it = iconSlots.cbegin(); it != iconSlots.cend(); ++it)
                    xcb_clear_area(x.c, 1, it.key(), 0, 0, 0, 0); // let the icon redraw
                xcb_flush(x.c);
            }
        });
        retry->start(2000);
    }
    bool prepareTransfer(bool module)
    {
        if(moduleHost==module)return false;
        moduleHost=module;releaseHost();return true;
    }
    void finishTransfer()
    {
        createHost();layoutIcons();
        if(!start())std::cerr<<"Luvarek: XEmbed tray handover unavailable\n";
    }
    void setVertical(bool on){if(verticalTray==on)return;verticalTray=on;if(host)x.set(host,"_NET_SYSTEM_TRAY_ORIENTATION",XCB_ATOM_CARDINAL,{on?1u:0u});layoutIcons();}
    void setSpacing(int n){spacing=n;layoutIcons();}
    void setExtent(int size)
    {
        extent = size;
        layoutIcons();
        paintBackground(hostSlot);
        for (const auto &slot : iconSlots)paintBackground(slot);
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
        x.set(host, "_NET_SYSTEM_TRAY_ORIENTATION", XCB_ATOM_CARDINAL, {verticalTray?1u:0u});
        x.set(host, "_NET_SYSTEM_TRAY_VISUAL", XCB_ATOM_VISUALID, {hostSlot.visual});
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
                if (reinterpret_cast<xcb_selection_clear_event_t *>(ev)->selection == selection &&
                    reinterpret_cast<xcb_selection_clear_event_t *>(ev)->owner == host)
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
    ~Tray() override { releaseHost(); }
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
            if (e->atom == x.atom("_NET_WM_WINDOW_TYPE") || e->atom == x.atom("_LUVAREK_DESKLET") || e->atom == x.atom("_LUVAREK_DOCK_MODULE")) {
                readClientList(true);
                schedule();
                return;
            }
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
        else if (kind == XCB_DESTROY_NOTIFY)
        {
            auto *e = reinterpret_cast<xcb_destroy_notify_event_t *>(ev);
            if (windows.remove(e->window)) {
                order.removeAll(e->window);
                if (active == e->window) active = XCB_WINDOW_NONE;
                schedule();
            }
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
                // A stale root list may still contain a destroyed XID.
                auto attrs = R(xcb_get_window_attributes_reply_t,
                               xcb_get_window_attributes_reply(x.c, xcb_get_window_attributes(x.c,id), nullptr));
                if (!attrs) { windows.remove(id); continue; }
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
        // 0.1.6-dev16: never list the panel's own dock modules or desktop widgets.
        if (!x.prop(w.id, "_LUVAREK_DOCK_MODULE").empty() || !x.prop(w.id, "_LUVAREK_DESKLET").empty())
            return false;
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
// 0.1.4-19: Qt only shows tooltips over the active window (or with WA_AlwaysShowToolTips),
// and the panel never becomes active (Qt::WindowDoesNotAcceptFocus), so setToolTip()
// alone never appears. This button shows its own tooltip after a short rest and keeps it
// updated while the pointer stays on it. Used by the system monitor tray applet.
class HoverTipButton final : public QToolButton
{
  public:
    explicit HoverTipButton(QWidget *parent = nullptr) : QToolButton(parent)
    {
        rest.setSingleShot(true);
        rest.setInterval(500);
        connect(&rest, &QTimer::timeout, this, [this] { showTip(); });
    }
    // Refreshes an open tooltip with the current text (called when the text changes).
    void refreshTip()
    {
        if (shown && underMouse())
            showTip();
    }

  protected:
    void enterEvent(QEnterEvent *e) override
    {
        QToolButton::enterEvent(e);
        rest.start();
    }
    void leaveEvent(QEvent *e) override
    {
        QToolButton::leaveEvent(e);
        rest.stop();
        if (shown)
            QToolTip::hideText();
        shown = false;
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        rest.stop();
        if (shown)
            QToolTip::hideText();
        shown = false;
        QToolButton::mousePressEvent(e);
    }
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::ToolTip) // ours replaces Qt's, never both
            return true;
        return QToolButton::event(e);
    }

  private:
    QTimer rest;
    bool shown = false;
    void showTip()
    {
        if (toolTip().isEmpty() || !underMouse())
            return;
        QToolTip::showText(QCursor::pos(), toolTip(), this, rect());
        shown = true;
    }
};

// The same tooltip for widgets that are not a HoverTipButton (applets and clock).
class HoverTipFilter final : public QObject
{
  public:
    explicit HoverTipFilter(QWidget *w) : QObject(w), widget(w)
    {
        rest.setSingleShot(true);
        rest.setInterval(500);
        connect(&rest, &QTimer::timeout, this, [this] {
            if (widget->underMouse() && !widget->toolTip().isEmpty())
                QToolTip::showText(QCursor::pos(), widget->toolTip(), widget, widget->rect());
        });
    }
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::Enter)
            rest.start();
        else if (e->type() == QEvent::Leave || e->type() == QEvent::MouseButtonPress)
        {
            rest.stop();
            QToolTip::hideText();
        }
        return e->type() == QEvent::ToolTip; // ours replaces Qt's
    }

  private:
    QWidget *widget;
    QTimer rest;
};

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
        // 0.1.6-dev3: while magnified, the magnifier layer draws the icon and marks.
        if (luvarek::dockvisual::Magnifier::magnified(this))
            return;
        QToolButton::paintEvent(e);
        if (windowCount < 2 && !running)
            return;
        QPainter p(this);
        const int icon = iconSize().width();
        const int left = toolButtonStyle() == Qt::ToolButtonIconOnly ? (width() - icon) / 2 : 6;
        const int top = (height() - icon) / 2;
        paintMarks(p, QRectF(left, top, icon, icon), height() - 4.0);
    }

  public:
    // Window-count badge on the icon corner and running dot under it.
    void paintMarks(QPainter &p, const QRectF &icon, double dotY) const
    {
        if (windowCount < 2 && !running)
            return;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const auto accent = palette().color(QPalette::Highlight);
        if (windowCount >= 2)
        {
            QFont f = font();
            f.setPixelSize(std::max(8, int(icon.width()) / 3));
            f.setBold(true);
            p.setFont(f);
            const QString label = windowCount > 9 ? "9+" : QString::number(windowCount);
            const int h = f.pixelSize() + 4,
                      w = std::max(h, QFontMetrics(f).horizontalAdvance(label) + 6);
            const QRectF badge(icon.right() - w + 3, icon.top() - 2, w, h);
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
            p.drawEllipse(QPointF(icon.center().x(), dotY), 2.5, 2.5);
        }
        p.restore();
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
        p.setPen(property("essoraPanel").toBool() ? luvarek::paneltheme::foreground() : palette().color(QPalette::WindowText));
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

// 0.1.6-dev14: logout button icon. The one chosen in Config (Dock/LogoutIcon) when the file
// exists, otherwise Luvarek's own luvarek-logout.svg (installed next to the binaries).
static QIcon logoutIcon(const luvarek::DockSettings &dock)
{
    if (!dock.logoutIcon.isEmpty() && QFileInfo::exists(dock.logoutIcon)) return QIcon(dock.logoutIcon);
    return QIcon(QCoreApplication::applicationDirPath() + "/../share/icons/hicolor/scalable/apps/luvarek-logout.svg");
}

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
    bool playGenesis(bool preview=false);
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
    // 0.1.6-dev16: X events of the module windows being edited.
    bool handleX(xcb_generic_event_t *ev);
    void mediaChanged(); // dev30: a player started, stopped or changed track
    void closePreview()
    {
        hoverTimer.stop();
        if (preview)
            preview->hide();
        previewRefresh.stop();
        previewButton.clear();
        previewSource = {};
    }
    Tray *tray = nullptr;
    QScreen *screenRef;
    const bool primary;
    const int index;

  protected:
    void paintEvent(QPaintEvent *) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;

  private:
    PanelManager &mgr;
    X11 &x;
    QHBoxLayout *bar, *tasks, *launcherLayout;
    QPointer<luvarek::Genesis> genesis;
    bool freeDock() const;
    // 0.1.6-dev16: Modular Dock and free layout. Each module has its own ARGB dock window
    // (system, categories, open applications, tray), created once and never reparented.
    bool separateModules() const;
    QString disposition() const { return freeDock() ? QStringLiteral("free") : QStringLiteral("modular"); }
    luvarek::dock::ModuleWindow *moduleWin[4] = {nullptr, nullptr, nullptr, nullptr};
    int moduleThick[4] = {0, 0, 0, 0};      // thickness of each module (0: the panel height)
    luvarek::dock::Edge moduleEdge[4]{};
    bool moduleLocked[4] = {false, false, false, false};
    QRect freeRect[4];                       // free layout, relative to the screen
    QSize freeScreen[4];
    bool tasksEmpty = true, started = false;
    QWidget *moduleContent(int i) const;
    int moduleIndex(const luvarek::dock::ModuleWindow *m) const;
    int extentOf(int module) const;
    luvarek::dock::Edge modularEdge() const;
    bool moduleVertical(int i) const;
    void moduleDirections();
    int taskIcon() const;
    void ensureModuleWindows();
    void loadModuleStates();
    void layoutModules();
    void syncEditing();
    QRect constrainModule(luvarek::dock::ModuleWindow *m, QRect r, Qt::Edges edges);
    void moduleChanged(luvarek::dock::ModuleWindow *m, bool final);
    void moduleMenu(luvarek::dock::ModuleWindow *m, const QPoint &global);
    void rescaleModule(int module);
    void sizeMenuButton();
    void sizeTray();
    void setDockLocked(bool locked);
    QWidget *dockLeft=nullptr,*dockCenter=nullptr,*dockRight=nullptr,*dockTasks=nullptr;
    QHBoxLayout *dockLeftRow=nullptr,*dockCenterRow=nullptr,*dockRightRow=nullptr,*dockTasksRow=nullptr;
    QToolButton *dockMetrics=nullptr;
    QTimer dockMetricsTimer;
    monitor::Cpu dockPrevious;
    void refreshDockMetrics();
    luvarek::CategoryDock *categoryDock = nullptr;
    std::unique_ptr<QWidget> extraDock;
    luvarek::CategoryDock *extraCategories = nullptr;
    void configureDock();
    void positionExtraDock();
    // 0.1.6-dev3: macOS-style magnification of the icon row (launchers, icon-only
    // tasks and, in dock mode, the categories); works in panel and dock modes.
    luvarek::dockvisual::Magnifier *magnifier = nullptr;
    bool compositorSeen = false;
    bool magnifyWanted() const;
    void updateMagnifier();
    void applyMagnifyRoom();
    void reserveWindow(QWidget *window, bool atTop);
    QToolButton *menuButton;
    QWidget *taskHolder = nullptr, *workspaceStrip = nullptr, *workspaceBalance = nullptr;
    QHBoxLayout *workspaceLayout = nullptr;
    QList<QToolButton *> workspaceButtons;
    QString appliedPanelStyle;
    bool dockGlass=false;
    QTimer dockCompositorWatch;
    void refreshWorkspaceStrip(int count, int current, bool empty);
    luvarek::BatteryApplet *battery = nullptr;
        luvarek::VolumeApplet *volume = nullptr;
    HoverTipButton *systemMonitor = nullptr;
    QTimer *monitorTimer = nullptr;
    monitor::Cpu monitorPrevious;
    luvarek::monitor::TraySummary monitorSummary;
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
    // 0.1.4-18: tooltip and status icon of Essora Storage Monitor (CPU, RAM and CPU
    // temperature with colours, free space of every mounted drive, disk health from the
    // last root reading of the system monitor). The panel never asks for privileges.
    void updateSystemMonitor()
    {
        auto now = monitor::cpu();
        auto v = monitor::percent(monitorPrevious, now);
        monitorPrevious = now;
        monitorSummary.refresh(v);
        systemMonitor->setIcon(QIcon(QCoreApplication::applicationDirPath() + "/../share/luvarek/storage-status/essora-storage-" +
                                     monitorSummary.iconState() + ".svg"));
        systemMonitor->setToolTip(monitorSummary.tooltip());
        systemMonitor->refreshTip(); // 0.1.4-19: live values while the tooltip is open
    }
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
    QPointer<TaskButton> previewButton;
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
        // Atomic QSettings writes can replace the watched inode. Re-arm both paths
        // on every reload; coalesce directory/file events and explicit IPC requests.
        configReload.setSingleShot(true);
        configReload.setInterval(100);
        QObject::connect(&configReload, &QTimer::timeout, qApp, [this] { reloadConfig(); });
        auto reload = [this] { scheduleConfigReload(); };
        QObject::connect(&configWatch, &QFileSystemWatcher::directoryChanged, reload);
        QObject::connect(&configWatch, &QFileSystemWatcher::fileChanged, reload);
        watchConfigFiles();
    }
    void scheduleConfigReload(bool force = false)
    {
        forceConfigReload = forceConfigReload || force;
        if (reloadingConfig) { configReloadQueued = true; return; }
        // Keep a bounded debounce even if another process writes frequently.
        if (!configReload.isActive() && !reloadingConfig)
            configReload.start();
    }
    void watchConfigFiles()
    {
        for (const auto &file : {QStringLiteral("/panel.conf"), QStringLiteral("/desktop.conf")})
        {
            const auto path = luvarek::configDir() + file;
            if (QFileInfo::exists(path) && !configWatch.files().contains(path))
                configWatch.addPath(path);
        }
    }
    void reloadConfig()
    {
        if (reloadingConfig) { scheduleConfigReload(); return; }
        reloadingConfig = true;
        const bool force = std::exchange(forceConfigReload, false);
        watchConfigFiles();
        luvarek::applyUserAppearance();
        const bool iconsChanged = lastIconTheme != QIcon::themeName();
        if (iconsChanged)
        {
            lastIconTheme = QIcon::themeName();
            for (auto it = model.windows.begin(); it != model.windows.end(); ++it)
                it->iconDirty = true;
        }
        const auto next = luvarek::PanelSettings::read();
        if (next != cfg || force)
        {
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
        }
        else if (iconsChanged)
        {
            for (auto &p : panels) p->restyle();
            refreshAll();
        }
        reloadingConfig = false;
        // Catch writes arriving while Qt synchronizes the windows, without nesting
        // a second applyConfig() in the first one.
        if (std::exchange(configReloadQueued, false) || forceConfigReload)
            scheduleConfigReload();
    }
        ~PanelManager()
    {
        notifier->setEnabled(false);
        genesisStartup.stop();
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
        if (!overview->isOpen())
        {
            QSettings effects(luvarek::configDir() + "/desktop.conf", QSettings::IniFormat);
            overview->panoramaEnabled = bool(luvarek::effects::normalize(luvarek::effects::read(effects))&luvarek::effects::Panorama);
            overview->panoramaDuration = effects.value("Compositor/PanoramaDuration", 220).toInt();
        }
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
            if (overview->panoramaEnabled)
            {
                const auto it = model.windows.constFind(id);
                if (it == model.windows.cend() || it->hidden ||
                    (!it->sticky && it->desktop != model.current))
                    return thumbs->cached(id);
            }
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
        const QString socket = qEnvironmentVariable("LUVAREK_PANEL_SOCKET");
        const QString marker = socket + ".genesis";
        if (!socket.isEmpty() && !QFile::exists(marker) && cfg.dock.genesis && cfg.dock.animate && cfg.dock.mode != "panel") {
            genesisWait.start();
            QObject::connect(&genesisStartup, &QTimer::timeout, [this, marker] {
                if (QFile::exists(marker) || !cfg.dock.genesis || !cfg.dock.animate || cfg.dock.mode == "panel" || genesisWait.elapsed() > 12000) {
                    genesisStartup.stop(); return;
                }
                // Do not consume the session marker until a real animation starts.
                // The compositor and its theme-aware dock surfaces may not be ready at 850 ms.
                if (playGenesis(false)) {
                    QFile once(marker); once.open(QIODevice::WriteOnly | QIODevice::NewOnly);
                    genesisStartup.stop();
                } else genesisStartup.setInterval(250);
            });
            genesisStartup.start(850);
        }
    }
    bool playGenesis(bool preview) {
        bool played = false;
        for (auto &p : panels) if (p->playGenesis(preview)) played = true;
        return played;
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
            // 0.1.6-dev16: input of the dock modules being moved or resized.
            if (std::any_of(panels.begin(), panels.end(), [ev](const auto &p) { return p->handleX(ev); }))
            {
                std::free(ev);
                continue;
            }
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
    QTimer drain, safety, configReload, genesisStartup;
    QElapsedTimer genesisWait;
    bool reloadingConfig = false, forceConfigReload = false, configReloadQueued = false;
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
    setAttribute(Qt::WA_TranslucentBackground);
    setAutoFillBackground(false);
    setAcceptDrops(true);
    magnifier = new luvarek::dockvisual::Magnifier(this);
    magnifier->decorate = [](QToolButton *b, QPainter &p, const QRectF &icon, const QRectF &slot)
    {
        if (auto *task = dynamic_cast<TaskButton *>(b))
            task->paintMarks(p, icon, slot.bottom() - 4.0);
    };
    dockCompositorWatch.setInterval(1200);
    // The compositor can start, stop or crash at any time: glass and magnification follow it.
    connect(&dockCompositorWatch,&QTimer::timeout,this,[this]{
        const bool present=luvarek::dockvisual::composited();
        if(present!=compositorSeen){applyConfig();refresh();}
    });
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
    setObjectName("luvarekPanel");
    setAttribute(Qt::WA_StyledBackground, false);
    menuButton = new QToolButton;
    flat(menuButton, "menu");
    menuButton->setText("LUVAREK");
    menuButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    menuButton->setToolTip(m::tr("menu"));
    bar->addWidget(menuButton);
    QObject::connect(menuButton, &QToolButton::clicked, this, [this] { if(mgr.cfg.dock.mode=="dock" && !mgr.cfg.dock.menu) QProcess::startDetached(luvarek::sibling("luvarek-logout"), {}); else openMenu(); });
    launcherBox = new QWidget;
    launcherLayout = new QHBoxLayout(launcherBox);
    launcherLayout->setContentsMargins(0, 0, 0, 0);
    launcherLayout->setSpacing(2);
    bar->addWidget(launcherBox);
    taskBox = new QWidget;
    taskBox->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *taskRow = new QHBoxLayout(taskBox);
    taskRow->setContentsMargins(0, 0, 0, 0);
    taskRow->setSpacing(3);
    taskHolder = new QWidget(taskBox);
    taskHolder->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    tasks = new QHBoxLayout(taskHolder);
    tasks->setContentsMargins(0, 0, 0, 0);
    tasks->setSpacing(0);
    taskRow->addWidget(taskHolder, 1);
    workspaceStrip = new QWidget(taskBox);
    workspaceLayout = new QHBoxLayout(workspaceStrip);
    workspaceLayout->setContentsMargins(0, 0, 0, 0);
    workspaceLayout->setSpacing(4);
    taskRow->addWidget(workspaceStrip);
    workspaceBalance = new QWidget(taskBox);
    workspaceBalance->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    taskRow->addWidget(workspaceBalance, 1);
    workspaceStrip->hide();
    workspaceBalance->hide();
    bar->addWidget(taskBox, 1);
    if (primary)
    {
        trayBox = new QWidget;
        trayBox->setAttribute(Qt::WA_TranslucentBackground);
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
        systemMonitor = new HoverTipButton(trayBox);
        systemMonitor->setIcon(QIcon(QCoreApplication::applicationDirPath()+"/../share/luvarek/storage-status/essora-storage-unknown.svg"));
        systemMonitor->setText(QString());
        systemMonitor->setToolButtonStyle(Qt::ToolButtonIconOnly);
        systemMonitor->setToolTip(luvarek::ltr("Luvarek System Monitor"));
        systemMonitor->hide();
        trayLayout->addWidget(systemMonitor, 0, Qt::AlignVCenter);
        monitorTimer = new QTimer(systemMonitor);
        monitorTimer->setInterval(2000);
        connect(monitorTimer, &QTimer::timeout, systemMonitor, [this]{ updateSystemMonitor(); });
        connect(systemMonitor,&QToolButton::clicked,systemMonitor,[]{QProcess::startDetached(luvarek::sibling("luvarek-system-monitor"),{});});
        bar->addWidget(trayBox);
    }
    clock = new ClockButton;
    for (QWidget *w : {static_cast<QWidget *>(clipboard), static_cast<QWidget *>(keyboard),
                       static_cast<QWidget *>(volume), static_cast<QWidget *>(battery),
                       static_cast<QWidget *>(clock)})
        if (w)
            w->installEventFilter(new HoverTipFilter(w));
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
    auto module=[this](const char *name,QHBoxLayout *&row){auto *w=new QWidget(this);w->setObjectName(name);row=new QHBoxLayout(w);row->setContentsMargins(7,2,7,2);row->setSpacing(5);w->hide();return w;};
    dockLeft=module("dockLeft",dockLeftRow);dockCenter=module("dockCenter",dockCenterRow);dockRight=module("dockRight",dockRightRow);dockTasks=module("dockTasks",dockTasksRow);
    dockMetrics=new QToolButton(dockLeft);flat(dockMetrics,"metrics");dockMetrics->setToolButtonStyle(Qt::ToolButtonTextOnly);
    connect(dockMetrics,&QToolButton::clicked,this,[]{QProcess::startDetached(luvarek::sibling("luvarek-system-monitor"),{});});
    dockMetricsTimer.setInterval(2000);connect(&dockMetricsTimer,&QTimer::timeout,this,[this]{refreshDockMetrics();});
    applyConfig();
    auto w = xcb_window_t(winId());
    QGuiApplication::sync();
    x.set(w, "_NET_WM_WINDOW_TYPE", XCB_ATOM_ATOM, {x.atom("_NET_WM_WINDOW_TYPE_DOCK")});
    x.set(w, "_NET_WM_DESKTOP", XCB_ATOM_CARDINAL, {0xffffffffu});
    reserve();
    started = true;
    // 0.1.6-dev16: in the Modular Dock and the free layout the modules are the dock.
    if (separateModules())
        layoutModules();
    else
        show();
    QTimer::singleShot(0, this, [this] { reserve(); });
    QObject::connect(screen, &QScreen::geometryChanged, this,
                     [this]
                     {
                         delete genesis.data();
                         if(mgr.cfg.dock.mode!="panel")configureDock();
                         position();
                         QTimer::singleShot(0, this, [this] { reserve(); });
                     });
    clock->refresh();
    scheduleClock();
}
Panel::~Panel()
{
    delete genesis.data();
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
    b->setFixedHeight(height - (mgr.cfg.dock.mode=="dock" ? 6 : mgr.cfg.style == "essora" ? 8 : 4));
    const bool framedTray = mgr.cfg.dock.mode!="dock" && mgr.cfg.style == "essora" &&
                            b->property("panelRole").toString() == QStringLiteral("tray");
    if (auto *tool = qobject_cast<QToolButton *>(b))
        tool->setAutoRaise(!framedTray);
    if (auto *push = qobject_cast<QPushButton *>(b))
        push->setFlat(true);
    // Dynamic stylesheet selectors must be refreshed after assigning tray roles.
    if (b->property("panelRole").toString() == QStringLiteral("tray")) {
        b->style()->unpolish(b);
        b->style()->polish(b);
        b->update();
    }
}
void Panel::taskPresentation(QToolButton *b)
{
    const auto &cfg = mgr.cfg;
    flat(b, "task");
    const int icon = taskIcon(); // 0.1.6-dev16: follows the module thickness
    b->setIconSize(QSize(icon, icon));
    const bool only = cfg.dock.mode=="dock" || cfg.taskMode == "icon";
    b->setToolButtonStyle(only ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    b->setMinimumWidth(0);
    b->setMaximumWidth(only ? icon + 16 : 210);
    if (only)
        b->setFixedWidth(icon + 16);
    if(moduleVertical(2))b->setFixedHeight(icon+12);
    b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
}
void Panel::configureDock()
{
    const auto &cfg=mgr.cfg;
    const int extent=std::max(24,extentOf(1)-8);
    if(cfg.dock.mode=="dock"){
        if(!categoryDock){
            categoryDock=new luvarek::CategoryDock(this);
            categoryDock->shareMagnifier(separateModules()?nullptr:magnifier); // one row with the launchers and tasks
            categoryDock->buttonsChanged=[this]{updateMagnifier();};
        }
        // 0.1.6-dev16: in its own window the category strip magnifies itself.
        categoryDock->shareMagnifier(separateModules()?nullptr:magnifier);
        auto options=cfg.dock;if(separateModules()&&!options.appearance[1].magnify)options.zoom=100;if(separateModules()&&!options.locked){options.animate=false;options.typeToSearch=false;}
        const auto e=freeDock()?moduleEdge[1]:modularEdge();
        const int side=moduleVertical(1)?(e==luvarek::dock::Edge::Left?-1:1):0;
        const int cross=separateModules()?std::max(24,extentOf(1)-4):0;
        const int cell=freeDock()&&cross>=2*std::max(24,height-8)+8?std::max(24,height-8):extent;
        const auto area=screenRef->geometry();
        categoryDock->configure(options,cell,std::max(80,(side?area.height():area.width())*cfg.width/100/3),(separateModules()&&e!=luvarek::dock::Edge::None)?e==luvarek::dock::Edge::Top:top,side,cross);
    }else if(categoryDock){
        auto *old=std::exchange(categoryDock,nullptr);
        magnifier->reset();
        bar->removeWidget(old);
        old->hide();
        delete old;
    }
    if(cfg.dock.mode!="both" || !primary){extraCategories=nullptr;extraDock.reset();return;}
    if(!extraDock){
        extraDock=std::make_unique<QWidget>(nullptr,Qt::Window|Qt::FramelessWindowHint|Qt::WindowDoesNotAcceptFocus);
        extraDock->setAttribute(Qt::WA_X11NetWmWindowTypeDock);extraDock->setAttribute(Qt::WA_ShowWithoutActivating);
        extraDock->setScreen(screenRef);extraDock->setWindowTitle("Luvarek Dock");extraDock->setObjectName("luvarekCategoryDock");
        extraDock->setAttribute(Qt::WA_TranslucentBackground);
        extraDock->setAttribute(Qt::WA_StyledBackground);extraDock->setAutoFillBackground(false);
        extraDock->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(extraDock.get(),&QWidget::customContextMenuRequested,this,[this](const QPoint &p){QMenu menu;menu.addAction(luvarek::ltr("Configure panel"),[]{QProcess::startDetached(luvarek::sibling("luvarek-config"),{"--page","panel"});});menu.exec(extraDock->mapToGlobal(p));});
        auto *layout=new QHBoxLayout(extraDock.get());layout->setContentsMargins(8,5,8,5);
        auto *logout=new QToolButton(extraDock.get());logout->setObjectName("extraDockLogout");logout->setAutoRaise(true);logout->setIcon(logoutIcon(cfg.dock)); /* 0.1.6-dev14: the same icon as the dock's logout button */ logout->setToolTip(luvarek::ltr("Log out"));connect(logout,&QToolButton::clicked,this,[]{QProcess::startDetached(luvarek::sibling("luvarek-logout"),{});});layout->addWidget(logout);
        extraCategories=new luvarek::CategoryDock(extraDock.get());layout->addWidget(extraCategories);
        extraCategories->extentChanged=[this]{QTimer::singleShot(0,this,[this]{if(extraDock){positionExtraDock();reserve();}});};
    }
    if(auto *logout=extraDock->findChild<QToolButton *>("extraDockLogout")) logout->setVisible(!cfg.dock.menu);
    extraDock->setStyleSheet(luvarek::dockvisual::glassStyle("luvarekCategoryDock",QApplication::palette(),dockGlass));
    extraCategories->configure(cfg.dock,extent,std::max(80,screenRef->geometry().width()-48),!top);
    // 0.1.6-dev14: the logout button as large as the category icons next to it (it was 16 px).
    if(auto *logout=extraDock->findChild<QToolButton *>("extraDockLogout")){const int base=std::max(12,extent-8);logout->setIconSize(QSize(base,base));logout->setFixedSize(extent+4,extent);logout->setIcon(logoutIcon(cfg.dock));}
    {   // the zoomed ends stay on the dock glass
        const int room=extraCategories->magnifies()?luvarek::dockvisual::Magnifier::edgeRoom(std::max(12,std::max(16,extent)-8),cfg.dock.zoom):0;
        extraCategories->setEdgeRoom(room,room);
    }
    positionExtraDock();
    auto w=xcb_window_t(extraDock->winId());
    QGuiApplication::sync();x.set(w,"_NET_WM_WINDOW_TYPE",XCB_ATOM_ATOM,{x.atom("_NET_WM_WINDOW_TYPE_DOCK")});x.set(w,"_NET_WM_DESKTOP",XCB_ATOM_CARDINAL,{0xffffffffu});extraDock->show();
}
void Panel::positionExtraDock()
{
    if(!extraDock||!extraCategories)return;
    const auto r=screenRef->geometry();
    extraDock->setFixedSize(extraCategories->width()+16+(mgr.cfg.dock.menu?0:40),extraCategories->height()+10);
    extraDock->move(r.center().x()-extraDock->width()/2,top?r.bottom()-extraDock->height()-7:r.top()+8);
    if(dockGlass)extraDock->clearMask();else {QPainterPath path;path.addRoundedRect(QRectF(extraDock->rect()),14,14);extraDock->setMask(QRegion(path.toFillPolygon().toPolygon()));}
}
bool Panel::freeDock() const
{
    return mgr.cfg.dock.mode=="dock" && mgr.cfg.dock.presentation=="free";
}
// ---------------------------------------------------------------------------------------
// 0.1.6-dev16: Modular Dock and free layout, one ARGB dock window per module.
// ---------------------------------------------------------------------------------------
namespace {
constexpr const char *kModuleIds[4] = {"system", "categories", "tasks", "tray"};
constexpr int kMinThickness = 28, kMaxThickness = 160;
} // namespace
bool Panel::separateModules() const
{
    return mgr.cfg.dock.mode == "dock" && mgr.cfg.dock.presentation != "complete";
}
QWidget *Panel::moduleContent(int i) const
{
    switch (i)
    {
    case 0: return dockLeft;
    case 1: return dockCenter;
    case 2: return dockTasks;
    default: return dockRight;
    }
}
int Panel::moduleIndex(const luvarek::dock::ModuleWindow *m) const
{
    for (int i = 0; i < 4; ++i)
        if (moduleWin[i] == m)
            return i;
    return -1;
}
luvarek::dock::Edge Panel::modularEdge() const
{
    using luvarek::dock::Edge;
    const auto e=mgr.cfg.dock.modularEdge;
    if(e=="left")return Edge::Left;if(e=="right")return Edge::Right;
    if(e=="top")return Edge::Top;if(e=="bottom")return Edge::Bottom;
    return top?Edge::Top:Edge::Bottom;
}
bool Panel::moduleVertical(int i) const
{
    return separateModules() && luvarek::dock::vertical(freeDock()?moduleEdge[i]:modularEdge());
}
void Panel::moduleDirections()
{
    auto direction=[](bool v){return v?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight;};
    for(int i=0;i<4;++i){auto *l=qobject_cast<QBoxLayout*>(moduleContent(i)->layout());const bool v=moduleVertical(i);l->setDirection(direction(v));l->setContentsMargins(v?2:7,v?7:2,v?2:7,v?7:2);}
    workspaceLayout->setDirection(direction(moduleVertical(0)));
    const bool vt=moduleVertical(2);
    auto *taskRow=qobject_cast<QBoxLayout*>(taskBox->layout());
    if(taskRow->direction()!=direction(vt)){taskBox->setMinimumSize(0,0);taskBox->setMaximumSize(QWIDGETSIZE_MAX,QWIDGETSIZE_MAX);}
    taskRow->setDirection(direction(vt));tasks->setDirection(direction(vt));
    for(auto *l:desktopLayouts)l->setDirection(direction(vt));
    if(trayBox){const bool v=moduleVertical(3);qobject_cast<QBoxLayout*>(trayBox->layout())->setDirection(direction(v));
        auto *tr=qobject_cast<QBoxLayout*>(trayBox->layout());
        statusTray->setVertical(v);for(int j=0;j<tr->count();++j)tr->itemAt(j)->setAlignment(v?Qt::AlignHCenter:Qt::AlignVCenter);
        tray->setVertical(v);}
}
int Panel::extentOf(int module) const
{
    return separateModules() && module >= 0 && module < 4 && moduleThick[module] > 0 ? moduleThick[module] : height;
}
int Panel::taskIcon() const
{
    const auto &cfg = mgr.cfg;
    if (!separateModules())
        return cfg.icons;
    return std::clamp(int(std::lround(cfg.icons * double(extentOf(2)) / std::max(1, height))), 12, 128);
}
void Panel::ensureModuleWindows()
{
    for (int i = 0; i < 4; ++i)
    {
        if (moduleWin[i])
            continue;
        auto *m = new luvarek::dock::ModuleWindow(QString::fromLatin1(kModuleIds[i]), this, x.c,
                                                  [this](const char *n) { return x.atom(n); });
        m->setScreen(screenRef);
        m->constrain = [this](luvarek::dock::ModuleWindow *w, const QRect &r, Qt::Edges e) { return constrainModule(w, r, e); };
        m->changed = [this](luvarek::dock::ModuleWindow *w, bool final) { moduleChanged(w, final); };
        m->menuRequested = [this](luvarek::dock::ModuleWindow *w, const QPoint &at) { moduleMenu(w, at); };
        moduleWin[i] = m;
    }
}
void Panel::loadModuleStates()
{
    for (int i = 0; i < 4; ++i)
    {
        moduleThick[i] = 50;
        moduleEdge[i] = luvarek::dock::Edge::None;
        moduleLocked[i] = false;
        freeRect[i] = QRect();
        freeScreen[i] = QSize();
    }
    if (!separateModules())
        return;
    for (int i = 0; i < 4; ++i)
    {
        const auto st = luvarek::dock::loadState(disposition(), screenRef->name(), QString::fromLatin1(kModuleIds[i]));
        moduleLocked[i] = st.locked;
        if (!st.valid) {
            if(freeDock()) moduleEdge[i]=top?luvarek::dock::Edge::Top:luvarek::dock::Edge::Bottom;
            continue;
        }
        if(freeDock())moduleEdge[i]=st.edgeSaved?st.edge:luvarek::dock::anchoredEdge(st.rect,QRect(QPoint(),st.screen));
        moduleThick[i] = std::clamp(freeDock()&&moduleVertical(i)?st.rect.width():st.rect.height(), kMinThickness, kMaxThickness);
        if (freeDock())
        {
            freeRect[i] = st.rect;
            freeScreen[i] = st.screen;
        }
    }
}
// Places the module windows: Modular, in the canonical order (system, categories, open
// applications, tray) centred on the panel's edge; free, where the user left them, or in
// that same row the first time. Only what changed is written to the X server.
void Panel::layoutModules()
{
    if (!separateModules() || !moduleWin[0])
        return;
    using namespace luvarek::dock;
    const auto &cfg = mgr.cfg;
    const auto &d = cfg.dock;
    const bool free = freeDock();
    const QRect area = screenRef->geometry();
    const int inset = 8;
    const bool want[4] = {d.left != "hidden", true, cfg.tasks, d.tray != "hidden" && (trayBox || cfg.clock)};
    const bool hideEmpty = cfg.tasks && tasksEmpty && d.tasksWhenEmpty == "hide";
    // Reserve the position even when the task module is empty. Both layouts remain stable.
    auto inRow = [&](int i) { return want[i]; };
    // Make newly populated contents visible before measuring their layout hints.
    if (want[2] && !hideEmpty) moduleWin[2]->setPlaceholder(false);
    // Fonts and icon sizes changed by a resize reach the layouts first.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    QSize natural[4];
    for (int i = 0; i < 4; ++i)
    {
        auto *c = moduleContent(i);
        if (c->layout())
            c->layout()->activate();
        const auto hint=c->sizeHint().expandedTo(c->minimumSizeHint());
        natural[i] = moduleVertical(i)?QSize(std::max(extentOf(i),hint.width()),std::max(24,hint.height())):
            QSize(std::max(24,hint.width()),std::max(extentOf(i),hint.height()));
    }
    const Edge dockEdge=free?(top?Edge::Top:Edge::Bottom):modularEdge();
    const bool column=vertical(dockEdge);
    std::array<int,4> minimum{};
    for(int i=0;i<4;++i) minimum[i]=want[i] && (i!=2 || !hideEmpty)?(column?natural[i].height():natural[i].width()):0;
    const auto positions=factorySlots(column?area.height():area.width(),minimum);
    QRect row[4];
    for(int i=0;i<4;++i){
        const auto slot=positions[i];
        row[i]=column?QRect(dockEdge==Edge::Left?area.left()+inset:area.right()-inset-natural[i].width()+1,area.top()+slot.start,natural[i].width(),std::max(1,slot.length)):
            QRect(area.left()+slot.start,dockEdge==Edge::Top?area.top()+inset:area.bottom()-inset-natural[i].height()+1,std::max(1,slot.length),natural[i].height());
    }
    for (int i = 0; i < 4; ++i)
    {
        auto *m = moduleWin[i];
        if (!inRow(i))
        {
            if (m->isVisible())m->hide();
            m->updateStrut();
            continue;
        }
        if (m->dragging())
            continue; // never fight the pointer
        QRect r = row[i];
        if (free && freeRect[i].isValid())
        {
            r = relocate(freeRect[i], freeScreen[i], area, inset,moduleEdge[i]);
            const Edge edge=moduleEdge[i];
            const int bottom=r.bottom(),right=r.right();
            if(moduleVertical(i)) {r.setWidth(natural[i].width());r.setHeight(natural[i].height());}
            else {r.setWidth(std::max(r.width(),natural[i].width()));r.setHeight(natural[i].height());}
            if(edge==Edge::Bottom)r.moveBottom(bottom);
            if(edge==Edge::Right)r.moveRight(right);
            r.moveLeft(std::clamp(r.left(), area.left(), std::max(area.left(), area.right() - r.width() + 1)));
            r.moveTop(std::clamp(r.top(), area.top(), std::max(area.top(), area.bottom() - r.height() + 1)));
        }
        const bool placeholder=i == 2 && hideEmpty;
        m->setPlaceholder(placeholder);
        const bool moved = m->geometry() != r || !m->isVisible();
        if (m->geometry() != r)
            m->setGeometry(r);
        const Edge e = free ? moduleEdge[i] : dockEdge;
        m->setRole(free && e == Edge::None, e);
        // Do not leave a composited snapshot of an empty task window on screen.
        // Its geometry is retained and it can still be edited when unlocked.
        if (placeholder && d.locked) {
            m->setEditing(false,{},false,false);
            if(m->isVisible())m->hide();
        } else if (!m->isVisible())m->show();
        m->updateStrut();
        if (moved && mgr.trace)
            mgr.traceLine(QString("LUVAREK_DOCK_MODULE panel=%1 id=%2 x=%3 y=%4 w=%5 h=%6 role=%7 placeholder=%8")
                              .arg(index).arg(m->id()).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())
                              .arg(m->isWidgetRole() ? "widget" : e == Edge::Top ? "dock-top" : e==Edge::Left?"dock-left":e==Edge::Right?"dock-right":"dock-bottom")
                              .arg(m->placeholder() ? 1 : 0));
    }
    for(int i=0;i<4;++i) {
        Qt::Edges seams;
        auto *m=moduleWin[i];
        if(!free && m->isVisible() && !m->placeholder()) for(int j=0;j<4;++j) {
            auto *other=moduleWin[j];
            if(j==i || !other->isVisible() || other->placeholder())continue;
            const auto a=m->geometry(), b=other->geometry();
            if(!column && a.top()<=b.bottom() && b.top()<=a.bottom()) {
                if(b.left()>=a.right() && b.left()-a.right()<=3)seams|=Qt::RightEdge;
                if(a.left()>=b.right() && a.left()-b.right()<=3)seams|=Qt::LeftEdge;
            } else if(column && a.left()<=b.right() && b.left()<=a.right()) {
                if(b.top()>=a.bottom() && b.top()-a.bottom()<=3)seams|=Qt::BottomEdge;
                if(a.top()>=b.bottom() && a.top()-b.bottom()<=3)seams|=Qt::TopEdge;
            }
        }
        m->setSeamEdges(seams);
    }
    syncEditing();
    if(mgr.trace && categoryDock && !categoryDock->buttons().isEmpty()) {
        const auto *b=categoryDock->buttons().last();
        const auto pt=b->mapToGlobal(b->rect().center());
        mgr.traceLine(QString("LUVAREK_DOCK_CATEGORY_LAST panel=%1 x=%2 y=%3").arg(index).arg(pt.x()).arg(pt.y()));
    }
}
void Panel::syncEditing()
{
    const bool on = separateModules() && !mgr.cfg.dock.locked;
    const Qt::Edges all = Qt::LeftEdge | Qt::RightEdge | Qt::TopEdge | Qt::BottomEdge;
    for (int i = 0; i < 4; ++i)
        if (auto *m = moduleWin[i])
            // Modular: aligned automatically, only the thickness changes (inner side).
            m->setEditing(on && m->isVisible(), freeDock()?all:modularEdge()==luvarek::dock::Edge::Left?Qt::RightEdge:modularEdge()==luvarek::dock::Edge::Right?Qt::LeftEdge:modularEdge()==luvarek::dock::Edge::Top?Qt::BottomEdge:Qt::TopEdge,freeDock(),moduleLocked[i]);
}
QRect Panel::constrainModule(luvarek::dock::ModuleWindow *m, QRect r, Qt::Edges edges)
{
    const QRect area = screenRef->geometry();
    const int i = moduleIndex(m);
    if (!edges)
    {
        QList<QRect> others;
        for (auto *o : moduleWin)
            if (o && o != m && o->isVisible())
                others << o->geometry();
        const auto s = luvarek::dock::snapMove(r, area, others);
        m->setSnapped(s.snappedX || s.snappedY);
        return s.rect;
    }
    const QRect g = m->geometry();
    if(moduleVertical(i)){
        const int w=std::clamp(r.width(),kMinThickness,kMaxThickness);
        if(edges&Qt::LeftEdge)r.setLeft(r.right()-w+1);else if(edges&Qt::RightEdge)r.setRight(r.left()+w-1);else {r.setLeft(g.left());r.setWidth(g.width());}
        const int minimum=std::max(24,moduleContent(i)->minimumSizeHint().height());
        if(r.height()<minimum){if(edges&Qt::TopEdge)r.setTop(r.bottom()-minimum+1);else r.setBottom(r.top()+minimum-1);}
        if(freeDock()){auto s=luvarek::dock::snapResize(r,edges,area);m->setSnapped(s.snappedX||s.snappedY);r=s.rect;}
        return r.intersected(area);
    }
    const int h = std::clamp(r.height(), kMinThickness, kMaxThickness);
    if (edges & Qt::TopEdge)
        r.setTop(r.bottom() - h + 1);
    else if (edges & Qt::BottomEdge)
        r.setBottom(r.top() + h - 1);
    else
    {
        r.setTop(g.top());
        r.setHeight(g.height());
    }
    // Never narrower than the contents at the new size.
    const int minimum = std::max(24, int(std::lround(moduleContent(std::max(0, i))->minimumSizeHint().width() *
                                                     double(r.height()) / std::max(1, g.height()))));
    if (r.width() < minimum)
    {
        if (edges & Qt::LeftEdge)
            r.setLeft(r.right() - minimum + 1);
        else
            r.setRight(r.left() + minimum - 1);
    }
    if (freeDock())
    {
        const auto s = luvarek::dock::snapResize(r, edges, area);
        m->setSnapped(s.snappedX || s.snappedY);
        r = s.rect;
    }
    return r.intersected(area);
}
void Panel::moduleChanged(luvarek::dock::ModuleWindow *m, bool final)
{
    const int i = moduleIndex(m);
    if (i < 0)
        return;
    const QRect area = screenRef->geometry();
    QRect g = m->geometry();
    const bool oldVertical=moduleVertical(i);
    const auto oldEdge=moduleEdge[i];
    const int thick=std::clamp(oldVertical?g.width():g.height(),kMinThickness,kMaxThickness);
    if(final&&freeDock()){
        using namespace luvarek::dock;
        const Edge e=anchoredEdge(g,area);moduleEdge[i]=e;
        if(oldVertical!=moduleVertical(i)){
            const int right=g.right(),bottom=g.bottom();g.setSize(g.size().transposed());
            if(e==Edge::Right)g.moveRight(right);if(e==Edge::Bottom)g.moveBottom(bottom);
            g.moveLeft(std::clamp(g.left(),area.left(),std::max(area.left(),area.right()-g.width()+1)));
            g.moveTop(std::clamp(g.top(),area.top(),std::max(area.top(),area.bottom()-g.height()+1)));
        }
        freeRect[i]=g.translated(-area.topLeft());freeScreen[i]=area.size();
        if(oldVertical!=moduleVertical(i)){moduleDirections();moduleThick[i]=thick;rescaleModule(i);}
        else if(i==1&&oldEdge!=e)configureDock();
    }
    if (thick != extentOf(i))
    {
        moduleThick[i] = thick;
        rescaleModule(i);
    }
    if (!final)
        return;
    if (freeDock())
    {
        freeRect[i] = g.translated(-area.topLeft());
        freeScreen[i] = area.size();
    }
    if (freeDock()) for (int k=0;k<4;++k) {
        if (!freeRect[k].isValid() && moduleWin[k] && (moduleWin[k]->isVisible() || moduleWin[k]->placeholder())) {
            freeRect[k]=moduleWin[k]->geometry().translated(-area.topLeft());
            freeScreen[k]=area.size();
        }
    }
    // The free layout is saved whole the first time, so the modules never edited keep
    // their place too.
    for (int k = 0; k < 4; ++k)
    {
        if (k != i && (!freeDock() || !freeRect[k].isValid()))
            continue;
        luvarek::dock::State st;
        st.rect = freeDock() ? freeRect[k] : QRect(0, 0, moduleVertical(i)?g.height():g.width(), thick);
        st.screen = freeDock() ? freeScreen[k] : area.size();
        st.locked = moduleLocked[k];st.edgeSaved=freeDock();st.edge=moduleEdge[k];
        st.valid = true;
        luvarek::dock::saveState(disposition(), screenRef->name(), QString::fromLatin1(kModuleIds[k]), st);
    }
    layoutModules();
    updateMagnifier();
    if (mgr.trace)
        mgr.traceLine(QString("LUVAREK_DOCK_SAVED panel=%1 id=%2 x=%3 y=%4 w=%5 h=%6")
                          .arg(index).arg(m->id()).arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height()));
}
void Panel::rescaleModule(int module)
{
    switch (module)
    {
    case 0:
        sizeMenuButton();
        refreshWorkspaceStrip(int(mgr.model.count), int(mgr.model.current), groupButtons.isEmpty());
        if (dockMetrics->isVisibleTo(dockLeft))
            refreshDockMetrics();
        break;
    case 1:
        configureDock();
        break;
    case 2:
        for (auto *b : groupButtons)
            taskPresentation(b);
        refresh();
        break;
    default:
        sizeTray();
        break;
    }
    if (auto *l = moduleContent(module)->layout())
        l->activate();
    updateMagnifier();
}
void Panel::sizeMenuButton()
{
    const auto &cfg = mgr.cfg;
    int size = cfg.menuSize;
    if (cfg.dock.mode == "dock")
    {
        const int t = extentOf(0);
        size = std::clamp(int(std::lround(cfg.menuSize * double(t) / std::max(1, height))), 12, std::max(12, t - 8));
    }
    menuButton->setIconSize(QSize(size, size));
}
// Tray icons, applets and clock; in the Modular Dock and the free layout they follow the
// thickness of the tray module.
void Panel::sizeTray()
{
    const auto &cfg = mgr.cfg;
    const double scale = separateModules() ? double(extentOf(3)) / std::max(1, height) : 1.0;
    const int base = std::min(cfg.icons, std::max(1, height - 14));
    const int applet = separateModules() ? std::clamp(int(std::lround(base * scale)), 12, 128) : base;
    if (trayBox)
    {
        tray->setExtent(applet);
        statusTray->setExtent(applet);
        systemMonitor->setIconSize(QSize(applet, applet));
        systemMonitor->setFixedSize(applet + 4, applet + 4);
        for (QToolButton *b : {static_cast<QToolButton *>(keyboard), static_cast<QToolButton *>(volume),
                               static_cast<QToolButton *>(battery), static_cast<QToolButton *>(clipboard)})
        {
            const bool shown = b->isVisibleTo(trayBox);
            b->setIconSize(QSize(applet, applet));
            b->setFixedSize(applet + 4, applet + 4);
            b->setVisible(shown);
        }
    }
    if (separateModules() && std::abs(scale - 1.0) > 0.01)
    {
        QFont f = QApplication::font();
        if (f.pointSizeF() > 0)
            f.setPointSizeF(std::clamp(f.pointSizeF() * scale, 6.0, 40.0));
        else
            f.setPixelSize(std::clamp(int(std::lround(f.pixelSize() * scale)), 8, 54));
        clock->setFont(f);
    }
    else
        clock->setFont(QFont());
    clock->refresh(); // its width comes from the font
}
void Panel::setDockLocked(bool locked)
{
    QSettings s(m::config() + "/panel.conf", QSettings::IniFormat);
    s.setValue("Dock/Locked", locked);
    s.sync();
    mgr.scheduleConfigReload(true);
}
void Panel::moduleMenu(luvarek::dock::ModuleWindow *w, const QPoint &global)
{
    const int i = moduleIndex(w);
    if (i < 0)
        return;
    const bool locked = mgr.cfg.dock.locked;
    QMenu menu;
    menu.addAction(locked ? luvarek::ltr("Unlock dock") : luvarek::ltr("Lock dock"), this, [this, locked] { setDockLocked(!locked); });
    if (!locked && freeDock())
    {
        auto *one = menu.addAction(luvarek::ltr("Lock this module"));
        one->setCheckable(true);
        one->setChecked(moduleLocked[i]);
        connect(one, &QAction::toggled, this, [this, i](bool on)
                {
                    moduleLocked[i] = on;
                    const QRect area = screenRef->geometry();
                    luvarek::dock::State st;
                    st.rect = freeRect[i].isValid() ? freeRect[i] : moduleWin[i]->geometry().translated(-area.topLeft());
                    st.screen = freeRect[i].isValid() ? freeScreen[i] : area.size();
                    st.locked = on;st.edgeSaved=true;st.edge=moduleEdge[i];
                    st.valid = true;
                    luvarek::dock::saveState(disposition(), screenRef->name(), QString::fromLatin1(kModuleIds[i]), st);
                    if (!freeRect[i].isValid())
                    {
                        freeRect[i] = st.rect;
                        freeScreen[i] = st.screen;
                    }
                    syncEditing();
                });
    }
    menu.addAction(luvarek::ltr("Restore default layout"), this, [this]
                   {
                       luvarek::dock::clearLayout(disposition(), screenRef->name());
                       loadModuleStates();
                       moduleDirections();
                       for (int k = 0; k < 4; ++k)
                           rescaleModule(k);
                       layoutModules();
                   });
    menu.addSeparator();
    menu.addAction(luvarek::ltr("Configure panel"),
                   [] { QProcess::startDetached(luvarek::sibling("luvarek-config"), {"--page", "panel"}); });
    menu.exec(global);
}
bool Panel::handleX(xcb_generic_event_t *ev)
{
    for (auto *m : moduleWin)
        if (m && m->handleX(ev))
            return true;
    return false;
}
void Panel::position()
{
    const auto &cfg = mgr.cfg;
    auto r = screenRef->geometry();
    const bool dock = cfg.dock.mode == "dock";
    const int inset = dock ? 8 : 0;
    int w = std::max(1, std::min(r.width()-2*inset, r.width() * cfg.width / 100));
    int offset = cfg.alignment == "left"    ? 0
                 : cfg.alignment == "right" ? r.width() - w
                                            : (r.width() - w) / 2;
    setFixedSize(w, height);
    move(r.x() + std::clamp(offset,inset,std::max(inset,r.width()-w-inset)), top ? r.y()+inset : r.bottom() - height + 1-inset);
    clearMask();
    if(separateModules()){if(isVisible())hide();layoutModules();}
    else if(started&&isHidden())show();
    positionExtraDock();
}
void Panel::reserve()
{
    if(separateModules()){
        // The modules reserve their own edge (only when they change); the hidden panel nothing.
        const auto id=xcb_window_t(winId());x.set(id,"_NET_WM_STRUT_PARTIAL",XCB_ATOM_CARDINAL,std::vector<uint32_t>(12,0));x.set(id,"_NET_WM_STRUT",XCB_ATOM_CARDINAL,std::vector<uint32_t>(4,0));
        for(auto *m:moduleWin)if(m)m->updateStrut();
    }else reserveWindow(this,top);
    if(extraDock) reserveWindow(extraDock.get(),!top);
}
void Panel::reserveWindow(QWidget *window,bool atTop)
{
    auto w = xcb_window_t(window->winId());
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
    if (atTop)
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
bool Panel::magnifyWanted() const
{
    const auto &d = mgr.cfg.dock;
    // 0.1.6-dev16: every module magnifies; never while the dock is being edited.
    return d.animate && d.zoom > 100 && compositorSeen && !(separateModules() && !d.locked);
}
bool Panel::playGenesis(bool preview)
{
    const auto d = mgr.cfg.dock;
    if ((separateModules() && !d.locked) || genesis || d.mode == "panel" ||
        (!preview && !d.genesis) || !d.animate || !dockGlass || !luvarek::dockvisual::composited()) return false;
    QWidget *host = d.mode == "both" ? extraDock.get() : this;
    QList<QWidget*> groups, more;
    if (separateModules()) {
        host = nullptr;
        for (auto *m : moduleWin) if (m && m->isVisible() && !m->placeholder()) {
            groups << m;
            if (!host) host = m; else more << m;
        }
    } else if (d.mode == "both") {
        if (host) groups << host;
    } else {
        for (auto *g : {dockLeft, dockCenter, dockTasks, dockRight}) if (g->isVisible()) groups << g;
    }
    if (!host || !host->isVisible() || groups.isEmpty()) return false;
    magnifier->reset();
    QList<QToolButton*> buttons;
    // Every visible category, desktop selector, launcher, task and menu/logout
    // button falls independently. Tray/metrics stay on their own surface.
    auto add = [&](QToolButton *b) { if (b && !buttons.contains(b)) buttons << b; };
    if (d.mode == "both") {
        if (extraCategories) for (auto *b : extraCategories->buttons()) add(b);
        add(host->findChild<QToolButton *>("extraDockLogout"));
    } else {
        add(menuButton);
        for (auto *b : workspaceButtons) add(b);
        for (auto *b : launchers) add(b);
        if (categoryDock) for (auto *b : categoryDock->buttons()) add(b);
        for (auto *layout : desktopLayouts)
            for (int i=0; i<layout->count(); ++i) add(qobject_cast<QToolButton *>(layout->itemAt(i)->widget()));
    }
    auto *animation = new luvarek::Genesis(host, screenRef, d, groups, buttons, more);
    if (!animation->active()) { delete animation; return false; }
    genesis = animation;
    mgr.traceLine(QString("LUVAREK_GENESIS panel=%1 preview=%2 surfaces=%3 icons=%4")
        .arg(index).arg(preview ? 1 : 0).arg(animation->surfaceCount()).arg(animation->iconCount()));
    return true;
}
void Panel::updateMagnifier()
{
    if (!magnifier)
        return;
    QList<QToolButton *> row;
    for (auto *b : launchers)
        row << b;
    // Task groups take part when they are icons (dock mode or icon task mode).
    for (auto *layout : desktopLayouts)
        for (int i = 0; i < layout->count(); ++i)
            if (auto *b = qobject_cast<QToolButton *>(layout->itemAt(i)->widget()))
                if (b->toolButtonStyle() == Qt::ToolButtonIconOnly)
                    row << b;
    if (categoryDock && mgr.cfg.dock.mode == "dock" && !separateModules())
        row += categoryDock->buttons();
    applyMagnifyRoom();
    magnifier->setButtons(row);
    magnifier->setOptions(magnifyWanted() && (!separateModules() || mgr.cfg.dock.appearance[2].magnify) && !moduleVertical(2), mgr.cfg.dock.zoom, separateModules()?(freeDock()?moduleEdge[2]==luvarek::dock::Edge::Top:modularEdge()==luvarek::dock::Edge::Top):top);
}
// While zoomed, the ends of a row move outwards: keep that much free room next to each
// row so the icons never cover the menu, the workspaces or the tray. Only one row is
// zoomed at a time, so two neighbouring rows share one gap.
void Panel::applyMagnifyRoom()
{
    const auto &cfg = mgr.cfg;
    const bool on = magnifyWanted();
    if (separateModules())
    {
        // 0.1.6-dev16: each module window keeps its own zoom room on both sides.
        if (categoryDock)
        {
            const int base = std::max(12, std::max(24, extentOf(1) - 8) - 8);
            const int r = on && categoryDock->magnifies() ? luvarek::dockvisual::Magnifier::edgeRoom(base, cfg.dock.zoom) : 0;
            categoryDock->setEdgeRoom(r, r);
        }
        const int room = on && !moduleVertical(2) && cfg.dock.appearance[2].magnify ? luvarek::dockvisual::Magnifier::edgeRoom(taskIcon(), cfg.dock.zoom) : 0;
        for (auto *layout : desktopLayouts)
            if (layout->contentsMargins() != (moduleVertical(2)?QMargins(0,3,0,3):QMargins(3+room,0,3+room,0)))
                layout->setContentsMargins(moduleVertical(2)?QMargins(0,3,0,3):QMargins(3+room,0,3+room,0));
        return;
    }
    const int categoryBase = std::max(12, std::max(24, height - 8) - 8);
    const bool groups = categoryDock && cfg.dock.mode == "dock";
    const int room = on ? luvarek::dockvisual::Magnifier::edgeRoom(
                              std::max(cfg.icons, groups ? categoryBase : 0), cfg.dock.zoom)
                        : 0;
    const bool iconTasks = cfg.dock.mode == "dock" || cfg.taskMode == "icon";
    const bool stripShown = cfg.dock.mode!="dock" && workspaceStrip && taskBox && workspaceStrip->isVisibleTo(taskBox);
    const auto next = [this](QWidget *w) -> QWidget *
    {
        auto *row=mgr.cfg.dock.mode=="dock"?dockCenterRow:bar;
        for (int i = 0; i < row->count(); ++i)
            if (row->itemAt(i)->widget() == w)
            {
                for (int j = i + 1; j < row->count(); ++j)
                    if (auto *n = row->itemAt(j)->widget(); n && n->isVisibleTo(this))
                        return n;
                return nullptr;
            }
        return nullptr;
    };
    const bool launcherRow = launcherBox && launcherBox->isVisibleTo(this) && !launchers.isEmpty();
    const bool taskRowNext = iconTasks && !stripShown; // tasks start right at the box edge
    if (groups)
    {
        const bool shared = (launcherRow && next(categoryDock) == launcherBox) ||
                            (next(categoryDock) == taskBox && taskRowNext);
        categoryDock->setEdgeRoom(room, shared ? 0 : room);
    }
    if (launcherBox)
    {
        const bool shared = next(launcherBox) == taskBox && taskRowNext;
        const QMargins want(launcherRow ? room : 0, 0, launcherRow && !shared ? room : 0, 0);
        if (launcherLayout->contentsMargins() != want)
            launcherLayout->setContentsMargins(want);
    }
    const int pad = iconTasks ? room : 0;
    for (auto *layout : desktopLayouts)
        if (layout->contentsMargins() != QMargins(3 + pad, 0, 3 + pad, 0))
            layout->setContentsMargins(3 + pad, 0, 3 + pad, 0);
}
void Panel::rebuildLaunchers()
{
    const auto &cfg = mgr.cfg;
    closePreview();previewButton=nullptr;previewSource={};previewRefresh.stop();
    if(emptyLauncher){launcherLayout->removeWidget(emptyLauncher);emptyLauncher->hide();emptyLauncher->deleteLater();emptyLauncher=nullptr;}
    if (magnifier) magnifier->reset();
    for (auto *b : launchers) { launcherLayout->removeWidget(b); b->hide(); b->deleteLater(); }
    launchers.clear();
    launcherBases.clear();
    if(cfg.dock.mode=="dock") { launcherBox->hide(); return; }
    for (int i = 0; i < cfg.programs.size(); ++i)
    {
        const auto a = cfg.programs.at(i);
        auto *b = new TaskButton;
        flat(b, "launcher");
        b->setFixedWidth(cfg.icons + 10);
        const int baseIconSize=cfg.icons;
        b->setIconSize(QSize(baseIconSize,baseIconSize));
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
    if(mgr.cfg.dock.mode=="dock") { e->ignore(); return; }
    if(launcherDrop(e->mimeData(),e->source())){closePreview();e->setDropAction(dynamic_cast<Panel*>(e->source())?Qt::MoveAction:Qt::CopyAction);e->accept();}
}
void Panel::dragMoveEvent(QDragMoveEvent *e)
{
    if(mgr.cfg.dock.mode=="dock") { e->ignore(); return; }
    if(launcherDrop(e->mimeData(),e->source())){e->setDropAction(dynamic_cast<Panel*>(e->source())?Qt::MoveAction:Qt::CopyAction);e->accept();}
}
void Panel::dropEvent(QDropEvent *e)
{
    if(mgr.cfg.dock.mode=="dock") { e->ignore(); return; }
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
    closePreview();
    magnifier->reset();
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
        auto *area = new WorkspaceArea(taskHolder);
        area->setObjectName("workspaceArea" + QString::number(i));
        area->setToolTip(m::tr("desktop") + " " + QString::number(i + 1));
        area->activate = [this, i]
        {
            if (mgr.cfg.workspaces && mgr.cfg.dock.mode!="dock")
                x.wm(x.s->root, "_NET_CURRENT_DESKTOP", {uint32_t(i), XCB_CURRENT_TIME});
        };
        auto *layout = new QHBoxLayout(area);
        layout->setDirection(moduleVertical(2)?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight);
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
        if (mgr.cfg.dock.mode=="dock" || mgr.cfg.style == "essora") {
            area->setStyleSheet(QString());
            continue;
        }
        area->setStyleSheet(
            QString("QWidget#%1 { background: %2; %3: 2px solid %4; border-right: %5; }")
                .arg(area->objectName(), selected ? blendName(bg, accent, 8) : "transparent", edge,
                     selected ? accent.name() : "transparent",
                     marked && !last ? "1px solid " + blendName(bg, fg, 14) : "0"));
    }
}
// The compact pager is a separate visual control. The existing task groups,
// window buttons and desktop activation logic remain intact in either style.
void Panel::refreshWorkspaceStrip(int count, int current, bool empty)
{
    const bool dock=mgr.cfg.dock.mode=="dock";
    const bool show = dock ? mgr.cfg.dock.workspaces && mgr.cfg.dock.left!="hidden" : mgr.cfg.style == "essora" && mgr.cfg.workspaces;
    workspaceStrip->setVisible(show);
    workspaceBalance->setVisible(!dock && show && empty);
    if (!show) return;
    if (workspaceButtons.size() != count) {
        for (auto *b : workspaceButtons) delete b;
        workspaceButtons.clear();
        for (int i = 0; i < count; ++i) {
            auto *b = new QToolButton(workspaceStrip);
            b->setObjectName("essoraWorkspace" + QString::number(i));
            flat(b, "workspace");
            b->setCheckable(true);
            b->setText(QString::number(i + 1));
            b->setToolTip(m::tr("desktop") + " " + QString::number(i + 1));
            workspaceLayout->addWidget(b);
            workspaceButtons << b;
            QObject::connect(b, &QToolButton::clicked, this, [this, b, i] {
                b->setChecked(i == int(mgr.model.current));
                x.wm(x.s->root, "_NET_CURRENT_DESKTOP", {uint32_t(i), XCB_CURRENT_TIME});
            });
        }
    }
    const int extent = dock ? std::clamp(extentOf(0) - 12, 14, 96) : std::clamp(height - 12, 18, 34);
    const int available = dock ? extent : std::max(18, (taskBox->width() - 4 * std::max(0, count - 1)) / std::max(1, count));
    for (int i = 0; i < workspaceButtons.size(); ++i) {
        auto *b = workspaceButtons[i];
        b->setFixedSize(std::min(extent, available), extent);
        b->setChecked(i == current);
    }
}
int Panel::regionDesktop(int region) const
{
    return mgr.cfg.workspaces && mgr.cfg.dock.mode!="dock" ? region : int(mgr.model.current);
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
    const auto items=previewItems(list);
    if(items.isEmpty()) { closePreview(); return; }
    preview->updateItems(items);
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
    const bool regions = cfg.workspaces && cfg.dock.mode!="dock";
    const int groups = regions ? int(model.count) : 1;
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
            if (cfg.mergeLaunchers && cfg.dock.mode!="dock")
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
            auto it = model.windows.find(id);
            if (it == model.windows.end()) continue;
            auto &w = it.value();
            if (w.skip)
                continue;
            int d = w.sticky ? int(model.current) : int(w.desktop);
            if (d >= int(model.count) || (!regions && d != int(model.current)))
                continue;
            if (!onThisScreen(w))
                continue;
            const int region = regions ? d : 0;
            // Pinned apps running on the current desktop are shown by their launcher.
            if (d == int(model.current) && cfg.launchers && mergedGroups.contains(w.group()))
                continue;
            const auto key = QString::number(region) + "|" + w.group();
            if (!wanted.contains(key))
                orderKeys << key;
            wanted[key] << id;
            ++windowCount;
        }
    bool removedTask=false;
    for (auto it = groupButtons.begin(); it != groupButtons.end();)
    {
        if (wanted.contains(it.key()))
        {
            ++it;
            continue;
        }
        if (!removedTask) { magnifier->reset(); removedTask=true; }
        if (previewButton == it.value()) closePreview();
        it.value()->hide();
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
            b->show();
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
        b->setIcon(luvarek::shapedIcon(mgr.iconFor(first, palette(), style()),cfg.dock.mode=="dock"?cfg.dock.iconShape:QStringLiteral("native"),palette()));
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
    if (removedTask && groupButtons.isEmpty() && cfg.dock.mode=="dock") {
        closePreview();
        // A running Genesis snapshot may contain the removed task; cancel it safely.
        delete genesis.data();
    }
    refreshWorkspaceStrip(cfg.dock.mode=="dock"?int(model.count):groups, int(model.current), groupButtons.isEmpty());
    updateMagnifier();
    const bool compactTasks=cfg.dock.mode=="dock"&&cfg.dock.presentation!="complete";
    if(compactTasks){
        const int pad=desktopLayouts.isEmpty()?0:desktopLayouts.first()->contentsMargins().left()+desktopLayouts.first()->contentsMargins().right();
        const int count=int(groupButtons.size());
        // An empty module is genuinely empty; factory layout reserves its position separately.
        const int slot=taskIcon()+16+(separateModules()?cfg.dock.appearance[2].spacing:1);
        if(moduleVertical(2)){taskBox->setMinimumWidth(0);taskBox->setMaximumWidth(QWIDGETSIZE_MAX);taskBox->setMinimumHeight(0);taskBox->setMaximumHeight(QWIDGETSIZE_MAX);}
        else {taskBox->setMinimumHeight(0);taskBox->setMaximumHeight(QWIDGETSIZE_MAX);taskBox->setFixedWidth(std::min(std::max(1,screenRef->geometry().width()/3),std::max(1,pad+count*slot)));}
        for(auto *layout:desktopLayouts){layout->setSpacing(separateModules()?cfg.dock.appearance[2].spacing:1);layout->setAlignment(Qt::AlignHCenter);} // the zoom room stays on both sides
        tasksEmpty=count==0;
        layoutModules();
        if(removedTask){taskHolder->update();taskBox->update();dockTasks->update();if(moduleWin[2])moduleWin[2]->update();}
    }else{taskBox->setMinimumWidth(0);taskBox->setMaximumWidth(QWIDGETSIZE_MAX);for(auto *layout:desktopLayouts){layout->setSpacing(1);layout->setAlignment(Qt::AlignLeft);}}
    if(mgr.trace&&cfg.dock.mode=="dock")
        QTimer::singleShot(0,this,[this]{mgr.traceLine(QString("LUVAREK_DOCK_MODULES panel=%1 left=%2 categories=%3 tasks=%4 taskbox=%5 right=%6")
            .arg(index).arg(dockLeft->isVisible()?dockLeft->width():0).arg(dockCenter->isVisible()?dockCenter->width():0)
            .arg(dockTasks->isVisible()?dockTasks->width():0).arg(taskBox->width()).arg(dockRight->isVisible()?dockRight->width():0));});
    // Equal workspace widths; text elides to the available room.
    for (int i = 0; i < desktopLayouts.size(); ++i)
    {
        auto *layout = desktopLayouts[i];
        if (moduleVertical(2))continue;
        if (!layout->count())
            continue;
        const auto margins = layout->contentsMargins();
        const int room = std::max(1, (desktopAreas[i]->width() - margins.left() - margins.right() -
                                      (layout->count() - 1)) / layout->count());
        for (int j = 0; j < layout->count(); ++j)
            if (auto *button = qobject_cast<QToolButton *>(layout->itemAt(j)->widget()))
            {
                const int desired = (cfg.dock.mode=="dock" || cfg.taskMode == "icon")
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
                if (cfg.dock.mode!="dock" && cfg.taskMode != "icon")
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
void Panel::paintEvent(QPaintEvent *)
{
    // The same native ARGB window hosts both presentations. Erase old opaque
    // pixels before drawing the new translucent stylesheet; SourceOver alone
    // can leave the old panel background visible until the window is recreated.
    QPainter painter(this);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(rect(), Qt::transparent);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    QStyleOption option;
    option.initFrom(this);
    if(mgr.cfg.dock.mode!="dock") style()->drawPrimitive(QStyle::PE_Widget, &option, &painter, this);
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
    appliedPanelStyle.clear();
    applyConfig();
    styleWorkspaces();
    refresh();
    update();
}
void Panel::applyConfig()
{
    delete genesis.data(); // restore opacity before changing live surfaces or their ownership
    const auto &cfg = mgr.cfg;
    const bool dock=cfg.dock.mode=="dock", anyDock=cfg.dock.mode!="panel";
    compositorSeen=luvarek::dockvisual::composited();
    dockGlass=anyDock&&compositorSeen;
    const bool watchCompositor=anyDock||(cfg.dock.animate&&cfg.dock.zoom>100);
    if(watchCompositor){if(!dockCompositorWatch.isActive())dockCompositorWatch.start();}else dockCompositorWatch.stop();
    const QString styleKey=dock?QString("dock-%1").arg(dockGlass?1:0):cfg.style;
    if (appliedPanelStyle != styleKey) {
        appliedPanelStyle = styleKey;
        setStyleSheet(QString());
        if(dock){
            const auto pal=QApplication::palette();
            setStyleSheet(
                QStringLiteral("QToolButton[panelControl=\"true\"], QPushButton[panelControl=\"true\"] {background:transparent;border:0;border-radius:7px;padding:1px;margin:0;color:%1;}"
                "QToolButton[panelControl=\"true\"]:hover, QPushButton[panelControl=\"true\"]:hover {background:rgba(140,160,180,45);}"
                "QToolButton[panelControl=\"true\"]:checked {background:rgba(140,160,180,55);border-bottom:2px solid %2;}"
                "QToolButton[panelControl=\"true\"][panelRole=\"tray\"] {padding:0;border:0;}"
                "QToolButton[panelControl=\"true\"][attention=\"true\"] {border-bottom:2px solid #E09A2E;}")
                .arg(pal.color(QPalette::WindowText).name(),pal.color(QPalette::Highlight).name()));
        }else setStyleSheet(cfg.style == "essora" ? luvarek::paneltheme::essoraStyle() : QStringLiteral("QWidget#luvarekPanel {background:palette(window);}")+panelStyle(QApplication::palette()));
        setAutoFillBackground(false);
        setAttribute(Qt::WA_StyledBackground, false);
    }
    setWindowTitle(dock?"Luvarek Dock":primary?"Luvarek Panel":"Luvarek Panel "+QString::number(index+1));
    bar->setSpacing(dock?5:cfg.style == "essora" ? 7 : 5);
    launcherLayout->setSpacing(dock?4:cfg.style == "essora" ? 4 : 2);
    top = cfg.position == "top";
    height = cfg.effectiveHeight();
    loadModuleStates(); // thickness, place and lock of each module window
    moduleDirections();
    const auto logo = QIcon(luvarek::panelMenuIcon(cfg.style, cfg.icon));
    menuButton->setIcon(logo.isNull() ? launcherIcon("system-file-manager", palette()) : logo);
    menuButton->setText(cfg.text);
    menuButton->setIconSize(QSize(cfg.menuSize, cfg.menuSize));
    menuButton->setToolButtonStyle(cfg.mode == "icon"   ? Qt::ToolButtonIconOnly
                                   : cfg.mode == "text" ? Qt::ToolButtonTextOnly
                                                        : Qt::ToolButtonTextBesideIcon);
    flat(menuButton, "menu");
    if(dock && !cfg.dock.menu) { menuButton->setIcon(logoutIcon(cfg.dock)); menuButton->setText(luvarek::ltr("Log out")); menuButton->setToolTip(luvarek::ltr("Log out")); menuButton->setToolButtonStyle(Qt::ToolButtonIconOnly); } else menuButton->setToolTip(m::tr("menu"));
    if(dock && cfg.dock.menu) menuButton->setIcon(luvarek::shapedIcon(menuButton->icon(),cfg.dock.iconShape,palette()));
    sizeMenuButton();
    menuButton->setVisible(cfg.menu);
    rebuildLaunchers();
    shownDesktop = -1;
    for (auto *b : groupButtons)
        taskPresentation(b);
    taskBox->setVisible(cfg.tasks || cfg.workspaces);
    if (trayBox)
    {
        trayBox->setVisible(dock?cfg.dock.tray!="hidden":cfg.tray);
                volume->setMixer(cfg.mixer);
        clipboard->setOptions(cfg.clipboard, cfg.clipboardSize, cfg.clipboardRemember);
        flat(systemMonitor,"tray");
        systemMonitor->setVisible(cfg.systemMonitor);
        if(cfg.systemMonitor && (dock?cfg.dock.tray!="hidden":cfg.tray)){if(!monitorTimer->isActive()){monitorPrevious=monitor::cpu();monitorTimer->start();updateSystemMonitor();}}else monitorTimer->stop(); // 0.1.4-18: full tooltip at once, not after 2 s
        for (QToolButton *b :
             {static_cast<QToolButton *>(keyboard), static_cast<QToolButton *>(volume),
              static_cast<QToolButton *>(battery), static_cast<QToolButton *>(clipboard)})
            flat(b, "tray");
    }
    flat(clock, "clock");
    clock->setProperty("essoraPanel", !dock&&cfg.style == "essora");
    clock->showDate = cfg.clockDate;
    clock->format = QSettings(m::config() + "/panel.conf", QSettings::IniFormat)
                        .value("Panel/ClockFormat", "HH:mm")
                        .toString();
    clock->setVisible(cfg.clock);
    sizeTray(); // 0.1.6-dev16: tray icons, applets and clock follow the tray module's thickness
    clock->refresh();
    clockPopup->setNewsSources(cfg.news, cfg.newsRegion, cfg.rssEnabled, cfg.rssFeeds);
    clockPopup->setNewsName(cfg.newsName);
    configureDock();
    arrangePieces();
    bar->activate();
        position();
    QGuiApplication::sync();
    reserve();
    updateMagnifier();
    // Repaint the ARGB background and all children after changing presentation.
    // A module/panel transition has already replaced the XEmbed selection host.
    update();
    if (categoryDock)
        mgr.traceLine(QString("LUVAREK_DOCK_WIDTH panel=%1 width=%2").arg(index).arg(categoryDock->width()));
    mgr.traceLine(QString("LUVAREK_DOCK_CONFIG panel=%1 mode=%2 layout=%3 overflow=%4 categories=%5 extra=%6")
        .arg(index).arg(cfg.dock.mode, cfg.dock.layout, cfg.dock.overflow)
        .arg(categoryDock ? 1 : 0).arg(extraDock ? 1 : 0));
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
void Panel::refreshDockMetrics()
{
    const auto &d=mgr.cfg.dock;
    QStringList values;
    auto now=monitor::cpu();const auto usage=monitor::percent(dockPrevious,now);dockPrevious=now;
    if(d.cpu)values << QStringLiteral("CPU %1").arg(usage<0?QStringLiteral("—"):QString::number(usage,'f',0)+"%");
    if(d.ram)values << QStringLiteral("RAM %1").arg(monitor::ram());
    if(d.temperature){const auto t=luvarek::monitor::cpuTemperature();values << (t.valid?QString::number(t.celsius,'f',0)+"°C":QStringLiteral("— °C"));}
    dockMetrics->setToolTip(values.join("\n"));
    if(d.metricsStyle=="text") {dockMetrics->setToolButtonStyle(Qt::ToolButtonTextOnly);dockMetrics->setText(values.join(moduleVertical(0)?"\n":"  "));if(moduleVertical(0))dockMetrics->setFixedHeight(dockMetrics->sizeHint().height());else dockMetrics->setFixedHeight(height-6);return;}
    const int extent=std::max(20,extentOf(0)-8);
    QList<luvarek::dock::Indicator> indicators;
    if(d.cpu)indicators.append({"CPU",usage<0?QStringLiteral("—"):QString::number(usage,'f',0)+"%",usage/100.0});
    if(d.ram){auto text=monitor::ram();bool ok=false;double n=text.chopped(1).toDouble(&ok);indicators.append({"RAM",ok?QString::number(n,'f',0)+"%":QStringLiteral("—"),ok?n/100.0:-1});}
    if(d.temperature){auto t=luvarek::monitor::cpuTemperature();indicators.append({"°C",t.valid?QString::number(t.celsius,'f',0)+"°":QStringLiteral("—"),t.valid?t.celsius/100.0:-1});}
    if(indicators.isEmpty())return;
    const auto pix=luvarek::dock::indicatorPixmap(indicators,extent,devicePixelRatioF(),palette(),d.metricsStyle=="marbles",moduleVertical(0));
    dockMetrics->setToolButtonStyle(Qt::ToolButtonIconOnly);dockMetrics->setIcon(QIcon(pix));dockMetrics->setIconSize(moduleVertical(0)?QSize(extent,extent*int(indicators.size())):QSize(extent*int(indicators.size()),extent));dockMetrics->setFixedHeight(moduleVertical(0)?extent*int(indicators.size())+4:extent+4);dockMetrics->setText(QString());
}
void Panel::arrangePieces()
{
    const bool transfer=tray&&tray->prepareTransfer(separateModules());
    if(tray){const int gap=separateModules()?mgr.cfg.dock.appearance[3].spacing:6;tray->setSpacing(gap);trayBox->layout()->setSpacing(gap);if(statusTray->layout())statusTray->layout()->setSpacing(gap);}
    while (auto *item = bar->takeAt(0))
        delete item; // the widgets stay
    // Move existing widgets, including the single native tray, rather than creating a second owner.
    for(auto *row:{dockLeftRow,dockCenterRow,dockTasksRow,dockRightRow})while(auto *item=row->takeAt(0))delete item;
    for(auto *w:{dockLeft,dockCenter,dockTasks,dockRight})w->hide();
    // 0.1.6-dev16: outside the Modular Dock and the free layout the module contents go back
    // into the panel and their windows are hidden (never destroyed nor reparented).
    if(!separateModules())
        for(int i=0;i<4;++i){
            if(moduleContent(i)->parentWidget()!=this)moduleContent(i)->setParent(this);
            if(moduleWin[i]){moduleWin[i]->setEditing(false,{},false,false);moduleWin[i]->hide();moduleWin[i]->updateStrut();}
        }
    dockMetricsTimer.stop();dockMetrics->hide();
    if(mgr.cfg.dock.mode=="dock"){
        const auto &d=mgr.cfg.dock;
        magnifier->reset();
        const bool modular=d.presentation!="complete";
        auto *leftRow=modular?dockLeftRow:dockCenterRow;
        auto *rightRow=modular?dockRightRow:dockCenterRow;
        auto add=[](QHBoxLayout *row,QWidget *w,bool visible,int stretch=0){if(!w)return;row->addWidget(w,stretch);w->setVisible(visible);};
        add(d.left=="hidden"?dockCenterRow:leftRow,menuButton,d.left!="hidden"||!d.menu);
        add(leftRow,workspaceStrip,d.left!="hidden"&&d.workspaces);
        const bool metrics=d.left!="hidden"&&(d.cpu||d.ram||d.temperature);
        add(leftRow,dockMetrics,metrics);if(metrics){dockPrevious=monitor::cpu();refreshDockMetrics();dockMetricsTimer.start();}
        // Complete Dock is a continuous surface: the layout spacing replaces visual dividers.
        if(categoryDock){add(dockCenterRow,categoryDock,true);if(modular)dockCenterRow->setAlignment(categoryDock,Qt::AlignCenter);}
        add(dockCenterRow,launcherBox,false);
        taskBox->setSizePolicy(modular?QSizePolicy::Preferred:QSizePolicy::Ignored,QSizePolicy::Preferred);
        taskHolder->setSizePolicy(modular?QSizePolicy::Preferred:QSizePolicy::Ignored,QSizePolicy::Preferred);
        add(modular?dockTasksRow:dockCenterRow,taskBox,mgr.cfg.tasks,modular?0:1);
        add(rightRow,trayBox,d.tray!="hidden");add(rightRow,clock,d.tray!="hidden"&&mgr.cfg.clock);
        cpu->hide();for(auto *w:spacers+separators)w->hide();
        for(int i=0;i<4;++i){
            auto *w=moduleContent(i);const bool independent=separateModules();
            if(w->layout()){const bool v=moduleVertical(i);w->layout()->setContentsMargins(v?2:7,v?7:2,v?2:7,v?7:2);w->layout()->setSpacing(independent?d.appearance[i].spacing:5);}
            w->setStyleSheet(independent?QString():luvarek::dockvisual::glassStyle(w->objectName(),QApplication::palette(),dockGlass));
            w->setAutoFillBackground(false);w->setAttribute(Qt::WA_StyledBackground,!independent);
        }
        workspaceLayout->setSpacing(separateModules()?d.appearance[0].spacing:4);
        bar->setAlignment(modular?Qt::AlignHCenter:Qt::Alignment{});
        // 0.1.6-dev13: modular pieces are as wide as their contents. With a growing policy the
        // centred bar handed all spare room to the tasks module (about 700 px for one window).
        for(auto *w:{dockLeft,dockCenter,dockTasks,dockRight})
            w->setSizePolicy(modular?QSizePolicy::Fixed:QSizePolicy::Preferred,QSizePolicy::Preferred);
        if(separateModules()){
            // 0.1.6-dev16: each content in its own module window; layoutModules() places them.
            ensureModuleWindows();
            for(int i=0;i<4;++i){moduleWin[i]->setAppearance(d.appearance[i],dockGlass);moduleWin[i]->setContent(moduleContent(i));}
            for(int i=0;i<4;++i)moduleContent(i)->setVisible(!moduleWin[i]->placeholder());
            if(transfer)tray->finishTransfer();
            return;
        }
        bar->addWidget(dockLeft);bar->addWidget(dockCenter,1);bar->addWidget(dockTasks);bar->addWidget(dockRight);
        dockLeft->hide();dockCenter->show();dockTasks->hide();dockRight->hide();
        if(transfer)tray->finishTransfer();
        return;
    }
    workspaceLayout->setSpacing(4);
    bar->setAlignment(Qt::Alignment{});
    taskBox->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    taskHolder->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    taskBox->setMinimumWidth(0);taskBox->setMaximumWidth(QWIDGETSIZE_MAX);
    // Restore the pager to its original task row when returning to panel mode.
    auto *taskRow=qobject_cast<QHBoxLayout *>(taskBox->layout());
    taskRow->insertWidget(1,workspaceStrip);
    for(auto *w:{static_cast<QWidget *>(menuButton),launcherBox,taskBox,static_cast<QWidget *>(clock),trayBox})if(w&&w->parentWidget()!=this)w->setParent(this);
    menuButton->setVisible(mgr.cfg.menu);taskBox->setVisible(mgr.cfg.tasks||mgr.cfg.workspaces);clock->setVisible(mgr.cfg.clock);if(trayBox)trayBox->setVisible(mgr.cfg.tray);
    QSet<QWidget *> used;
    QHash<QString, int> seen;
    const bool groups=categoryDock&&mgr.cfg.dock.mode=="dock";
    bool groupsAdded=false;
    for (const auto &id : mgr.cfg.layout)
    {
        QWidget *w = pieceWidget(id, seen[id]++);
        if (!w)
            continue;
        used.insert(w);
        const bool grows = id == "tasks" || id == "spacer";
        if(groups&&!groupsAdded&&id!="menu"){bar->addWidget(categoryDock);categoryDock->show();groupsAdded=true;}
        bar->addWidget(w, grows ? 1 : 0);
        if (id == "spacer")
            w->setMinimumWidth(0);
        if (id == "cpu" || id == "spacer" || id == "separator")
            w->show();
    }
    if(groups&&!groupsAdded){bar->addWidget(categoryDock);categoryDock->show();}
    for (QWidget *w : {static_cast<QWidget *>(menuButton), launcherBox, taskBox, trayBox,
                       static_cast<QWidget *>(clock), static_cast<QWidget *>(cpu)})
        if (w && !used.contains(w))
            w->hide();
    for (QWidget *w : spacers + separators)
        if (!used.contains(w))
            w->hide();
    if(transfer)tray->finishTransfer();
    // Visible pieces whose own switch said so above (menu, launchers…) stay as they are.
    if (launcherBox && used.contains(launcherBox))
    {
        launcherBox->setMinimumWidth(launchers.isEmpty() ? 36 : 0);
        launcherBox->show();
    }
}
} // namespace
// The compositor rounds tooltips. The straight line the Qt style draws around them
// would be cut at the corners, so tooltips are shown without it.
class TooltipBorder final : public QObject
{
  public:
    using QObject::QObject;
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() != QEvent::Show || !object->inherits("QTipLabel"))
            return false;
        const QString sheet =
            QStringLiteral("border:0; background:palette(tooltip-base); color:palette(tooltip-text);");
        auto *tip = static_cast<QWidget *>(object);
        if (tip->styleSheet() != sheet)
        {
            tip->setStyleSheet(sheet);
            tip->adjustSize(); // the text was measured with the old frame
        }
        return false;
    }
};

int main(int argc, char **argv)
{
    // 0.1.6-dev13: only the XEmbed tray host and its ancestors are native X windows.
    // Without this Qt also made every sibling native (dock modules, the category strip,
    // separators): separate windows inside the ARGB panel that must each be flushed and
    // could stay empty after a hide/show or a layout shift.
    QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
    QApplication app(argc, argv);
    luvarek::setupApplication();
    app.installEventFilter(new TooltipBorder(&app));
    // dev29: `luvarek-panel --clipboard` (Super+V) asks the running panel to open the
    // clipboard history.
    // 0.1.4-41: the session's private socket directory (0700, one per session), like the menu
    // and logout sockets. Outside a session the name also carries the display, so two sessions
    // of one user (two displays, a nested Xephyr) never steer each other's panel.
    const QString control = qEnvironmentVariableIsEmpty("LUVAREK_PANEL_SOCKET")
        ? QStringLiteral("luvarek-panel-%1-%2").arg(getuid()).arg(QString::fromLocal8Bit(qgetenv("DISPLAY")).replace(QLatin1Char(':'), QLatin1Char('_')).replace(QLatin1Char('/'), QLatin1Char('_')))
        : qEnvironmentVariable("LUVAREK_PANEL_SOCKET");
        // dev30: `luvarek-panel --overview` (Super, Super+W) opens or closes the overview.
    // An old --edit invocation now opens the configuration GUI.
    if (app.arguments().contains("--edit"))
        return QProcess::startDetached(luvarek::sibling("luvarek-config"), {"--page", "panel"}) ? 0 : 1;
    // dev36: `luvarek-panel --clipboard-clear` (Config) makes the running panel forget the
    // clipboard history, pinned entries too; exit status 1 when no panel is running.
    const auto args = app.arguments();
    if (args.contains("--clipboard") || args.contains("--overview") || args.contains("--clipboard-clear") || args.contains("--reload") || args.contains("--genesis-preview"))
    {
        QLocalSocket s;
        s.connectToServer(control);
        if (!s.waitForConnected(500))
            return 1;
        s.write(args.contains("--genesis-preview") ? "genesis-preview\n" : args.contains("--reload")            ? "reload\n"
                : args.contains("--overview")          ? "overview\n"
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
    server.setSocketOptions(QLocalServer::UserAccessOption); // other users cannot drive the panel
    server.listen(control);
    QObject::connect(&server, &QLocalServer::newConnection, &app,
                     [&]
                     {
                         while (auto *c = server.nextPendingConnection())
                         {
                             const auto receive = [&manager, c]
                             {
                                 if (!c->canReadLine()) return;
                                 const QByteArray m = c->readLine().trimmed();
                                 c->disconnectFromServer();
                                 // Dispatch after this handler, outside socket processing.
                                 QTimer::singleShot(0, qApp, [&manager, m]
                                 {
                                     if (m == "clipboard-clear") manager.forgetClipboard();
                                     else if (m == "clipboard") manager.openClipboard();
                                     else if (m == "overview") manager.toggleOverview();
                                     else if (m == "genesis-preview") manager.playGenesis(true);
                                     else if (m == "reload") manager.scheduleConfigReload(true);
                                 });
                             };
                             QObject::connect(c, &QLocalSocket::readyRead, c, receive);
                             QObject::connect(c, &QLocalSocket::disconnected, c, &QObject::deleteLater);
                             if (c->canReadLine()) receive();
                         }
                     });
    return app.exec();
}
