// SPDX-License-Identifier: GPL-3.0-or-later
#include "magnifier.hpp"
#include "dockvisual.hpp"
#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QFontMetricsF>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QToolButton>
#include <QWidget>
#include <QWindow>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <iostream>
namespace luvarek::dockvisual {
namespace {
constexpr const char *magnifiedProperty = "luvarekMagnified";
// Live magnifiers: a button's mark names its owner, checked before trusting it.
QSet<const Magnifier *> &liveMagnifiers()
{
    static QSet<const Magnifier *> set;
    return set;
}
void trace(const char *what)
{
    static const bool on = qEnvironmentVariableIsSet("LUVAREK_PANEL_TRACE");
    if (on)
        std::cerr << "LUVAREK_MAGNIFIER " << what << std::endl;
}
// Icons affected on each side of the pointer, as in the macOS Dock.
constexpr double falloffIcons = 3.0;
constexpr double pi = 3.14159265358979323846;
} // namespace

QVector<double> magnifiedCenters(const QVector<double> &c, const QVector<double> &b, double cursor,
                                 double zoom, double intensity, double radius, QVector<double> *sizes)
{
    const int n = int(c.size());
    QVector<double> out(n), s(n), g(n);
    if (!n || b.size() != n)
    {
        if (sizes)
            sizes->clear();
        return out;
    }
    const double pitch = n > 1 ? (c.last() - c.first()) / (n - 1) : std::max(1.0, b.first());
    const double reach = std::max(1.0, radius * pitch);
    const double h = std::clamp(intensity, 0.0, 1.0);
    for (int i = 0; i < n; ++i)
    {
        const double d = std::abs(cursor - c[i]);
        const double f = d < reach ? std::pow(std::cos(pi * d / (2 * reach)), 2) : 0.0;
        s[i] = b[i] * (1 + (zoom - 1) * h * f);
        g[i] = s[i] - b[i];
    }
    // Every icon grows around its own centre and pushes the others: the gaps between
    // icons keep their base width, so nothing overlaps.
    QVector<double> nx(n);
    nx[0] = c[0];
    for (int i = 0; i + 1 < n; ++i)
        nx[i + 1] = nx[i] + (c[i + 1] - c[i]) + (g[i] + g[i + 1]) / 2;
    // Base x -> magnified x, piecewise linear between centres.
    const auto map = [&](double u)
    {
        if (n == 1 || u <= c[0])
            return nx[0] + (u - c[0]) * (s[0] / std::max(1.0, b[0]));
        if (u >= c[n - 1])
            return nx[n - 1] + (u - c[n - 1]) * (s[n - 1] / std::max(1.0, b[n - 1]));
        const int i = int(std::upper_bound(c.begin(), c.end(), u) - c.begin()) - 1;
        const double span = c[i + 1] - c[i];
        const double t = span > 0 ? (u - c[i]) / span : 0.0;
        return nx[i] + t * (nx[i + 1] - nx[i]);
    };
    // The point under the pointer stays under the pointer.
    const double shift = cursor - map(cursor);
    for (int i = 0; i < n; ++i)
        out[i] = nx[i] + shift;
    if (sizes)
        *sizes = s;
    return out;
}

class MagnifyLayer final : public QWidget
{
  public:
    explicit MagnifyLayer(Magnifier *m)
        // Override-redirect utility window. Not Qt::ToolTip: Qt recreates a translucent
        // tooltip's X window on its first show() and the new one loses both the empty
        // input shape and our properties (the layer would eat the clicks).
        : QWidget(nullptr, Qt::Tool | Qt::BypassWindowManagerHint | Qt::FramelessWindowHint |
                               Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus |
                               Qt::NoDropShadowWindowHint),
          owner(m)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_X11DoNotAcceptFocus);
        setAutoFillBackground(false);
        setObjectName("luvarekMagnifier");
        setWindowTitle("Luvarek Magnifier");
    }
    bool marked = false;

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        owner->paint(p);
    }

  private:
    Magnifier *owner;
};

