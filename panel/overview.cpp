// SPDX-License-Identifier: GPL-3.0-or-later
#include "overview.hpp"
#include "panorama.hpp"
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QSet>
#include "../core/i18n.hpp"
#include <QApplication>
#include <QDrag>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>
#include <QToolButton>
#include <QWidget>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <memory>

namespace luvarek
{
namespace
{
const char *Mime = "application/x-luvarek-window";
QString plain(const QString &s)
{
    QString out;
    for (const QChar c : s.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing)
            out += c;
    return out.toCaseFolded();
}
} // namespace

QList<QRect> overviewLayout(const QList<QSize> &sizes, const QRect &area, int gap)
{
    const int n = sizes.size();
    if (!n || area.isEmpty())
        return {};
    int bestCols = 1;
    double bestArea = -1;
    for (int cols = 1; cols <= n; ++cols)
    {
        const int rows = (n + cols - 1) / cols;
        const double cw = double(area.width() - gap * (cols - 1)) / cols,
                     ch = double(area.height() - gap * (rows - 1)) / rows;
        if (cw < 8 || ch < 8)
            break;
        double total = 0;
        for (const auto &s : sizes)
        {
            if (s.isEmpty())
                continue;
            const double k = std::min({1.0, cw / s.width(), ch / s.height()});
            total += k * s.width() * k * s.height();
        }
        if (total > bestArea * 1.0001) // the same: fewer columns (wider rows) win
        {
            bestArea = total;
            bestCols = cols;
        }
    }
    const int cols = bestCols, rows = (n + cols - 1) / cols;
    const int cw = (area.width() - gap * (cols - 1)) / cols,
              ch = (area.height() - gap * (rows - 1)) / rows;
    QList<QRect> out;
    for (int r = 0; r < rows; ++r)
    {
        const int first = r * cols, count = std::min(cols, n - first);
        // Each row centred; its cells as wide as needed, at most a cell.
        QList<QSize> fitted;
        int width = 0;
        for (int i = 0; i < count; ++i)
        {
            QSize s = sizes[first + i];
            if (s.isEmpty())
                s = QSize(cw, ch);
            const double k = std::min({1.0, double(cw) / s.width(), double(ch) / s.height()});
            fitted << QSize(std::max(1, int(s.width() * k)), std::max(1, int(s.height() * k)));
            width += cw;
        }
        width += gap * (count - 1);
        int x = area.left() + (area.width() - width) / 2;
        const int y =
            area.top() + (area.height() - (rows * ch + (rows - 1) * gap)) / 2 + r * (ch + gap);
        for (const auto &s : fitted)
        {
            out << QRect(x + (cw - s.width()) / 2, y + (ch - s.height()) / 2, s.width(),
                         s.height());
            x += cw + gap;
        }
    }
    return out;
}

bool overviewMatches(const OverviewWindow &w, const QString &text)
{
    const QString needle = plain(text.trimmed());
    if (needle.isEmpty())
        return true;
    return plain(w.title).contains(needle) || plain(w.app).contains(needle);
}

// ---------------------------------------------------------------------------
class OverviewCard : public QWidget
{
  public:
    Overview *o;
    OverviewWindow w;
    bool selected = false;
    OverviewCard(Overview *overview, const OverviewWindow &win, QWidget *parent)
        : QWidget(parent), o(overview), w(win)
    {
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::PointingHandCursor);
        closeButton = new QToolButton(this);
        closeButton->setAutoRaise(true);
        closeButton->setFocusPolicy(Qt::NoFocus);
        QIcon icon = QIcon::fromTheme("window-close-symbolic", QIcon::fromTheme("window-close"));
        closeButton->setIcon(icon);
        if (icon.isNull())
            closeButton->setText("×");
        closeButton->setToolTip(luvarek::ltr("Close"));
        closeButton->setFixedSize(28, 28);
        closeButton->hide();
        connect(closeButton, &QToolButton::clicked, this,
                [this]
                {
                    if (o->closeWindow)
                        o->closeWindow(w.id);
                });
        setToolTip(w.title);
    }

