// SPDX-License-Identifier: GPL-3.0-or-later
// Panel layout helpers and CPU monitor/separator.
#pragma once
#include <QFrame>
#include <QList>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWidget>
#include <functional>

class QLabel;
class QToolButton;

namespace luvarek
{
// Translated piece names, for Config.
QString pieceName(const QString &id);
// Moves layout[from] so that it ends up before what is now layout[before] (before may be
// layout.size(): the end). Pure function, for layout tests.
QStringList movedPiece(QStringList layout, int from, int before);

class CpuMonitor : public QWidget
{
  public:
    explicit CpuMonitor(QWidget *parent = nullptr);
    int usage() const
    {
        return history.isEmpty() ? 0 : history.last();
    }
    // One reading of /proc/stat against the previous one: 0–100, or -1 the first time.
    static int sample(quint64 &lastIdle, quint64 &lastTotal, const QString &stat = "/proc/stat");

  protected:
    void paintEvent(QPaintEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

  private:
    QTimer timer;
    QList<int> history;
    quint64 idle = 0, total = 0;
};

class PanelSeparator : public QWidget
{
  public:
    explicit PanelSeparator(QWidget *parent = nullptr);

  protected:
    void paintEvent(QPaintEvent *) override;
};

} // namespace luvarek