Magnifier::Magnifier(QObject *parent) : QObject(parent)
{
    liveMagnifiers().insert(this);
    fade.setEasingCurve(QEasingCurve::OutCubic);
    connect(&fade, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &v)
            {
                level = v.toDouble();
                if (layer && active)
                    layer->update();
            });
    connect(&fade, &QVariantAnimation::finished, this,
            [this]
            {
                if (leaving && level < 0.01)
                    finish();
            });
    // Safety net while magnified: Leave events can be lost (drags, grabs, a popup).
    // Never runs while the pointer is away from the row.
    poll.setInterval(60);
    connect(&poll, &QTimer::timeout, this, [this] { check(); });
}

Magnifier::~Magnifier()
{
    liveMagnifiers().remove(this);
    reset();
    for (const auto &b : std::as_const(buttons))
        if (b)
            b->removeEventFilter(this);
    for (const auto &w : std::as_const(containers))
        if (w)
            w->removeEventFilter(this);
    delete layer;
}

QWidget *Magnifier::layerWidget() const { return layer; }

bool Magnifier::magnified(const QWidget *button)
{
    if (!button)
        return false;
    const QVariant owner = button->property(magnifiedProperty);
    if (!owner.isValid())
        return false;
    const auto *m = reinterpret_cast<const Magnifier *>(owner.value<quintptr>());
    return liveMagnifiers().contains(m) && m->drawing();
}

bool Magnifier::drawing() const
{
    return active && layer && layer->isVisible() && layer->windowHandle() &&
           layer->windowHandle()->isExposed();
}

void Magnifier::mark(QToolButton *button, bool on)
{
    if (!button)
        return;
    button->setProperty(magnifiedProperty, on ? QVariant::fromValue(quintptr(this)) : QVariant());
    button->update();
}

// Hands the row over to the layer once it is really on screen: until then the buttons
// keep drawing themselves (drawn twice for a moment is invisible, drawn by nobody blinks).
void Magnifier::handOver()
{
    if (QApplication::activePopupWidget())
    {
        reset();
        return;
    }
    if (!active)
        return;
    if (!drawing())
    {
        if (++handoverTries <= 12)
            QTimer::singleShot(16, this, [this] { handOver(); });
        else
            trace("layer-not-exposed");
        return;
    }
    for (const auto &it : std::as_const(items))
        mark(it.button, true);
    if (!leaving)
        fadeTo(1.0, 150);
}

int Magnifier::edgeRoom(int baseIcon, int zoomPercent)
{
    const double z = std::clamp(zoomPercent, 100, 250) / 100.0;
    if (z <= 1.0 || baseIcon <= 0)
        return 0;
    // Worst displacement of a row end, sweeping the pointer over a long row.
    QVector<double> c, b;
    const int n = 25;
    const double pitch = baseIcon + 8;
    for (int i = 0; i < n; ++i)
    {
        c << i * pitch;
        b << baseIcon;
    }
    double worst = 0;
    for (double x = 0; x <= c.last(); x += pitch / 8)
    {
        QVector<double> s;
        const auto m = magnifiedCenters(c, b, x, z, 1.0, falloffIcons, &s);
        worst = std::max(worst, (c.first() - b.first() / 2) - (m.first() - s.first() / 2));
        worst = std::max(worst, (m.last() + s.last() / 2) - (c.last() + b.last() / 2));
    }
    return int(std::ceil(worst)) + 2;
}

void Magnifier::setButtons(const QList<QToolButton *> &list)
{
    QList<QToolButton *> current;
    for (const auto &b : std::as_const(buttons))
        if (b)
            current << b;
    if (current == list)
        return;
    reset();
    for (const auto &b : std::as_const(buttons))
        if (b)
            b->removeEventFilter(this);
    for (const auto &w : std::as_const(containers))
        if (w)
            w->removeEventFilter(this);
    buttons.clear();
    containers.clear();
    small.clear();
    large.clear();
    for (auto *b : list)
    {
        if (!b)
            continue;
        buttons << b;
        b->setMouseTracking(true);
        b->installEventFilter(this);
        // The container sees the pointer in the gaps between buttons.
        if (auto *box = b->parentWidget(); box && !containers.contains(box))
        {
            containers << box;
            box->setMouseTracking(true);
            box->installEventFilter(this);
        }
    }
}

void Magnifier::setOptions(bool enabled, int zoomPercent, bool atTop)
{
    const double z = std::clamp(zoomPercent, 100, 250) / 100.0;
    if (enabled == on && z == zoom && atTop == top)
        return;
    reset();
    on = enabled && z > 1.0;
    zoom = z;
    top = atTop;
    if (!on)
        for (const auto &b : std::as_const(buttons))
            if (b && b->property(magnifiedProperty).isValid())
                mark(b, false);
}