  protected:
    void resizeEvent(QResizeEvent *) override
    {
        closeButton->move(std::max(0, width() - 32), 4);
    }
    void enterEvent(QEnterEvent *) override
    {
        if (width() >= 60 && height() >= 40)
            closeButton->show();
        update();
    }
    void leaveEvent(QEvent *) override
    {
        closeButton->hide();
        update();
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton)
        {
            pressAt = e->pos();
            pressed = true;
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!(e->buttons() & Qt::LeftButton) || !pressed ||
            (e->pos() - pressAt).manhattanLength() < QApplication::startDragDistance())
            return;
        pressed = false;
        auto *drag = new QDrag(this);
        Overview *overview = o;
        overview->dragging = true;
        auto *mime = new QMimeData;
        mime->setData(Mime, QByteArray::number(qulonglong(w.id)));
        drag->setMimeData(mime);
        const QImage img = o->pics.value(w.id);
        QPixmap pm = img.isNull() ? w.icon.pixmap(64, 64)
                                  : QPixmap::fromImage(img.scaled(180, 120, Qt::KeepAspectRatio,
                                                                  Qt::SmoothTransformation));
        drag->setPixmap(pm);
        drag->setHotSpot(QPoint(pm.width() / 2, pm.height() / 2));
        drag->exec(Qt::MoveAction);
        drag->deleteLater();
        overview->finishDrag();
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (!rect().contains(e->pos()))
            return;
        if (e->button() == Qt::LeftButton && pressed)
        {
            const auto id = w.id;
            Overview *overview = o;
            overview->close(); // deletes this widget later
            if (overview->activate)
                overview->activate(id);
        }
        else if (e->button() == Qt::MiddleButton && o->closeWindow)
            o->closeWindow(w.id);
        pressed = false;
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QImage img = o->pics.value(w.id);
        const int inset = std::min(4, std::max(0, (std::min(width(), height())-1)/2));
        const QRect r = rect().adjusted(inset, inset, -inset, -inset);
        if (!img.isNull())
        {
            p.setOpacity(w.minimized ? 0.6 : 1.0);
            const QSize fitted = img.size().scaled(r.size(), Qt::KeepAspectRatio);
            p.drawImage(QRect(r.center() - QPoint(fitted.width()/2, fitted.height()/2), fitted), img);
            p.setOpacity(1);
        }
        else
        {
            p.fillRect(r, QColor(255, 255, 255, 30));
            const int s = std::min({96, r.width() / 2, r.height() / 2});
            w.icon.paint(&p, QRect(r.center() - QPoint(s / 2, s / 2), QSize(s, s)));
        }
        const auto hl = palette().color(QPalette::Highlight);
        if (selected || underMouse())
        {
            p.setPen(QPen(hl, selected ? 4 : 3));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(rect()).adjusted(2, 2, -2, -2), 6, 6);
        }
        if (r.width() < 75 || r.height() < 45)
            return;
        // The title on a pill at the bottom, with the program's icon.
        QString title = w.title.isEmpty() ? w.app : w.title;
        if (w.minimized)
            title = luvarek::ltr("%1 (minimized)").arg(title);
        QFont f = font();
        f.setBold(true);
        p.setFont(f);
        const QFontMetrics fm(f);
        const int iconSize = fm.height() + 2;
        const int textW = std::min(fm.horizontalAdvance(title) + 4, r.width() - iconSize - 40);
        const QString shown = fm.elidedText(title, Qt::ElideRight, std::max(20, textW));
        const int pillW = iconSize + 8 + fm.horizontalAdvance(shown) + 20, pillH = fm.height() + 12;
        const QRect pill(r.center().x() - pillW / 2, r.bottom() - pillH - 8, pillW, pillH);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 170));
        p.drawRoundedRect(pill, pillH / 2.0, pillH / 2.0);
        w.icon.paint(
            &p, QRect(pill.left() + 10, pill.top() + (pillH - iconSize) / 2, iconSize, iconSize));
        p.setPen(Qt::white);
        p.drawText(pill.adjusted(iconSize + 16, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, shown);
    }

  private:
    QToolButton *closeButton;
    QPoint pressAt;
    bool pressed = false;
};

