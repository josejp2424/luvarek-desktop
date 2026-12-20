// SPDX-License-Identifier: GPL-3.0-or-later
#include "dockmodule.hpp"
#include "dockappearance.hpp"
#include "../core/panelsettings.hpp"
#include <QContextMenuEvent>
#include <QDir>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <xcb/xcb_cursor.h>

namespace luvarek::dock {

// ---------------------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------------------
namespace {
// The candidate nearest to value within distance, or value itself.
int nearest(int value, const QList<int> &candidates, int distance, bool *hit)
{
    int best = value, gap = distance + 1;
    for (int c : candidates)
        if (std::abs(c - value) < gap)
        {
            gap = std::abs(c - value);
            best = c;
        }
    if (hit)
        *hit = gap <= distance;
    return gap <= distance ? best : value;
}
QRect keepOn(QRect r, const QRect &area)
{
    r.setWidth(std::min(r.width(), area.width()));
    r.setHeight(std::min(r.height(), area.height()));
    r.moveLeft(std::clamp(r.left(), area.left(), area.right() - r.width() + 1));
    r.moveTop(std::clamp(r.top(), area.top(), area.bottom() - r.height() + 1));
    return r;
}
} // namespace

Snap snapMove(const QRect &r, const QRect &area, const QList<QRect> &others, int inset, int gap,
              int distance)
{
    // Each candidate is the x (or y) the module's left (or top) side would take.
    QList<int> xs{area.left() + inset, area.right() - inset - r.width() + 1,
                  area.center().x() - r.width() / 2};
    QList<int> ys{area.top() + inset, area.bottom() - inset - r.height() + 1};
    for (const QRect &o : others)
    {
        xs << o.right() + 1 + gap << o.left() - gap - r.width() << o.left() << o.right() - r.width() + 1;
        ys << o.top() << o.bottom() - r.height() + 1 << o.center().y() - r.height() / 2;
    }
    Snap s;
    s.rect = r;
    s.rect.moveLeft(nearest(r.left(), xs, distance, &s.snappedX));
    s.rect.moveTop(nearest(r.top(), ys, distance, &s.snappedY));
    s.rect = keepOn(s.rect, area);
    return s;
}

Snap snapResize(const QRect &r, Qt::Edges edges, const QRect &area, int inset, int distance)
{
    Snap s;
    s.rect = r;
    bool hit = false;
    if (edges & Qt::LeftEdge)
    {
        s.rect.setLeft(nearest(r.left(), {area.left() + inset, area.left()}, distance, &hit));
        s.snappedX |= hit;
    }
    if (edges & Qt::RightEdge)
    {
        s.rect.setRight(nearest(r.right(), {area.right() - inset, area.right()}, distance, &hit));
        s.snappedX |= hit;
    }
    if (edges & Qt::TopEdge)
    {
        s.rect.setTop(nearest(r.top(), {area.top() + inset, area.top()}, distance, &hit));
        s.snappedY |= hit;
    }
    if (edges & Qt::BottomEdge)
    {
        s.rect.setBottom(nearest(r.bottom(), {area.bottom() - inset, area.bottom()}, distance, &hit));
        s.snappedY |= hit;
    }
    s.rect = s.rect.intersected(area);
    return s;
}

Edge anchoredEdge(const QRect &r, const QRect &area, int reach)
{
    const int bottom = std::abs(area.bottom()-r.bottom()), top = std::abs(r.top()-area.top());
    const int left = std::abs(r.left()-area.left()), right = std::abs(area.right()-r.right());
    const bool sideFirst = r.height() > r.width();
    if (sideFirst && std::min(left,right) <= reach) return left <= right ? Edge::Left : Edge::Right;
    if (std::min(top,bottom) <= reach) return bottom <= top ? Edge::Bottom : Edge::Top;
    if (std::min(left,right) <= reach) return left <= right ? Edge::Left : Edge::Right;
    return Edge::None;
}

QRect relocate(const QRect &saved, const QSize &savedScreen, const QRect &area, int inset, Edge edge)
{
    QRect r(QPoint(), saved.size());
    if (!savedScreen.isValid() || savedScreen == area.size())
        r.moveTopLeft(area.topLeft() + saved.topLeft());
    else
    {
        // Keep the centre at the same fraction of the screen...
        const double fx = savedScreen.width() > 0 ? (saved.center().x() + 0.5) / savedScreen.width() : 0.5;
        const double fy = savedScreen.height() > 0 ? (saved.center().y() + 0.5) / savedScreen.height() : 0.5;
        r.moveCenter(QPoint(area.left() + int(std::lround(fx * area.width())),
                            area.top() + int(std::lround(fy * area.height()))));
        // ...and a module on an edge on the same edge.
        const QRect old(QPoint(), savedScreen);
        const Edge e = edge==Edge::None?anchoredEdge(saved,old):edge;
        if (e == Edge::Bottom)
            r.moveBottom(area.bottom() - std::max(0, old.bottom() - saved.bottom()));
        else if (e == Edge::Top)
            r.moveTop(area.top() + std::max(0, saved.top()));
        else if (e == Edge::Left)
            r.moveLeft(area.left() + std::max(0,saved.left()));
        else if (e == Edge::Right)
            r.moveRight(area.right() - std::max(0,old.right()-saved.right()));
    }
    Q_UNUSED(inset);
    return keepOn(r, area);
}

// ---------------------------------------------------------------------------------------
// Saved state
// ---------------------------------------------------------------------------------------
namespace {
QString layoutFile(const QString &disposition)
{
    return luvarek::configDir() + "/dock-layout/" + disposition + ".conf";
}
QString key(const QString &screen, const QString &module)
{
    QString s = screen.isEmpty() ? QStringLiteral("screen") : screen;
    s.replace('/', '_');
    return s + "/" + module;
}
} // namespace

State loadState(const QString &disposition, const QString &screen, const QString &module)
{
    QSettings s(layoutFile(disposition), QSettings::IniFormat);
    s.beginGroup(key(screen, module));
    State st;
    st.rect = s.value("Geometry").toRect();
    st.screen = s.value("Screen").toSize();
    st.locked = s.value("Locked", false).toBool();
    const int edge=s.value("Edge",-1).toInt();
    st.edgeSaved=edge>=int(Edge::None)&&edge<=int(Edge::Right);
    if(st.edgeSaved)st.edge=static_cast<Edge>(edge);
    st.valid = st.rect.isValid() && st.rect.width() > 0 && st.rect.height() > 0;
    s.endGroup();
    return st;
}

void saveState(const QString &disposition, const QString &screen, const QString &module, const State &state)
{
    QDir().mkpath(luvarek::configDir() + "/dock-layout");
    QSettings s(layoutFile(disposition), QSettings::IniFormat);
    s.beginGroup(key(screen, module));
    s.setValue("Geometry", state.rect);
    s.setValue("Screen", state.screen);
    s.setValue("Locked", state.locked);
    if(state.edgeSaved)s.setValue("Edge",int(state.edge));else s.remove("Edge");
    s.endGroup();
    s.sync();
}

void clearLayout(const QString &disposition, const QString &screen)
{
    QSettings s(layoutFile(disposition), QSettings::IniFormat);
    QString group = screen.isEmpty() ? QStringLiteral("screen") : screen;
    group.replace('/', '_');
    s.remove(group);
    s.sync();
}

// ---------------------------------------------------------------------------------------
// Editing outline
// ---------------------------------------------------------------------------------------
class EditFrame final : public QWidget
{
  public:
    explicit EditFrame(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        hide();
    }
    bool snapped = false, locked = false, outlineOnly = false, movable = true;
    Qt::Edges allowed;

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPalette pal = palette();
        QColor c = locked ? pal.color(QPalette::Mid) : pal.color(QPalette::Highlight);
        const QRectF r = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
        if (outlineOnly)
        {
            QColor fill = c;
            fill.setAlpha(28);
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawRoundedRect(r, 12, 12);
        }
        QPen pen(c, snapped ? 2.0 : 1.4, snapped ? Qt::SolidLine : Qt::DashLine);
        pen.setDashPattern({4, 3});
        if (snapped)
            pen.setStyle(Qt::SolidLine);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 12, 12);
        if (locked)
            return;
        // Small handles on the corners and sides that can be dragged.
        p.setPen(QPen(c, 2.2, Qt::SolidLine, Qt::RoundCap));
        const double k = 7;
        auto corner = [&](QPointF at, double dx, double dy)
        {
            p.drawLine(at, at + QPointF(dx * k, 0));
            p.drawLine(at, at + QPointF(0, dy * k));
        };
        const bool lr = allowed & (Qt::LeftEdge | Qt::RightEdge), tb = allowed & (Qt::TopEdge | Qt::BottomEdge);
        if (lr && tb)
        {
            corner(r.topLeft() + QPointF(3, 3), 1, 1);
            corner(r.topRight() + QPointF(-3, 3), -1, 1);
            corner(r.bottomLeft() + QPointF(3, -3), 1, -1);
            corner(r.bottomRight() + QPointF(-3, -3), -1, -1);
        }
        if (tb)
        {
            p.drawLine(QPointF(r.center().x() - k, r.top() + 2), QPointF(r.center().x() + k, r.top() + 2));
            p.drawLine(QPointF(r.center().x() - k, r.bottom() - 2), QPointF(r.center().x() + k, r.bottom() - 2));
        }
    }
};

