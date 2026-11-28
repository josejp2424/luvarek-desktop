// SPDX-License-Identifier: GPL-3.0-or-later
#include "taskpreview.hpp"
#include "../core/i18n.hpp"
#include <QEnterEvent>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>

namespace luvarek
{
namespace
{
QIcon themed(const char *name, const char *fallback)
{
    QIcon i = QIcon::fromTheme(QString::fromLatin1(name));
    return i.isNull() ? QIcon::fromTheme(QString::fromLatin1(fallback)) : i;
}

class PreviewCard : public QWidget
{
  public:
    PreviewItem item;
    std::function<void()> clicked, closed;
    explicit PreviewCard(const PreviewItem &i, QWidget *parent) : QWidget(parent), item(i)
    {
        setAttribute(Qt::WA_Hover);
        setMouseTracking(true);
        const int text = fontMetrics().height();
        setFixedSize(TaskPreview::Thumb.width() + 16, TaskPreview::Thumb.height() + text + 22);
        closeButton = new QToolButton(this);
        closeButton->setAutoRaise(true);
        closeButton->setIcon(themed("window-close-symbolic", "window-close"));
        if (closeButton->icon().isNull())
            closeButton->setText("×");
        closeButton->setToolTip(luvarek::ltr("Close"));
        closeButton->setFocusPolicy(Qt::NoFocus);
        closeButton->setFixedSize(22, 22);
        closeButton->move(width() - 26, 4);
        closeButton->hide();
        QObject::connect(closeButton, &QToolButton::clicked, this,
                         [this]
                         {
                             if (closed)
                                 closed();
                         });
        setToolTip(item.title);
    }
    void setItem(const PreviewItem &i)
    {
        item = i;
        setToolTip(item.title);
        update();
    }

  protected:
    void enterEvent(QEnterEvent *e) override
    {
        closeButton->show();
        QWidget::enterEvent(e);
    }
    void leaveEvent(QEvent *e) override
    {
        closeButton->hide();
        QWidget::leaveEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (!rect().contains(e->pos()))
            return;
        if (e->button() == Qt::LeftButton && clicked)
            clicked();
        else if (e->button() == Qt::MiddleButton && closed)
            closed();
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto pal = palette();
        const bool hover = underMouse();
        if (hover || item.active)
        {
            QColor bg = pal.color(QPalette::Highlight);
            bg.setAlpha(hover ? 70 : 40);
            p.setPen(item.active ? QPen(pal.color(QPalette::Highlight), 1.5) : Qt::NoPen);
            p.setBrush(bg);
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 6, 6);
        }
        const QRect area(8, 8, TaskPreview::Thumb.width(), TaskPreview::Thumb.height());
        if (!item.image.isNull())
        {
            QSize s = item.image.size().scaled(area.size(), Qt::KeepAspectRatio);
            if (item.image.width() <= area.width() && item.image.height() <= area.height())
                s = item.image.size();
            const QRect r(area.center() - QPoint(s.width() / 2, s.height() / 2), s);
            p.setOpacity(item.minimized ? 0.55 : 1.0);
            p.drawImage(r, item.image);
            p.setOpacity(1);
            p.setPen(QPen(pal.color(QPalette::Mid), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5));
        }
        else
        {
            const int s = 64;
            item.icon.paint(&p, QRect(area.center() - QPoint(s / 2, s / 2), QSize(s, s)));
        }
        QString title = item.title;
        if (item.minimized)
            title = luvarek::ltr("%1 (minimized)").arg(title);
        p.setPen(pal.color(QPalette::WindowText));
        const QRect text(8, area.bottom() + 6, width() - 16, fontMetrics().height());
        p.drawText(text, Qt::AlignCenter,
                   fontMetrics().elidedText(title, Qt::ElideRight, text.width()));
    }

  private:
    QToolButton *closeButton;
};
} // namespace

TaskPreview::TaskPreview(QWidget *parent)
    : QFrame(parent, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setObjectName("taskPreview");
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(8, 8, 8, 8);
    box->setSpacing(6);
    grid = new QGridLayout;
    grid->setSpacing(4);
    box->addLayout(grid);
    mediaRow = new QWidget;
    auto *m = new QHBoxLayout(mediaRow);
    m->setContentsMargins(6, 2, 6, 2);
    track = new QLabel;
    track->setTextFormat(Qt::PlainText);
    m->addWidget(track, 1);
    auto button = [&](const char *icon, const char *fallback, const QString &text, int action)
    {
        auto *b = new QToolButton;
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setIcon(themed(icon, fallback));
        if (b->icon().isNull())
            b->setText(text);
        b->setIconSize(QSize(20, 20));
        QObject::connect(b, &QToolButton::clicked, this,
                         [this, action]
                         {
                             if (media && !service.isEmpty())
                                 media(service, action);
                         });
        m->addWidget(b);
        return b;
    };
    prev = button("media-skip-backward-symbolic", "media-skip-backward", "⏮", -1);
    play = button("media-playback-start-symbolic", "media-playback-start", "▶", 0);
    next = button("media-skip-forward-symbolic", "media-skip-forward", "⏭", 1);
    prev->setToolTip(luvarek::ltr("Previous"));
    next->setToolTip(luvarek::ltr("Next"));
    box->addWidget(mediaRow);
    mediaRow->hide();
    hideTimer.setSingleShot(true);
    QObject::connect(&hideTimer, &QTimer::timeout, this, &QWidget::hide);
}