// ---------------------------------------------------------------------------
class DesktopThumb : public QWidget
{
  public:
    Overview *o;
    int desktop;
    QRect screenArea;
    DesktopThumb(Overview *overview, int d, const QRect &area, QWidget *parent)
        : QWidget(parent), o(overview), desktop(d), screenArea(area)
    {
        setAcceptDrops(true);
        setCursor(Qt::PointingHandCursor);
        setToolTip(luvarek::ltr("Desktop %1").arg(d + 1));
    }

  protected:
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && rect().contains(e->pos()) && o->switchDesktop &&
            desktop != o->current.current)
            o->switchDesktop(desktop);
    }
    void dragEnterEvent(QDragEnterEvent *e) override
    {
        if (e->mimeData()->hasFormat(Mime))
        {
            hover = true;
            update();
            e->acceptProposedAction();
        }
    }
    void dragLeaveEvent(QDragLeaveEvent *) override
    {
        hover = false;
        update();
    }
    void dropEvent(QDropEvent *e) override
    {
        hover = false;
        update();
        bool valid = false;
        const auto raw = e->mimeData()->data(Mime).toULongLong(&valid);
        const auto id = xcb_window_t(raw);
        const auto known = std::find_if(o->current.windows.cbegin(), o->current.windows.cend(),
            [id](const OverviewWindow &w) { return w.id == id; });
        if (valid && raw == id && id && known != o->current.windows.cend() &&
            desktop >= 0 && desktop < o->current.desktops && o->moveToDesktop)
        {
            e->acceptProposedAction();
            o->moveToDesktop(id, desktop);
        }
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QFontMetrics fm(font());
        const QRect box = rect().adjusted(2, 2, -2, -fm.height() - 6);
        const bool current = desktop == o->current.current;
        const auto hl = palette().color(QPalette::Highlight);
        p.setPen(Qt::NoPen);
        // Opaque enough that the blurred screen behind does not look like windows on it.
        p.setBrush(current ? QColor(44, 50, 62, 240) : QColor(28, 32, 40, 235));
        p.drawRoundedRect(box, 6, 6);
        // In Panorama, real interactive cards occupy the workspace instead.
        if (!o->panoramaEnabled) {
        // Its windows, bottom of the stack first, scaled from this screen.
        const double kx = double(box.width()) / std::max(1, screenArea.width()),
                     ky = double(box.height()) / std::max(1, screenArea.height());
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(box, 6, 6);
        p.setClipPath(clip);
        for (const auto &w : o->current.windows)
        {
            if ((!w.sticky && w.desktop != desktop) || w.minimized ||
                !screenArea.intersects(w.geometry))
                continue;
            const QRect g = w.geometry.translated(-screenArea.topLeft());
            const QRect r(box.left() + int(g.x() * kx), box.top() + int(g.y() * ky),
                          std::max(2, int(g.width() * kx)), std::max(2, int(g.height() * ky)));
            const QImage img = o->pics.value(w.id);
            if (!img.isNull())
                p.drawImage(r, img);
            else
            {
                p.fillRect(r, QColor(255, 255, 255, 50));
                const int s = std::min({24, r.width(), r.height()});
                w.icon.paint(&p, QRect(r.center() - QPoint(s / 2, s / 2), QSize(s, s)));
            }
            p.setPen(QColor(0, 0, 0, 120));
            p.setBrush(Qt::NoBrush);
            p.drawRect(r);
        }
        p.restore();
        }
        if (current || hover || underMouse())
        {
            p.setPen(QPen(hl, current ? 3 : 2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(box).adjusted(1, 1, -1, -1), 6, 6);
        }
        p.setPen(Qt::white);
        p.drawText(QRect(0, box.bottom() + 4, width(), fm.height()), Qt::AlignCenter,
                   luvarek::ltr("Desktop %1").arg(desktop + 1));
    }
    void enterEvent(QEnterEvent *) override
    {
        update();
    }
    void leaveEvent(QEvent *) override
    {
        update();
    }

  private:
    bool hover = false;
};