// ---------------------------------------------------------------------------------------
// Window
// ---------------------------------------------------------------------------------------
namespace {
struct Cursors
{
    xcb_connection_t *c = nullptr;
    xcb_cursor_context_t *ctx = nullptr;
    QHash<QByteArray, xcb_cursor_t> loaded;
    xcb_cursor_t get(xcb_connection_t *connection, const char *name)
    {
        if (c != connection)
        {
            if (ctx)
                xcb_cursor_context_free(ctx);
            ctx = nullptr;
            loaded.clear();
            c = connection;
            auto it = xcb_setup_roots_iterator(xcb_get_setup(c));
            if (it.rem && xcb_cursor_context_new(c, it.data, &ctx) < 0)
                ctx = nullptr;
        }
        if (!ctx)
            return XCB_NONE;
        const QByteArray k(name);
        if (!loaded.contains(k))
            loaded.insert(k, xcb_cursor_load_cursor(ctx, name));
        return loaded.value(k);
    }
};
Cursors &cursors()
{
    static Cursors all;
    return all;
}
} // namespace

ModuleWindow::ModuleWindow(const QString &id, QWidget *owner, xcb_connection_t *connection,
                           std::function<xcb_atom_t(const char *)> atomOf)
    : QWidget(owner, Qt::Window | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus),
      name(id), c(connection), atom(std::move(atomOf))
{
    // ARGB before the X window exists; the window is never reparented afterwards.
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_X11NetWmWindowTypeDock);
    setAttribute(Qt::WA_X11DoNotAcceptFocus);
    setAutoFillBackground(false);
    setObjectName("luvarekDockModule_" + id);
    setWindowTitle("Luvarek Dock Module " + id);
    box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(0);
    frame = new EditFrame(this);
    apply.setSingleShot(true);
    apply.setInterval(12); // at most one move per frame; the X server keeps the rest
    connect(&apply, &QTimer::timeout, this, [this] { if (pending.isValid() && pending != geometry()) setGeometry(pending); });
    live.setSingleShot(true);
    live.setInterval(110); // the content is rescaled a few times per second while resizing
    connect(&live, &QTimer::timeout, this, [this] { if (dragging() && changed) changed(this, false); });
    winId();
    mark();
}