bool Magnifier::watches(const QObject *o) const
{
    for (const auto &b : buttons)
        if (b == o)
            return true;
    return false;
}

bool Magnifier::eventFilter(QObject *watched, QEvent *event)
{
    if (!on)
        return false;
    switch (event->type())
    {
    case QEvent::ToolTip:
        // The floating label replaces the tooltip.
        return watches(watched);
    case QEvent::Enter:
    case QEvent::MouseMove:
        track(QCursor::pos());
        break;
    case QEvent::Leave:
        QTimer::singleShot(30, this, [this] { check(); });
        break;
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
        if (layer && active)
            layer->update();
        break;
    case QEvent::Hide:
        if (active && watches(watched))
            reset();
        break;
    default:
        break;
    }
    return false;
}

QList<QList<Magnifier::Item>> Magnifier::rows() const
{
    QList<Item> all;
    for (const auto &b : buttons)
    {
        if (!b || !b->isVisible() || b->icon().isNull() || b->iconSize().width() < 4 ||
            b->visibleRegion().isEmpty())
            continue;
        Item it;
        it.button = b;
        it.slot = QRectF(QRect(b->mapToGlobal(QPoint(0, 0)), b->size()));
        it.center = it.slot.center();
        it.base = b->iconSize().width();
        all << it;
    }
    std::sort(all.begin(), all.end(),
              [](const Item &a, const Item &b) { return a.center.x() < b.center.x(); });
    QList<QList<Item>> result;
    for (const auto &it : all)
    {
        if (!result.isEmpty())
        {
            const auto &last = result.last().last();
            const double gap = it.slot.left() - last.slot.right();
            const double wide = std::max(14.0, 0.8 * std::max(it.slot.width(), last.slot.width()));
            const bool sameBand = std::abs(it.center.y() - last.center.y()) < last.slot.height() / 2;
            if (gap <= wide && sameBand)
            {
                result.last() << it;
                continue;
            }
        }
        result << QList<Item>{it};
    }
    return result;
}

QRectF Magnifier::hull(const QList<Item> &row) const
{
    QRectF r;
    for (const auto &it : row)
        r = r.isNull() ? it.slot : r.united(it.slot);
    return r.adjusted(-2, -1, 2, 1);
}

bool Magnifier::stale() const
{
    for (const auto &it : items)
        if (!it.button || !it.button->isVisible() ||
            QRectF(QRect(it.button->mapToGlobal(QPoint(0, 0)), it.button->size())) != it.slot)
            return true;
    return false;
}

void Magnifier::track(const QPoint &global)
{
    if (QApplication::activePopupWidget()) { reset(); return; }
    if (!on)
        return;
    if (active && stale())
    {
        // The row moved (scroll, a task added): measure it again without a jump.
        QList<Item> again;
        for (const auto &row : rows())
            if (hull(row).contains(global))
                again = row;
        if (again.isEmpty())
        {
            reset();
            return;
        }
        for (const auto &it : std::as_const(items))
            mark(it.button, false);
        items = again;
        placeLayer();
        if (drawing())
            for (const auto &it : std::as_const(items))
                mark(it.button, true);
    }
    if (active && !hull(items).contains(global))
    {
        for (const auto &row : rows())
            if (hull(row).contains(global))
            {
                // Straight into another row of the same bar.
                reset();
                activate(row);
                break;
            }
        if (active && !hull(items).contains(global))
        {
            leave();
            return;
        }
    }
    if (!active)
    {
        for (const auto &row : rows())
            if (hull(row).contains(global))
            {
                activate(row);
                break;
            }
        if (!active)
            return;
    }
    if (leaving)
    {
        leaving = false;
        fadeTo(1.0, 150);
    }
    if (pointer != global.x())
    {
        pointer = global.x();
        if (layer)
            layer->update();
    }
}