// ---------------------------------------------------------------------------
class OverviewScreen : public QWidget
{
  public:
    Overview *o;
    QScreen *screenRef;
    bool primary;
    QImage background;
    QLineEdit *search = nullptr;
    QLabel *hint;
    QList<OverviewCard *> cards;
    QList<DesktopThumb *> desktops;
    OverviewScreen(Overview *overview, QScreen *s, bool isPrimary)
        : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::X11BypassWindowManagerHint |
                               Qt::WindowStaysOnTopHint),
          o(overview), screenRef(s), primary(isPrimary)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(o->panoramaEnabled ? "Luvarek Panorama" : "Luvarek Overview");
        setGeometry(s->geometry());
        if (o->composited && o->composited())
            setAttribute(Qt::WA_TranslucentBackground);
        else if (o->backdrop)
        {
            // The screen as it was, blurred (down and up again) and darkened.
            QImage shot = o->backdrop(s->geometry());
            if (!shot.isNull())
            {
                const QSize small = shot.size() / 16;
                background =
                    shot.scaled(small.expandedTo(QSize(8, 8)), Qt::IgnoreAspectRatio,
                                Qt::SmoothTransformation)
                        .scaled(shot.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            }
        }
        QPalette pal = palette();
        pal.setColor(QPalette::WindowText, Qt::white);
        setPalette(pal);
        if (primary)
        {
            search = new QLineEdit(this);
            search->setPlaceholderText(
                luvarek::ltr("Type to search windows…"));
            search->setClearButtonEnabled(true);
            search->setAlignment(Qt::AlignCenter);
            QFont f = search->font();
            f.setPointSizeF(f.pointSizeF() * 1.15);
            search->setFont(f);
            search->setFixedWidth(std::min(420, width() - 40));
            search->setStyleSheet(
                "QLineEdit{background:rgba(0,0,0,0.45);color:white;border:1px solid "
                "rgba(255,255,255,0.35);border-radius:16px;padding:6px 14px;}"
                "QLineEdit:focus{border:1px solid palette(highlight);}");
            QPalette sp = search->palette();
            sp.setColor(QPalette::PlaceholderText, QColor(255, 255, 255, 150));
            sp.setColor(QPalette::Text, Qt::white);
            search->setPalette(sp);
            search->installEventFilter(this);
            connect(search, &QLineEdit::textChanged, this,
                    [this](const QString &text) { o->setFilter(text); });
        }
        hint = new QLabel(this);
        hint->setAlignment(Qt::AlignCenter);
        hint->setWordWrap(true);
        QFont hf = hint->font();
        hf.setPointSizeF(hf.pointSizeF() * 1.1);
        hint->setFont(hf);
        hint->hide();
    }
    // The keyboard can only be grabbed once the window is mapped: retry for half a second.
    void grabSoon(int tries)
    {
        QTimer::singleShot(20, this,
                           [this, tries]
                           {
                               if (windowHandle() && windowHandle()->setKeyboardGrabEnabled(true))
                                   activateWindow();
                               else if (tries > 0)
                                   grabSoon(tries - 1);
                           });
    }
    QRect cardArea() const
    {
        const int top = desktopStripBottom() + 24;
        return QRect(48, top, width() - 96, height() - top - 48);
    }
    int desktopStripBottom() const
    {
        int y = search ? search->geometry().bottom() + 16 : 24;
        if (!desktops.isEmpty())
            y = desktops.first()->geometry().bottom();
        return y;
    }
    void rebuild(bool animate = false)
    {
        const QRect area = screenRef->geometry();
        // The desktops row, only when there is more than one.
        qDeleteAll(cards); // cards may be children of the workspace tiles
        cards.clear();
        qDeleteAll(desktops);
        desktops.clear();
        int y = 24;
        if (search)
        {
            search->move((width() - search->width()) / 2, y);
            y += search->sizeHint().height() + 16;
        }
        const int n = o->current.desktops;
        if (o->panoramaEnabled)
        {
            const int margin = std::min(32, std::max(8, width()/30));
            const auto tiles = panorama::grid(n, {margin, y, width()-2*margin, height()-y-margin},
                18, double(area.width()) / std::max(1, area.height()));
            for (int d = 0; d < int(tiles.size()); ++d)
            {
                const auto &r = tiles[d];
                auto *thumb = new DesktopThumb(o, d, area, this);
                thumb->setGeometry(r.x, r.y, r.w, r.h);
                thumb->show();
                desktops << thumb;
            }
        }
        else if (n > 1)
        {
            const int labelH = fontMetrics().height() + 6;
            int w = std::min(200, (width() - 96 - (n - 1) * 16) / n);
            const int h = int(w * double(area.height()) / std::max(1, area.width()));
            const int total = n * w + (n - 1) * 16;
            int x = (width() - total) / 2;
            for (int d = 0; d < n; ++d)
            {
                auto *thumb = new DesktopThumb(o, d, area, this);
                thumb->setGeometry(x, y, w, h + labelH + 4);
                thumb->show();
                desktops << thumb;
                x += w + 16;
            }
        }
        layoutCards(animate);
    }
    QList<OverviewWindow> mine() const
    {
        QList<OverviewWindow> list;
        const QRect area = screenRef->geometry();
        const bool onlyScreen = QGuiApplication::screens().size() > 1;
        for (const auto &w : o->current.windows)
        {
            if (!o->panoramaEnabled && !w.sticky && w.desktop != o->current.current)
                continue;
            if (onlyScreen)
            {
                QScreen *at = QGuiApplication::screenAt(w.geometry.center());
                if (!at)
                    at = QGuiApplication::primaryScreen();
                if (at != screenRef)
                    continue;
            }
            Q_UNUSED(area);
            if (overviewMatches(w, o->filter))
                list << w;
        }
        // Where they are on screen: top to bottom in bands, then left to right.
        const int band = std::max(1, area.height() / 3);
        std::stable_sort(list.begin(), list.end(),
                         [band](const OverviewWindow &a, const OverviewWindow &b)
                         {
                             if (a.minimized != b.minimized)
                                 return !a.minimized;
                             const int ra = a.geometry.center().y() / band,
                                       rb = b.geometry.center().y() / band;
                             return ra != rb ? ra < rb
                                             : a.geometry.center().x() < b.geometry.center().x();
                         });
        return list;
    }
    void layoutCards(bool animate = false)
    {
        qDeleteAll(cards);
        cards.clear();
        const auto list = mine();
        if (o->panoramaEnabled)
        {
            hint->hide();
            if (list.isEmpty() && !o->filter.trimmed().isEmpty())
            {
                hint->setText(luvarek::ltr("No window matches. Enter searches “%1” in the launcher.").arg(o->filter.trimmed()));
                hint->setGeometry(24, height()/2-32, width()-48, 64);
                hint->show();
                hint->raise();
            }
            for (auto *thumb : desktops)
            {
                QList<OverviewWindow> group;
                for (const auto &w : list)
                    if (panorama::workspace(w.desktop, w.sticky, o->current.current,
                                            o->current.desktops) == thumb->desktop)
                        group << w;
                const int labelH = thumb->fontMetrics().height() + 8;
                const QRect available = thumb->rect().adjusted(8, 8, -8, -labelH-5);
                const auto cells = panorama::grid(int(group.size()),
                    {available.x(), available.y(), available.width(), available.height()}, 8, 1.6);
                for (int i = 0; i < int(cells.size()); ++i)
                {
                    const auto &r = cells[i];
                    auto *card = new OverviewCard(o, group[i], thumb);
                    QSize fit = group[i].geometry.size();
                    if (fit.isEmpty()) fit = QSize(640, 400);
                    fit.scale(r.w, r.h, Qt::KeepAspectRatio);
                    fit = fit.expandedTo(QSize(1,1));
                    QRect target(r.x+(r.w-fit.width())/2, r.y+(r.h-fit.height())/2,
                                 fit.width(), fit.height());
                    card->setGeometry(target);
                    if (animate && target.width() >= 24 && target.height() >= 24)
                    {
                        const QRect start = target.adjusted(target.width()/9, target.height()/9,
                                                           -target.width()/9, -target.height()/9);
                        card->setGeometry(start);
                        auto *motion = new QPropertyAnimation(card, "geometry", card);
                        motion->setDuration(std::clamp(o->panoramaDuration, 100, 500));
                        motion->setEasingCurve(QEasingCurve::OutCubic);
                        motion->setStartValue(start);
                        motion->setEndValue(target);
                        motion->start(QAbstractAnimation::DeleteWhenStopped);
                    }
                    card->show();
                    cards << card;
                }
            }
            return;
        }
        QList<QSize> sizes;
        for (const auto &w : list)
            sizes << (w.geometry.isEmpty() ? QSize(640, 400) : w.geometry.size());
        const QRect area = cardArea();
        const auto rects = overviewLayout(sizes, area, 28);
        for (int i = 0; i < list.size() && i < rects.size(); ++i)
        {
            auto *card = new OverviewCard(o, list[i], this);
            card->setGeometry(rects[i].adjusted(-4, -4, 4, 4));
            card->show();
            cards << card;
        }
        const bool filtering = !o->filter.trimmed().isEmpty();
        if (list.isEmpty())
        {
            hint->setText(
                filtering
                    ? luvarek::ltr("No window matches. Enter searches “%1” in the launcher.")
                          .arg(o->filter.trimmed())
                    : luvarek::ltr("No windows on this desktop."));
            hint->setGeometry(area.left(), area.center().y() - 40, area.width(), 80);
            hint->show();
        }
        else
            hint->hide();
    }

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        if (!background.isNull())
        {
            p.drawImage(rect(), background);
            p.fillRect(rect(), QColor(0, 0, 0, 140));
        }
        else
            p.fillRect(rect(),
                       QColor(10, 12, 16, testAttribute(Qt::WA_TranslucentBackground) ? 190 : 255));
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && !childAt(e->pos()))
            o->close(); // a click on empty space
    }
    bool eventFilter(QObject *obj, QEvent *e) override
    {
        if (obj == search && e->type() == QEvent::KeyPress)
        {
            auto *k = static_cast<QKeyEvent *>(e);
            // Our keyboard grab keeps Super+W from the window manager: close here instead.
            // Other Super combinations are not text.
            if (k->modifiers() & Qt::MetaModifier)
            {
                if (k->key() == Qt::Key_W)
                    o->close();
                return true;
            }
            switch (k->key())
            {
            case Qt::Key_Escape:
                if (!search->text().isEmpty())
                    search->clear();
                else
                    o->close();
                return true;
            case Qt::Key_Left:
            case Qt::Key_Up:
                if (search->text().isEmpty() || k->key() == Qt::Key_Up)
                {
                    o->select(k->key() == Qt::Key_Up ? -100 : -1);
                    return true;
                }
                break;
            case Qt::Key_Right:
            case Qt::Key_Down:
                if (search->text().isEmpty() || k->key() == Qt::Key_Down)
                {
                    o->select(k->key() == Qt::Key_Down ? 100 : 1);
                    return true;
                }
                break;
            case Qt::Key_Tab:
                o->select(1);
                return true;
            case Qt::Key_Backtab:
                o->select(-1);
                return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
                o->activateSelected();
                return true;
            default:
                break;
            }
        }
        return QWidget::eventFilter(obj, e);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Escape)
            o->close();
        else
            QWidget::keyPressEvent(e);
    }
};