ModuleWindow::~ModuleWindow()
{
    destroyInput();
}

xcb_window_t ModuleWindow::xid() const
{
    return xcb_window_t(windowHandle() && windowHandle()->handle() ? windowHandle()->winId() : winId());
}

double ModuleWindow::ratio() const
{
    return std::max(1.0, devicePixelRatioF());
}

// The window type is written on the panel's X connection, with a round trip, before the
// first map: luvarek-wm decides at MapRequest whether a window is a dock, a desktop
// widget or a normal client.
void ModuleWindow::mark()
{
    if (!c)
        return;
    QGuiApplication::sync();
    const xcb_window_t w = xid();
    const xcb_atom_t type = atom("_NET_WM_WINDOW_TYPE"), dockType = atom("_NET_WM_WINDOW_TYPE_DOCK");
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, type, XCB_ATOM_ATOM, 32, 1, &dockType);
    const uint32_t all = 0xffffffffu, one = 1;
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom("_NET_WM_DESKTOP"), XCB_ATOM_CARDINAL, 32, 1, &all);
    // The task list ignores the panel's own windows by this mark too.
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom("_LUVAREK_DOCK_MODULE"), XCB_ATOM_CARDINAL, 32, 1, &one);
    if (widgetRole)
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom("_LUVAREK_DESKLET"), XCB_ATOM_CARDINAL, 32, 1, &one);
    else
        xcb_delete_property(c, w, atom("_LUVAREK_DESKLET"));
    markAppearance();
    std::free(xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
}

