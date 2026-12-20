// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine.hpp"
#include <QPixmap>
#include <QElapsedTimer>
#include <QTimer>
#include <memory>
#include "../core/thumbnails.hpp"
#include <QString>
#include <QVector>
#include <QWidget>

class QPainter;

namespace luvarek
{
// Alt+Tab switcher drawn by the WM process. It is override-redirect, never takes
// focus and never grabs input: the engine owns the keyboard grab and the order.
class Switcher final : public QWidget
{
  public:
    explicit Switcher(Engine &engine);
    ~Switcher() override;
    void setFlow(bool enabled, int duration);
    void present(const std::vector<Engine::WindowInfo> &windows, int index);
    void select(int index);
    void dismiss();

  protected:
    void paintEvent(QPaintEvent *) override;

  private:
    struct Item
    {
        QPixmap icon, preview;
        xcb_window_t surface = 0;
        bool attempted = false;
        QString title;
        bool minimized = false;
    };
    Engine &engine;
    QVector<Item> items;
    int current = 0;
    int first = 0;
    int visibleCount() const;
    void layoutWindow();
    void paintFlow(QPainter &p);
    void captureNearby();
    void releasePreviews();
    double phase() const;
    bool flowEnabled = false, flowActive = false;
    int flowDuration = 180;
    double from = 0., to = 0.;
    QElapsedTimer motionClock;
    QTimer motionTimer;
    xcb_connection_t *previewConnection = nullptr;
    std::unique_ptr<Thumbnails> thumbnails;
};

// Window operations menu: minimize, maximize, keep above, all desktops,
// move to desktop, move, resize, close.
void showWindowMenu(Engine &engine, xcb_window_t window, int x, int y,
                    const Engine::MenuState &state);
} // namespace luvarek