// ---------------------------------------------------------------------------
Overview::Overview(QObject *parent) : QObject(parent)
{
    pictures = new QTimer(this);
    connect(pictures, &QTimer::timeout, this, [this] { updatePictures(); });
    // Windows mapped while it is open (switching desktops) and the panel, which the window
    // manager keeps on top, would cover the overlays: raise them again.
    onTop = new QTimer(this);
    connect(onTop, &QTimer::timeout, this,
            [this]
            {
                for (auto &s : screens)
                    if (s)
                        s->raise();
            });
}

Overview::~Overview()
{
    close();
}

QList<xcb_window_t> Overview::shown() const
{
    QList<xcb_window_t> list;
    for (const auto &s : screens)
        if (s)
            for (auto *c : s->cards)
                list << c->w.id;
    return list;
}

QRect Overview::cardRect(xcb_window_t w) const
{
    for (const auto &s : screens)
        if (s)
            for (auto *c : s->cards)
                if (c->w.id == w)
                    return QRect(c->mapToGlobal(QPoint(0, 0)), c->size());
    return {};
}

QRect Overview::desktopRect(int desktop) const
{
    if (screens.isEmpty() || !screens.first())
        return {};
    for (auto *d : screens.first()->desktops)
        if (d->desktop == desktop)
            return QRect(d->mapToGlobal(QPoint(0, 0)), d->size());
    return {};
}