void ModuleWindow::markAppearance()
{
    if(!c)return;
    const uint32_t one=1, noFrost=(!appearance.frost||!appearance.background||appearance.backgroundOpacity==0||empty)?1:0;
    xcb_change_property(c,XCB_PROP_MODE_REPLACE,xid(),atom("_LUVAREK_BARE"),XCB_ATOM_CARDINAL,32,1,&one);
    xcb_change_property(c,XCB_PROP_MODE_REPLACE,xid(),atom("_LUVAREK_NO_FROST"),XCB_ATOM_CARDINAL,32,1,&noFrost);
    xcb_flush(c);
}

void ModuleWindow::setAppearance(const DockAppearance &a,bool composite)
{
    if(appearance==a&&composited==composite)return;
    appearance=a;composited=composite;markAppearance();update();
}

void ModuleWindow::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    // Qt may have replaced the type while creating the platform window.
    const auto types = atom("_NET_WM_WINDOW_TYPE");
    auto *reply = xcb_get_property_reply(c, xcb_get_property(c, 0, xid(), types, XCB_ATOM_ATOM, 0, 8), nullptr);
    bool ok = false;
    if (reply && reply->format == 32 && xcb_get_property_value_length(reply) >= 4)
        ok = *static_cast<uint32_t *>(xcb_get_property_value(reply)) == atom("_NET_WM_WINDOW_TYPE_DOCK");
    std::free(reply);
    if (!ok)
        mark();
    if (input)
        syncInput();
}

void ModuleWindow::setContent(QWidget *w)
{
    if (body == w && (!w || w->parentWidget() == this)) {
        if(w) w->setVisible(!empty);
        return;
    }
    if (body && body->parentWidget() == this)
        box->removeWidget(body);
    body = w;
    if (w)
    {
        if (w->parentWidget() != this)
            w->setParent(this);
        box->addWidget(w);
        w->setVisible(!empty);
    }
    frame->raise();
    if (input)
        syncInput();
}

void ModuleWindow::setRole(bool widget, Edge e)
{
    anchored = widget ? Edge::None : e;
    if (widget == widgetRole)
    {
        updateStrut();
        return;
    }
    widgetRole = widget;
    if (widgetRole)
    {
        const uint32_t one = 1;
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, xid(), atom("_LUVAREK_DESKLET"), XCB_ATOM_CARDINAL, 32, 1, &one);
    }
    else
        xcb_delete_property(c, xid(), atom("_LUVAREK_DESKLET"));
    xcb_flush(c);
    updateStrut();
}