bool TaskPreview::hasPlayer() const
{
    return !service.isEmpty() && mediaRow->isVisibleTo(this);
}

QPoint TaskPreview::playButtonCenter() const
{
    return play->mapToGlobal(play->rect().center());
}

QList<xcb_window_t> TaskPreview::windows() const
{
    QList<xcb_window_t> list;
    for (int i = 0; i < grid->count(); ++i)
        if (auto *c = dynamic_cast<PreviewCard *>(grid->itemAt(i)->widget()))
            list << c->item.id;
    return list;
}

void TaskPreview::rebuild(const QList<PreviewItem> &items)
{
    while (auto *it = grid->takeAt(0))
    {
        if (auto *w = it->widget())
        {
            w->hide();
            w->deleteLater();
        }
        delete it;
    }
    const int columns = items.size() <= 4 ? int(items.size()) : (items.size() <= 8 ? 4 : 5);
    for (int i = 0; i < items.size(); ++i)
    {
        auto *card = new PreviewCard(items[i], this);
        const auto id = items[i].id;
        card->clicked = [this, id]
        {
            hide();
            if (activate)
                activate(id);
        };
        card->closed = [this, id]
        {
            if (closeWindow)
                closeWindow(id);
        };
        grid->addWidget(card, i / std::max(1, columns), i % std::max(1, columns));
        card->show(); // in an open preview the layout would only show it later (queued)
    }
}

void TaskPreview::updateItems(const QList<PreviewItem> &items)
{
    QList<xcb_window_t> ids;
    for (const auto &i : items)
        ids << i.id;
    if (ids != windows())
    {
        rebuild(items);
        if (isVisible())
            place();
        return;
    }
    for (int i = 0; i < grid->count(); ++i)
        if (auto *c = dynamic_cast<PreviewCard *>(grid->itemAt(i)->widget()))
            c->setItem(items.value(i));
}

void TaskPreview::setPlayer(const std::optional<MediaPlayer> &player)
{
    const bool had = mediaRow->isVisible();
    if (!player || !player->canControl)
    {
        service.clear();
        mediaRow->setVisible(false);
    }
    else
    {
        service = player->service;
        QString text = player->title.isEmpty() ? player->identity : player->title;
        if (!player->artist.isEmpty())
            text += " — " + player->artist;
        track->setText(fontMetrics().elidedText(text, Qt::ElideRight, 360));
        track->setToolTip(text);
        prev->setEnabled(player->canPrevious);
        next->setEnabled(player->canNext);
        play->setEnabled(player->playing() ? player->canPause : player->canPlay);
        play->setIcon(player->playing()
                          ? themed("media-playback-pause-symbolic", "media-playback-pause")
                          : themed("media-playback-start-symbolic", "media-playback-start"));
        if (play->icon().isNull())
            play->setText(player->playing() ? "⏸" : "▶");
        play->setToolTip(player->playing() ? luvarek::ltr("Pause") : luvarek::ltr("Play"));
        mediaRow->setVisible(true);
    }
    if (had != mediaRow->isVisible() && isVisible())
        place();
}

void TaskPreview::showFor(QWidget *a, bool panelOnTop, const QList<PreviewItem> &items,
                          const std::optional<MediaPlayer> &player)
{
    cancelHide();
    anchorWidget = a;
    onTop = panelOnTop;
    QList<xcb_window_t> ids;
    for (const auto &i : items)
        ids << i.id;
    if (ids != windows())
        rebuild(items);
    else
        updateItems(items);
    setPlayer(player);
    place();
    show();
    raise();
}

void TaskPreview::place()
{
    if (!anchorWidget)
        return;
    layout()->activate();
    adjustSize();
    const QRect a(anchorWidget->mapToGlobal(QPoint(0, 0)), anchorWidget->size());
    QScreen *screen = QGuiApplication::screenAt(a.center());
    const QRect area = screen ? screen->geometry() : QRect(0, 0, 1920, 1080);
    int x = a.center().x() - width() / 2;
    int y = onTop ? a.bottom() + 4 : a.top() - height() - 4;
    x = std::clamp(x, area.left() + 4, std::max(area.left() + 4, area.right() - width() - 3));
    y = std::clamp(y, area.top(), std::max(area.top(), area.bottom() - height() + 1));
    move(x, y);
}

void TaskPreview::hideSoon(int ms)
{
    if (isVisible())
        hideTimer.start(ms);
}

void TaskPreview::cancelHide()
{
    hideTimer.stop();
}

void TaskPreview::enterEvent(QEnterEvent *e)
{
    cancelHide();
    QFrame::enterEvent(e);
}

void TaskPreview::leaveEvent(QEvent *e)
{
    hideSoon();
    QFrame::leaveEvent(e);
}

void TaskPreview::hideEvent(QHideEvent *e)
{
    hideTimer.stop();
    QFrame::hideEvent(e);
    if (hidden)
        hidden();
}

void TaskPreview::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto pal = palette();
    // Square corners: without a compositor anything outside a rounded shape shows black.
    p.setPen(QPen(pal.color(QPalette::Mid), 1));
    p.setBrush(pal.color(QPalette::Window));
    p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
}
} // namespace luvarek