void Overview::open()
{
    if (isOpen() || !state)
        return;
    if (keyboardFree && !keyboardFree())
        return;
    current = state();
    filter.clear();
    selected = -1;
    pics.clear();
    updatePictures(); // before the overlays cover the screen: the windows are still visible
    QScreen *primary = QGuiApplication::primaryScreen();
    QList<QScreen *> list = QGuiApplication::screens();
    std::stable_partition(list.begin(), list.end(), [primary](QScreen *s) { return s == primary; });
    for (QScreen *s : list)
    {
        auto *w = new OverviewScreen(this, s, s == primary);
        screens << w;
        w->rebuild(panoramaEnabled);
    }
    for (auto &s : screens)
        s->show();
    if (!screens.isEmpty())
    {
        OverviewScreen *p = screens.first();
        p->raise();
        p->activateWindow();
        if (p->search)
            p->search->setFocus();
        p->grabSoon(25);
    }
    // Covered windows repaint once redirected: pictures again soon, then every 1.5 s.
    rounds = 0;
    pictures->start(150);
    onTop->start(200);
}

void Overview::close()
{
    if (!isOpen())
        return;
    if (dragging)
        return; // Qt is running the drag loop; do not destroy its source
    pictures->stop();
    onTop->stop();
    for (auto &s : screens)
        if (s)
        {
            if (s->windowHandle())
                s->windowHandle()->setKeyboardGrabEnabled(false);
            s->hide();
            s->deleteLater();
        }
    screens.clear();
    pics.clear();
    refreshPending = false;
    if (closed)
        closed();
}