void ModuleWindow::updateStrut()
{
    std::vector<uint32_t> next(12, 0);
    if (!widgetRole && anchored != Edge::None && isVisible())
    {
        // Device pixels of the root window, limited to this module's columns.
        const double k = ratio();
        const QRect g = geometry();
        const QRect area = screen() ? screen()->geometry() : g;
        const QRect virt = screen() ? screen()->virtualGeometry() : area;
        const int left = int(std::lround((g.left() - virt.left()) * k));
        const int right = int(std::lround((g.right() + 1 - virt.left()) * k)) - 1;
        const int top = int(std::lround((g.top()-virt.top())*k));
        const int bottom = int(std::lround((g.bottom()+1-virt.top())*k))-1;
        // EWMH cannot reserve an internal monitor seam as a root edge.
        if (anchored == Edge::Left && area.left()==virt.left()) {
            next[0]=uint32_t(std::max(0,right+1)); next[4]=uint32_t(std::max(0,top)); next[5]=uint32_t(std::max(0,bottom));
        } else if (anchored == Edge::Right && area.right()==virt.right()) {
            next[1]=uint32_t(std::max(0,int(std::lround(virt.width()*k))-left)); next[6]=uint32_t(std::max(0,top)); next[7]=uint32_t(std::max(0,bottom));
        } else if (anchored == Edge::Top)
        {
            next[2] = uint32_t(std::max(0L, std::lround((g.bottom() + 1 - virt.top()) * k)));
            next[8] = uint32_t(std::max(0, left));
            next[9] = uint32_t(std::max(0, right));
        }
        else if (anchored == Edge::Bottom)
        {
            next[3] = uint32_t(std::max(0L, std::lround((virt.bottom() + 1 - g.top()) * k)));
            next[10] = uint32_t(std::max(0, left));
            next[11] = uint32_t(std::max(0, right));
        }
    }
    if (strutWritten && next == strut)
        return;
    strut = next;
    strutWritten = true;
    const xcb_window_t w = xid();
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom("_NET_WM_STRUT_PARTIAL"), XCB_ATOM_CARDINAL, 32, 12, strut.data());
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom("_NET_WM_STRUT"), XCB_ATOM_CARDINAL, 32, 4, strut.data());
    xcb_flush(c);
}

void ModuleWindow::setPlaceholder(bool on)
{
    if (empty == on) {
        if(body && body->isHidden()!=on) body->setVisible(!on);
        return;
    }
    empty = on;
    markAppearance();
    if (body)
        body->setVisible(!on);
    frame->outlineOnly = on;
    // Invisible and click-through until the panel unmaps it (or enters edit mode).
    if (on && !editOn)
        setMask(QRegion(0, 0, 1, 1));
    else
        clearMask();
    update();
}

void ModuleWindow::setSnapped(bool on)
{
    if (frame->snapped == on)
        return;
    frame->snapped = on;
    frame->update();
}

void ModuleWindow::setEditing(bool on, Qt::Edges allowed, bool move, bool locked)
{
    allowedEdges = allowed;
    mayMove = move;
    moduleLocked = locked;
    frame->locked = locked;
    frame->allowed = allowed;
    frame->movable = move;
    if (on == editOn)
    {
        frame->update();
        if (on)
            showCursor({}, mayMove && !moduleLocked);
        return;
    }
    editOn = on;
    if (empty)
        on ? clearMask() : setMask(QRegion(0, 0, 1, 1));
    if (!on)
    {
        if (dragging())
            finish(true);
        destroyInput();
        frame->hide();
        return;
    }
    frame->setGeometry(rect());
    frame->show();
    frame->raise();
    input = xcb_generate_id(c);
    const uint32_t mask = XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE |
                          XCB_EVENT_MASK_POINTER_MOTION | XCB_EVENT_MASK_KEY_PRESS;
    xcb_create_window(c, 0, input, xid(), 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY,
                      XCB_COPY_FROM_PARENT, XCB_CW_EVENT_MASK, &mask);
    xcb_map_window(c, input);
    syncInput();
    showCursor({}, mayMove && !moduleLocked);
}

