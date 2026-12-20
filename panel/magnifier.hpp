// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// 0.1.6-dev3: macOS-style continuous icon magnification.
//
// One input-transparent ARGB window ("layer") draws every icon of the hovered row,
// scaled by the distance between the pointer and each icon centre. The real buttons
// stay where they are (clicks, drag, context menus and previews are untouched); while
// the row is magnified they paint nothing and the layer paints them instead.
//
// The layout keeps the point under the pointer fixed, so the icon drawn under the
// pointer is always the button that receives the click. Neighbours move apart
// instead of overlapping. Needs only a compositor with ARGB windows: it works with
// the XRender and OpenGL backends alike (no OpenGL calls; QPainter raster).
#include <QHash>
#include <QList>
#include <QObject>
#include <QPixmap>
#include <QPointer>
#include <QRectF>
#include <QTimer>
#include <QVariantAnimation>
#include <QVector>
#include <functional>
class QPainter;
class QToolButton;
class QWidget;
namespace luvarek::dockvisual {
class MagnifyLayer;
// Pure layout, separated for the tests. centers: base icon centres (ascending x),
// bases: base icon sizes, cursor: pointer x, zoom: peak factor (1.5 = 150 %),
// intensity: 0..1 (enter/leave fade), radius: falloff in icons on each side.
// Returns the magnified centres and writes the magnified sizes to sizes.
QVector<double> magnifiedCenters(const QVector<double> &centers, const QVector<double> &bases,
                                 double cursor, double zoom, double intensity, double radius,
                                 QVector<double> *sizes);
class Magnifier final : public QObject
{
  public:
    explicit Magnifier(QObject *parent = nullptr);
    ~Magnifier() override;
    // Buttons in any order and in any containers of the same window; rows are
    // found from their geometry (a wide gap starts another row).
    void setButtons(const QList<QToolButton *> &buttons);
    // atTop: the bar is at the top of the screen, icons grow downwards.
    void setOptions(bool enabled, int zoomPercent, bool atTop);
    bool enabled() const { return on; }
    bool isActive() const { return active; }
    QWidget *layerWidget() const;
    // Stops at once and gives the drawing back to the buttons.
    void reset();
    // True while the layer draws this button: its paintEvent must draw nothing.
    // 0.1.6-dev13: only while its magnifier is alive and active and the layer is mapped
    // and exposed, so a button can never stay blank when nothing draws it instead.
    static bool magnified(const QWidget *button);
    // The layer is on screen (mapped, exposed) and drawing this magnifier's row.
    bool drawing() const;
    // Room to keep free on each side of a magnified row so that its ends never
    // cover the neighbouring panel pieces (the ends move outwards while zoomed).
    static int edgeRoom(int baseIcon, int zoomPercent);
    // Extra marks (running dot, window count) drawn after each icon.
    // icon: magnified icon rectangle; slot: the button rectangle moved with the icon.
    std::function<void(QToolButton *, QPainter &, const QRectF &icon, const QRectF &slot)> decorate;
    // Text of the floating label; by default the tooltip, else the button text.
    std::function<QString(QToolButton *)> label;
    void paint(QPainter &p);
    // Test hook: moves the pointer as if the mouse were at this global point.
    void pointerAt(const QPoint &global) { track(global); }
    double intensity() const { return level; }

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

  private:
    struct Item
    {
        QPointer<QToolButton> button;
        QRectF slot;      // global button rectangle
        QPointF center;   // global icon centre
        double base = 0;  // base icon size
    };
    struct Cache
    {
        qint64 key = 0;
        int size = 0;
        bool disabled = false;
        QPixmap pixmap;
    };
    QList<QPointer<QToolButton>> buttons;
    QList<QPointer<QWidget>> containers;
    bool on = false, top = false, active = false, leaving = false;
    double zoom = 1.5, level = 0, pointer = 0;
    QList<Item> items;
    QRect layerRect;
    MagnifyLayer *layer = nullptr;
    QVariantAnimation fade;
    QTimer poll;
    QHash<const QToolButton *, Cache> small, large;
    int handoverTries = 0;
    void handOver();
    void mark(QToolButton *button, bool on);
    bool watches(const QObject *o) const;
    QList<QList<Item>> rows() const;
    QRectF hull(const QList<Item> &row) const;
    void track(const QPoint &global);
    void activate(const QList<Item> &row);
    void leave();
    void finish();
    void check();
    bool stale() const;
    void placeLayer();
    void fadeTo(double target, int duration);
    const QPixmap &pixmapFor(QToolButton *b, int size, bool big);
};
} // namespace luvarek::dockvisual
