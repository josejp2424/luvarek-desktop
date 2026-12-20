// SPDX-License-Identifier: GPL-3.0-or-later
// 0.1.6-dev16: the windows of the Modular Dock and of the free layout.
//
// Each module (system, categories, open applications, tray) lives in its own ARGB
// top-level window that is created once and never turned into a child again. The window
// is marked as a dock (or as a desktop widget) on the X connection of the panel before it
// is mapped, so luvarek-wm never manages it as a normal window, keeps it out of the task
// list and honours its strut.
//
// Editing (dock unlocked): an X InputOnly window covers the whole module, above every
// child window including the XEmbed tray, so a module is moved from any point of its
// surface and resized from its edges and corners. Escape or the right button cancels a
// drag. Nothing of this is used by the traditional panel or the Complete Dock.
#pragma once
#include "../core/dockappearance.hpp"
#include <QPointer>
#include <QRect>
#include <QSize>
#include <QString>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <vector>
#include <xcb/xcb.h>
class QVBoxLayout;
struct xcb_cursor_context_t;
namespace luvarek::dock {

enum class Edge { None, Top, Bottom, Left, Right };
inline bool vertical(Edge e) { return e == Edge::Left || e == Edge::Right; }

// Pure geometry, covered by tests/dock-geometry-model.cpp.
struct Snap
{
    QRect rect;
    bool snappedX = false, snappedY = false;
};
// Moves r so that, within `distance`, its sides meet the screen insets, the sides of the
// other modules (side by side with `gap`, or aligned) or the screen centre, then keeps it
// on the screen.
Snap snapMove(const QRect &r, const QRect &area, const QList<QRect> &others, int inset = 8,
              int gap = 8, int distance = 12);
// The sides being resized snap to the screen insets; the rest stays.
Snap snapResize(const QRect &r, Qt::Edges edges, const QRect &area, int inset = 8, int distance = 12);
// A module this close to the top or bottom of the screen works as a dock there.
Edge anchoredEdge(const QRect &r, const QRect &area, int reach = 24);
// A rectangle saved on a screen of another size: same relative place, same size, on the
// screen. A module anchored to an edge stays on that edge.
QRect relocate(const QRect &saved, const QSize &savedScreen, const QRect &area, int inset = 8, Edge edge = Edge::None);

// Saved state of one module, per disposition ("modular" or "free") and per screen, in
// ~/.config/luvarek/dock-layout/<disposition>.conf (a sub-folder: writing it does not
// wake the panel's watcher of the configuration folder).
struct State
{
    QRect rect;          // free layout: geometry; modular: only the height (thickness)
    QSize screen;        // the screen size when it was saved
    bool locked = false; // this module only
    bool valid = false;
    Edge edge = Edge::None;
    bool edgeSaved = false;
};
State loadState(const QString &disposition, const QString &screen, const QString &module);
void saveState(const QString &disposition, const QString &screen, const QString &module, const State &state);
void clearLayout(const QString &disposition, const QString &screen);

class EditFrame;
class ModuleWindow final : public QWidget
{
  public:
    ModuleWindow(const QString &id, QWidget *owner, xcb_connection_t *connection,
                 std::function<xcb_atom_t(const char *)> atom);
    ~ModuleWindow() override;
    const QString &id() const { return name; }
    void setContent(QWidget *w);
    void setAppearance(const DockAppearance &a,bool composite);
    void setSeamEdges(Qt::Edges edges) { if(seamEdges!=edges){seamEdges=edges;update();} }
    QWidget *content() const { return body; }
    // Dock: above normal windows, strut on its edge. Widget: below normal windows
    // (_LUVAREK_DESKLET), never a strut.
    void setRole(bool widget, Edge edge);
    bool isWidgetRole() const { return widgetRole; }
    Edge edge() const { return anchored; }
    // Writes _NET_WM_STRUT(_PARTIAL) only when it changes.
    void updateStrut();
    // Editing. allowed: the sides that may be dragged (Top|Bottom in the Modular Dock);
    // move: whether the module may be moved; locked: this module is locked.
    void setEditing(bool on, Qt::Edges allowed, bool move, bool locked);
    bool editing() const { return editOn; }
    bool dragging() const { return drag != Drag::None; }
    // Events of the shared X connection; true when the event was this module's.
    bool handleX(xcb_generic_event_t *ev);
    // Empty modules retain their geometry; the panel unmaps them when locked.
    // While editing they show an outline so they can still be taken.
    void setPlaceholder(bool on);
    bool placeholder() const { return empty; }
    void setSnapped(bool on);
    std::function<QRect(ModuleWindow *, const QRect &, Qt::Edges)> constrain;
    std::function<void(ModuleWindow *, bool final)> changed;
    std::function<void(ModuleWindow *, const QPoint &)> menuRequested;

  protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void showEvent(QShowEvent *) override;

  private:
    enum class Drag { None, Move, Resize };
    QString name;
    DockAppearance appearance;
    Qt::Edges seamEdges;
    bool composited = true;
    void markAppearance();
    xcb_connection_t *c;
    std::function<xcb_atom_t(const char *)> atom;
    QPointer<QWidget> body;
    QVBoxLayout *box;
    EditFrame *frame;
    xcb_window_t input = 0;
    xcb_cursor_t cursorShown = 0;
    bool editOn = false, mayMove = true, moduleLocked = false, empty = false, widgetRole = false,
         keyboard = false, menuPending = false;
    Qt::Edges allowedEdges;
    Edge anchored = Edge::Bottom;
    Drag drag = Drag::None;
    Qt::Edges edges;
    QPoint pressRoot;
    QRect start, pending;
    QTimer apply, live;
    std::vector<uint32_t> strut;
    bool strutWritten = false;
    xcb_window_t xid() const;
    void mark();
    void syncInput();
    void destroyInput();
    Qt::Edges zone(const QPoint &local) const;
    void showCursor(Qt::Edges e, bool movable);
    void finish(bool cancel);
    double ratio() const;
};
} // namespace luvarek::dock