void ModuleWindow::destroyInput()
{
    if (!input || !c)
        return;
    if (keyboard)
        xcb_ungrab_keyboard(c, XCB_CURRENT_TIME);
    keyboard = false;
    xcb_destroy_window(c, input);
    xcb_flush(c);
    input = 0;
}

void ModuleWindow::syncInput()
{
    if (!input)
        return;
    const double k = ratio();
    const uint32_t values[] = {0, 0, uint32_t(std::max(1L, std::lround(width() * k))),
                               uint32_t(std::max(1L, std::lround(height() * k))), XCB_STACK_MODE_ABOVE};
    xcb_configure_window(c, input,
                         XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH |
                             XCB_CONFIG_WINDOW_HEIGHT | XCB_CONFIG_WINDOW_STACK_MODE,
                         values);
    xcb_flush(c);
}

Qt::Edges ModuleWindow::zone(const QPoint &p) const
{
    const int side = 7, corner = 14;
    Qt::Edges e;
    const bool nearLeft = p.x() < side, nearRight = p.x() >= width() - side;
    const bool nearTop = p.y() < side, nearBottom = p.y() >= height() - side;
    const bool cornerX = p.x() < corner || p.x() >= width() - corner;
    const bool cornerY = p.y() < corner || p.y() >= height() - corner;
    if (nearLeft || (cornerY && p.x() < corner))
        e |= Qt::LeftEdge;
    if (nearRight || (cornerY && p.x() >= width() - corner))
        e |= Qt::RightEdge;
    if (nearTop || (cornerX && p.y() < corner))
        e |= Qt::TopEdge;
    if (nearBottom || (cornerX && p.y() >= height() - corner))
        e |= Qt::BottomEdge;
    // A corner needs both sides; a side alone needs to be really near it.
    const bool isCorner = (e & (Qt::LeftEdge | Qt::RightEdge)) && (e & (Qt::TopEdge | Qt::BottomEdge));
    if (!isCorner)
    {
        e = {};
        if (nearLeft) e |= Qt::LeftEdge;
        if (nearRight) e |= Qt::RightEdge;
        if (nearTop) e |= Qt::TopEdge;
        if (nearBottom) e |= Qt::BottomEdge;
    }
    e &= allowedEdges;
    return e;
}

void ModuleWindow::showCursor(Qt::Edges e, bool movable)
{
    if (!input)
        return;
    const char *n = "left_ptr";
    if (!moduleLocked)
    {
        if (e == (Qt::TopEdge | Qt::LeftEdge)) n = "top_left_corner";
        else if (e == (Qt::TopEdge | Qt::RightEdge)) n = "top_right_corner";
        else if (e == (Qt::BottomEdge | Qt::LeftEdge)) n = "bottom_left_corner";
        else if (e == (Qt::BottomEdge | Qt::RightEdge)) n = "bottom_right_corner";
        else if (e == Qt::TopEdge) n = "top_side";
        else if (e == Qt::BottomEdge) n = "bottom_side";
        else if (e == Qt::LeftEdge) n = "left_side";
        else if (e == Qt::RightEdge) n = "right_side";
        else if (movable) n = "fleur";
    }
    const xcb_cursor_t cur = cursors().get(c, n);
    if (cur == cursorShown)
        return;
    cursorShown = cur;
    xcb_change_window_attributes(c, input, XCB_CW_CURSOR, &cur);
    xcb_flush(c);
}

