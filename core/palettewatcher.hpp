// SPDX-License-Identifier: GPL-3.0-or-later
// dev27-fix2: call back when the application palette changes (theme switched live).
#pragma once
#include <QApplication>
#include <QEvent>
#include <functional>
namespace luvarek
{
class PaletteWatcher final : public QObject
{
  public:
    explicit PaletteWatcher(std::function<void()> changed, QObject *parent = qApp)
        : QObject(parent), changed_(std::move(changed))
    {
        qApp->installEventFilter(this);
    }

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange && changed_)
            changed_();
        return QObject::eventFilter(watched, event);
    }

  private:
    std::function<void()> changed_;
};
} // namespace luvarek