void Overview::toggle()
{
    isOpen() ? close() : open();
}

void Overview::refresh()
{
    if (!isOpen() || !state)
        return;
    if (dragging) { refreshPending = true; return; }
    const auto keep = shown().value(selected);
    const auto next = state();
    if (panoramaEnabled && next.current == current.current && next.desktops == current.desktops &&
        next.windows.size() == current.windows.size() &&
        std::equal(next.windows.cbegin(), next.windows.cend(), current.windows.cbegin(),
            [](const OverviewWindow &a, const OverviewWindow &b) {
                return a.id == b.id && a.desktop == b.desktop && a.sticky == b.sticky &&
                    a.geometry == b.geometry && a.title == b.title && a.app == b.app &&
                    a.minimized == b.minimized;
            }))
        return;
    current = next;
    QSet<xcb_window_t> alive;
    for (const auto &w : current.windows) alive.insert(w.id);
    for (auto it = pics.begin(); it != pics.end(); )
        if (!alive.contains(it.key())) it = pics.erase(it); else ++it;
    for (auto &s : screens)
        if (s)
        {
            s->rebuild();
            s->raise();
        }
    selected = keep ? int(shown().indexOf(keep)) : -1;
    select(0);
}

void Overview::finishDrag()
{
    dragging = false;
    if (refreshPending) {
        refreshPending = false;
        QTimer::singleShot(0, this, [this] { refresh(); });
    }
}