bool ModuleWindow::handleX(xcb_generic_event_t *ev)
{
    if (!input)
        return false;
    const uint8_t type = ev->response_type & 0x7f;
    const double k = ratio();
    if (type == XCB_BUTTON_PRESS)
    {
        auto *e = reinterpret_cast<xcb_button_press_event_t *>(ev);
        if (e->event != input)
            return false;
        const QPoint root(int(std::lround(e->root_x / k)), int(std::lround(e->root_y / k)));
        if (e->detail == 3)
        {
            // The menu opens on release: until then the X server keeps the pointer here.
            if (dragging())
                finish(true);
            else
                menuPending = true;
            return true;
        }
        if (e->detail != 1 || moduleLocked || dragging())
            return true;
        edges = zone(QPoint(int(e->event_x / k), int(e->event_y / k)));
        if (!edges && !mayMove)
            return true;
        drag = edges ? Drag::Resize : Drag::Move;
        pressRoot = root;
        start = geometry();
        pending = start;
        auto cookie = xcb_grab_keyboard(c, 0, input, e->time, XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
        xcb_discard_reply(c, cookie.sequence);
        keyboard = true;
        xcb_flush(c);
        return true;
    }
    if (type == XCB_MOTION_NOTIFY)
    {
        auto *e = reinterpret_cast<xcb_motion_notify_event_t *>(ev);
        if (e->event != input)
            return false;
        if (!dragging())
        {
            const Qt::Edges hover = zone(QPoint(int(e->event_x / k), int(e->event_y / k)));
            showCursor(hover, mayMove);
            return true;
        }
        const QPoint delta = QPoint(int(std::lround(e->root_x / k)), int(std::lround(e->root_y / k))) - pressRoot;
        QRect r = start;
        if (drag == Drag::Move)
            r.translate(delta);
        else
        {
            if (edges & Qt::LeftEdge) r.setLeft(r.left() + delta.x());
            if (edges & Qt::RightEdge) r.setRight(r.right() + delta.x());
            if (edges & Qt::TopEdge) r.setTop(r.top() + delta.y());
            if (edges & Qt::BottomEdge) r.setBottom(r.bottom() + delta.y());
        }
        if (constrain)
            r = constrain(this, r, drag == Drag::Move ? Qt::Edges{} : edges);
        pending = r;
        if (!apply.isActive())
            apply.start();
        if (drag == Drag::Resize && !live.isActive())
            live.start();
        return true;
    }
    if (type == XCB_BUTTON_RELEASE)
    {
        auto *e = reinterpret_cast<xcb_button_release_event_t *>(ev);
        if (e->event != input)
            return false;
        if (e->detail == 1 && dragging())
            finish(false);
        else if (e->detail == 3 && menuPending)
        {
            menuPending = false;
            const QPoint root(int(std::lround(e->root_x / k)), int(std::lround(e->root_y / k)));
            QTimer::singleShot(0, this, [this, root] { if (menuRequested) menuRequested(this, root); });
        }
        return true;
    }
    if (type == XCB_KEY_PRESS)
    {
        auto *e = reinterpret_cast<xcb_key_press_event_t *>(ev);
        if (e->event != input)
            return false;
        if (e->detail == 9 && dragging()) // Escape (evdev and kbd keycode 9)
            finish(true);
        return true;
    }
    return false;
}

void ModuleWindow::finish(bool cancel)
{
    apply.stop();
    live.stop();
    if (cancel)
        setGeometry(start);
    else if (pending.isValid() && pending != geometry())
        setGeometry(pending);
    drag = Drag::None;
    if (keyboard)
        xcb_ungrab_keyboard(c, XCB_CURRENT_TIME);
    keyboard = false;
    xcb_flush(c);
    setSnapped(false);
    if (changed)
        changed(this, true);
}

void ModuleWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    auto a=appearance;
    if(empty){a.background=false;a.frame=false;}
    paintAppearance(p,QRectF(rect()),palette(),a,composited,seamEdges);
}

void ModuleWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    frame->setGeometry(rect());
    frame->raise();
    syncInput();
    if (empty && !editOn)
        setMask(QRegion(0, 0, 1, 1));
}

void ModuleWindow::contextMenuEvent(QContextMenuEvent *e)
{
    if (menuRequested)
        menuRequested(this, e->globalPos());
    e->accept();
}

} // namespace luvarek::dock
