// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine.hpp"
#include <QPixmap>
#include <QString>
#include <QVector>
#include <QWidget>

namespace luvarek
{
// Alt+Tab switcher drawn by the WM process. It is override-redirect, never takes
// focus and never grabs input: the engine owns the keyboard grab and the order.
class Switcher final : public QWidget
{
  public:
    explicit Switcher(Engine &engine);
    void present(const std::vector<Engine::WindowInfo> &windows, int index);
    void select(int index);
    void dismiss();

  protected:
    void paintEvent(QPaintEvent *) override;

  private:
    struct Item
    {
        QPixmap icon;
        QString title;
        bool minimized = false;
    };
    Engine &engine;
    QVector<Item> items;
    int current = 0;
    int first = 0;
    int visibleCount() const;
    void layoutWindow();
};

// Window operations menu: minimize, maximize, keep above, all desktops,
// move to desktop, move, resize, close.
void showWindowMenu(Engine &engine, xcb_window_t window, int x, int y,
                    const Engine::MenuState &state);
} // namespace luvarek