void Magnifier::placeLayer()
{
    if (items.isEmpty())
        return;
    const QRectF row = hull(items);
    double base = 0, minEdge = 1e9, maxEdge = -1e9;
    for (const auto &it : std::as_const(items))
    {
        base = std::max(base, it.base);
        minEdge = std::min(minEdge, it.center.y() - it.base / 2);
        maxEdge = std::max(maxEdge, it.center.y() + it.base / 2);
    }
    // Worst outward displacement: half the hovered icon plus every neighbour on one side.
    double side = 0.5;
    const double pitch = items.size() > 1
                             ? (items.last().center.x() - items.first().center.x()) / (items.size() - 1)
                             : base;
    for (int k = 1; k <= int(falloffIcons) + 1; ++k)
    {
        const double d = k * pitch, reach = falloffIcons * pitch;
        side += d < reach ? std::pow(std::cos(pi * d / (2 * reach)), 2) : 0.0;
    }
    const double extra = (zoom - 1) * base * side + 8;
    const QFontMetricsF fm(QApplication::font());
    const double labelRoom = fm.height() + 10 + 12;
    const double peak = base * zoom;
    QRectF want;
    if (top)
        want = QRectF(row.left() - extra, row.top(), row.width() + 2 * extra,
                      (minEdge + peak + labelRoom) - row.top());
    else
    {
        const double y = maxEdge - peak - labelRoom;
        want = QRectF(row.left() - extra, y, row.width() + 2 * extra, row.bottom() - y + 1);
    }
    QRect r = want.toAlignedRect();
    if (auto *screen = items.first().button ? items.first().button->screen() : nullptr)
        r = r.intersected(screen->geometry());
    layerRect = r;
    if (!layer)
    {
        layer = new MagnifyLayer(this);
        // Marked before it is ever mapped: the compositor never draws a shadow under it.
        layer->setGeometry(-64, -64, 1, 1);
        layer->winId();
        markBare(layer);
        layer->marked = true;
    }
    layer->setGeometry(layerRect);
}

void Magnifier::activate(const QList<Item> &row)
{
    if (row.isEmpty())
        return;
    items = row;
    active = true;
    leaving = false;
    level = 0;
    pointer = QCursor::pos().x();
    placeLayer();
    layer->show();
    layer->raise();
    layer->update();
    handoverTries = 0;
    trace("activate");
    QTimer::singleShot(24, this, [this] { handOver(); });
    poll.start();
}

void Magnifier::fadeTo(double target, int duration)
{
    fade.stop();
    fade.setStartValue(level);
    fade.setEndValue(target);
    fade.setDuration(std::max(1, int(duration * std::abs(target - level))));
    fade.setEasingCurve(target > level ? QEasingCurve::OutCubic : QEasingCurve::InOutCubic);
    fade.start();
}

void Magnifier::leave()
{
    if (!active || leaving)
        return;
    leaving = true;
    if (level < 0.01)
    {
        finish();
        return;
    }
    fadeTo(0.0, 180);
}

void Magnifier::check()
{
    if (QApplication::activePopupWidget()) { reset(); return; }
    if (!active)
        return;
    if (layer && !layer->isVisible())
    {
        // Something hid the layer: give the drawing back at once.
        trace("layer-lost");
        reset();
        return;
    }
    // Stay above the bar: a restack of the dock (strut change, WM) must not hide the layer.
    if (layer)
        layer->raise();
    const QPoint p = QCursor::pos();
    if (stale() || !hull(items).contains(p))
    {
        track(p);
        return;
    }
    if (leaving)
    {
        leaving = false;
        fadeTo(1.0, 150);
    }
    if (pointer != p.x())
    {
        pointer = p.x();
        if (layer)
            layer->update();
    }
}

void Magnifier::finish()
{
    if (active)
        trace("finish");
    fade.stop();
    poll.stop();
    // Every button this magnifier marked, not only the current row.
    for (const auto &b : std::as_const(buttons))
        if (b && b->property(magnifiedProperty).isValid())
            mark(b, false);
    for (const auto &it : std::as_const(items))
        mark(it.button, false);
    items.clear();
    active = false;
    leaving = false;
    level = 0;
    QTimer::singleShot(30, this,
                       [this]
                       {
                           if (!active && layer)
                               layer->hide();
                       });
}

void Magnifier::reset()
{
    if (!active && !(layer && layer->isVisible()))
        return;
    finish();
    if (layer)
        layer->hide();
}

