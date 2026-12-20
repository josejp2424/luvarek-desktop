// SPDX-License-Identifier: GPL-3.0-or-later
// dev30: overview of windows and desktops (Plasma's Overview, GNOME's Activities):
// every window of the current desktop as a picture, the desktops in a row on top, typing
// filters. Click a window to go to it, drag it onto a desktop to move it there, middle
// click or × closes it. Opened with Super alone, Super+W or the top-left corner; Esc, a
// click on empty space or the same key again closes it. One overlay per screen.
#pragma once
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <functional>
#include <xcb/xcb.h>

class QTimer;
class QWidget;

namespace luvarek
{
struct OverviewWindow
{
    xcb_window_t id = 0;
    QString title, app; // app: the program's name, also searched
    QIcon icon;
    QRect geometry; // of the window's contents, in root coordinates
    int desktop = 0;
    bool sticky = false, minimized = false, active = false;
};
struct OverviewState
{
    QList<OverviewWindow> windows; // in stacking or taskbar order
    int desktops = 1, current = 0;
};

// Places `sizes` in `area` as large as possible (never enlarged), in rows, each centred.
// Pure function: the choice of rows and columns that shows the most of the windows.
QList<QRect> overviewLayout(const QList<QSize> &sizes, const QRect &area, int gap);
// "Café" matches "cafe": case and accents ignored.
bool overviewMatches(const OverviewWindow &w, const QString &text);

class OverviewScreen;
class OverviewCard;
class DesktopThumb;
class Overview : public QObject
{
  public:
    explicit Overview(QObject *parent = nullptr);
    ~Overview() override;
    std::function<OverviewState()> state;
    // The picture of a window fitted in a size: live when it can be read, else the last one.
    std::function<QImage(xcb_window_t, QSize)> picture;
    std::function<void(xcb_window_t)> prepare; // start keeping its contents (redirect)
    std::function<void(xcb_window_t)> activate, closeWindow;
    std::function<void(xcb_window_t, int)> moveToDesktop;
    std::function<void(int)> switchDesktop;
    std::function<void(const QString &)> runText; // nothing matched: hand the text to the launcher
    // Another program holds the keyboard (a screen locker, a game): do not open.
    std::function<bool()> keyboardFree;
    std::function<QImage(const QRect &)> backdrop; // the screen as it is, for the background
    std::function<bool()> composited;              // a compositor draws translucency
    std::function<void()> closed;                  // for the trace

    // Read on opening; the classic overview is preserved when disabled.
    bool panoramaEnabled = false;
    int panoramaDuration = 220;

    bool isOpen() const
    {
        return !screens.isEmpty();
    }
    void open();
    void close();
    void toggle();
    void refresh(); // windows or desktops changed while open
    // For tests and the trace: the windows shown now, in order, and where (screen pixels).
    QList<xcb_window_t> shown() const;
    QRect cardRect(xcb_window_t w) const;
    QRect desktopRect(int desktop) const; // on the primary screen

  private:
    friend class OverviewScreen;
    friend class OverviewCard;
    friend class DesktopThumb;
    QList<QPointer<OverviewScreen>> screens;
    QHash<xcb_window_t, QImage> pics; // latest picture of each window
    OverviewState current;
    QString filter;
    int selected = -1; // index in shown()
    QTimer *pictures = nullptr, *onTop = nullptr;
    int rounds = 0;
    bool dragging = false, refreshPending = false;
    void finishDrag();
    void setFilter(const QString &text);
    void select(int step);
    void activateSelected();
    void updatePictures();
};
} // namespace luvarek