void Overview::updatePictures()
{
    if (isOpen() && ++rounds == 1)
        pictures->setInterval(1500);
    for (const auto &w : current.windows)
    {
        if (panoramaEnabled && pics.size() >= 64 && !pics.contains(w.id))
            continue;
        const bool visible = (w.sticky || w.desktop == current.current) && !w.minimized;
        if (visible && prepare)
            prepare(w.id);
        if (picture)
        {
            const QSize limit = panoramaEnabled ? QSize(480, 300) : QSize(800, 520);
            QImage img = picture(w.id, limit);
            if (!img.isNull()) {
                if (panoramaEnabled && (img.width() > limit.width() || img.height() > limit.height()))
                    img = img.scaled(limit, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                pics.insert(w.id, img);
            }
        }
    }
    for (auto &s : screens)
        if (s)
        {
            for (auto *c : s->cards)
                c->update();
            for (auto *d : s->desktops)
                d->update();
        }
}

void Overview::setFilter(const QString &text)
{
    if (dragging) return;
    filter = text;
    for (auto &s : screens)
        if (s)
            s->layoutCards();
    selected = filter.trimmed().isEmpty() ? -1 : 0;
    select(0);
}

void Overview::select(int step)
{
    QList<OverviewCard *> all;
    for (auto &s : screens)
        if (s)
            all += s->cards;
    for (auto *c : all)
    {
        c->selected = false;
        c->update();
    }
    if (all.isEmpty() || (!step && (selected < 0 || selected >= all.size())))
    {
        selected = all.isEmpty() ? -1 : selected < 0 ? -1 : 0;
        if (selected < 0)
            return;
    }
    if (selected < 0 || selected >= all.size())
        selected = step < 0 ? int(all.size()) - 1 : 0;
    else if (std::abs(step) == 1)
        selected = (selected + step + int(all.size())) % int(all.size());
    else if (step)
    {
        // Up/down: the nearest card above or below, on the same screen.
        OverviewCard *from = all[selected];
        const QPoint c = from->mapToGlobal(from->rect().center());
        int best = -1;
        double bestD = 1e18;
        for (int i = 0; i < all.size(); ++i)
        {
            if (all[i]->window() != from->window())
                continue;
            const QPoint d = all[i]->mapToGlobal(all[i]->rect().center()) - c;
            if ((step > 0 && d.y() <= 10) || (step < 0 && d.y() >= -10))
                continue;
            const double dist = d.y() * double(d.y()) + 4.0 * d.x() * d.x();
            if (dist < bestD)
            {
                bestD = dist;
                best = i;
            }
        }
        if (best >= 0)
            selected = best;
    }
    all[selected]->selected = true;
    for (auto *c : all)
        c->update();
}

void Overview::activateSelected()
{
    const auto list = shown();
    if (list.isEmpty())
    {
        const QString text = filter.trimmed();
        close();
        if (!text.isEmpty() && runText)
            runText(text);
        return;
    }
    const auto id = list.value(std::max(0, selected));
    close();
    if (activate)
        activate(id);
}
} // namespace luvarek