const QPixmap &Magnifier::pixmapFor(QToolButton *b, int size, bool big)
{
    auto &cache = (big ? large : small)[b];
    const bool disabled = !b->isEnabled();
    const qint64 key = b->icon().cacheKey();
    if (cache.pixmap.isNull() || cache.key != key || cache.size != size || cache.disabled != disabled)
    {
        cache.pixmap = b->icon().pixmap(QSize(size, size), disabled ? QIcon::Disabled : QIcon::Normal);
        cache.key = key;
        cache.size = size;
        cache.disabled = disabled;
    }
    return cache.pixmap;
}

void Magnifier::paint(QPainter &p)
{
    if (items.isEmpty())
        return;
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QVector<double> centers, bases, sizes;
    for (const auto &it : std::as_const(items))
    {
        centers << it.center.x();
        bases << it.base;
    }
    const auto xs = magnifiedCenters(centers, bases, pointer, zoom, level, falloffIcons, &sizes);
    const QPointF origin = layerRect.topLeft();
    int hovered = -1;
    double nearest = 1e9;
    QRectF hoveredIcon;
    for (int i = 0; i < items.size(); ++i)
    {
        QToolButton *b = items[i].button;
        if (!b)
            continue;
        const double base = items[i].base, size = sizes[i];
        const double y = top ? items[i].center.y() - base / 2 : items[i].center.y() + base / 2 - size;
        QRectF icon(xs[i] - size / 2 - origin.x(), y - origin.y(), size, size);
        const bool big = size > base + 0.5;
        if (!big) // pixel-exact at rest, as the button itself draws it
            icon = QRectF(std::round(icon.x()), std::round(icon.y()), base, base);
        const QPixmap &pm = pixmapFor(b, big ? int(std::ceil(base * zoom)) : int(base), big);
        if (!pm.isNull())
        {
            // Keep the icon's own aspect inside the square.
            QSizeF fit = QSizeF(pm.size()).scaled(icon.size(), Qt::KeepAspectRatio);
            const QRectF target(icon.center().x() - fit.width() / 2, icon.center().y() - fit.height() / 2,
                                fit.width(), fit.height());
            p.setOpacity(b->isDown() ? 0.68 : 1.0);
            p.drawPixmap(target, pm, QRectF(pm.rect()));
            p.setOpacity(1.0);
        }
        if (decorate)
        {
            const QRectF slot = items[i].slot.translated(xs[i] - items[i].center.x() - origin.x(), -origin.y());
            decorate(b, p, icon, slot);
        }
        const double d = std::abs(pointer - xs[i]);
        if (d < nearest)
        {
            nearest = d;
            hovered = i;
            hoveredIcon = icon;
        }
    }
    if (hovered < 0 || level < 0.05 || !items[hovered].button)
        return;
    QToolButton *b = items[hovered].button;
    QString text = label ? label(b) : (b->toolTip().isEmpty() ? b->text() : b->toolTip());
    text.remove(QLatin1Char('&'));
    text = text.section(QLatin1Char('\n'), 0, 0).trimmed();
    if (text.isEmpty())
        return;
    QFont font = QApplication::font();
    font.setWeight(QFont::Medium);
    const QFontMetricsF fm(font);
    text = fm.elidedText(text, Qt::ElideRight, 320);
    const double w = fm.horizontalAdvance(text) + 22, h = fm.height() + 10;
    QRectF pill(hoveredIcon.center().x() - w / 2,
                top ? hoveredIcon.bottom() + 8 : hoveredIcon.top() - 8 - h, w, h);
    pill.moveLeft(std::clamp(pill.left(), 2.0, std::max(2.0, layerRect.width() - w - 2)));
    pill.moveTop(std::clamp(pill.top(), 1.0, std::max(1.0, layerRect.height() - h - 1)));
    const QPalette pal = QApplication::palette();
    QColor bg = pal.color(QPalette::Window), edge = pal.color(QPalette::WindowText);
    bg.setAlpha(236);
    edge.setAlpha(48);
    p.setOpacity(std::clamp((level - 0.35) / 0.65, 0.0, 1.0));
    p.setPen(QPen(edge, 1));
    p.setBrush(bg);
    p.drawRoundedRect(pill.adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);
    p.setFont(font);
    p.setPen(pal.color(QPalette::WindowText));
    p.drawText(pill, Qt::AlignCenter, text);
    p.setOpacity(1.0);
}
} // namespace luvarek::dockvisual
