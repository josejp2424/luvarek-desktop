// SPDX-License-Identifier: GPL-3.0-or-later
// dev30: what Plasma shows when the pointer rests on a task: a picture of each window of
// the group (click to activate, × or middle click to close) and, when the program is a
// media player, its track and playback buttons. It never takes the keyboard focus.
#pragma once
#include "mpris.hpp"
#include <QFrame>
#include <QIcon>
#include <QImage>
#include <QTimer>
#include <functional>
#include <optional>
#include <xcb/xcb.h>

class QGridLayout;
class QLabel;
class QToolButton;

namespace luvarek
{
struct PreviewItem
{
    xcb_window_t id = 0;
    QString title;
    QImage image; // empty: the icon is drawn instead
    QIcon icon;
    bool active = false, minimized = false;
};

class TaskPreview : public QFrame
{
  public:
    explicit TaskPreview(QWidget *parent = nullptr);
    // Above (or below, for a top panel) `anchor`, kept inside its screen.
    void showFor(QWidget *anchor, bool panelOnTop, const QList<PreviewItem> &items,
                 const std::optional<MediaPlayer> &player);
    // Same windows, new pictures or titles: no relayout of the position.
    void updateItems(const QList<PreviewItem> &items);
    void setPlayer(const std::optional<MediaPlayer> &player);
    QWidget *anchor() const
    {
        return anchorWidget;
    }
    QList<xcb_window_t> windows() const;
    bool hasPlayer() const;
    QPoint playButtonCenter() const; // screen pixels, for tests
    void hideSoon(int ms = 300);     // the pointer left the task; it may be on its way here
    void cancelHide();
    static constexpr QSize Thumb{220, 140};

    std::function<void(xcb_window_t)> activate, closeWindow;
    std::function<void(const QString &service, int action)>
        media; // -1 previous, 0 play/pause, 1 next
    std::function<void()> hidden;

  protected:
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void hideEvent(QHideEvent *) override;
    void paintEvent(QPaintEvent *) override;

  private:
    QWidget *anchorWidget = nullptr;
    bool onTop = false;
    QGridLayout *grid;
    QWidget *mediaRow;
    QLabel *track;
    QToolButton *prev, *play, *next;
    QString service;
    QTimer hideTimer;
    void rebuild(const QList<PreviewItem> &items);
    void place();
};
} // namespace luvarek
