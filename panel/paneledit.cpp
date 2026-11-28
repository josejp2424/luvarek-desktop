// SPDX-License-Identifier: GPL-3.0-or-later
#include "paneledit.hpp"
#include "../core/i18n.hpp"
#include "panelsettings.hpp"
#include <QFile>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QStandardPaths>
#include <QToolButton>

namespace luvarek
{
namespace
{
} // namespace

QString pieceName(const QString &id)
{
    return pieces::name(id);
}

QStringList movedPiece(QStringList layout, int from, int before)
{
    if (from < 0 || from >= layout.size() || before < 0 || before > layout.size() ||
        before == from || before == from + 1)
        return layout;
    const QString id = layout.takeAt(from);
    if (before > from)
        --before;
    layout.insert(before, id);
    return layout;
}

// ---------------------------------------------------------------------------
int CpuMonitor::sample(quint64 &lastIdle, quint64 &lastTotal, const QString &stat)
{
    QFile f(stat);
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    const QList<QByteArray> fields = f.readLine().simplified().split(' ');
    if (fields.size() < 5 || fields[0] != "cpu")
        return -1;
    quint64 total = 0, idle = 0;
    for (int i = 1; i < fields.size() && i <= 8; ++i)
    {
        const quint64 v = fields[i].toULongLong();
        total += v;
        if (i == 4 || i == 5) // idle, iowait
            idle += v;
    }
    const bool first = lastTotal == 0;
    const quint64 dTotal = total - lastTotal, dIdle = idle - lastIdle;
    lastTotal = total;
    lastIdle = idle;
    if (first || dTotal == 0 || total < dTotal)
        return -1;
    return int(std::clamp<qint64>(100 - qint64((100 * dIdle + dTotal / 2) / dTotal), 0, 100));
}

CpuMonitor::CpuMonitor(QWidget *parent) : QWidget(parent)
{
    setFixedWidth(46);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    setCursor(Qt::PointingHandCursor);
    sample(idle, total);
    connect(&timer, &QTimer::timeout, this,
            [this]
            {
                const int v = sample(idle, total);
                if (v < 0)
                    return;
                history << v;
                while (history.size() > 14)
                    history.removeFirst();
                setToolTip(luvarek::ltr("CPU: %1 %").arg(v));
                update();
            });
    timer.start(1500);
}

void CpuMonitor::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect r = rect().adjusted(2, 6, -2, -6);
    QColor bg = palette().color(QPalette::WindowText);
    bg.setAlpha(28);
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(r, 3, 3);
    const QColor accent = palette().color(QPalette::Highlight);
    const int n = 14;
    const double w = double(r.width() - 2) / n;
    for (int i = 0; i < history.size(); ++i)
    {
        const int v = history[history.size() - 1 - i];
        const double h = std::max(1.0, (r.height() - 2) * v / 100.0); // idle still shows
        const double x = r.right() - 1 - (i + 1) * w;
        p.fillRect(QRectF(x + 0.5, r.bottom() - h, w - 1, h), accent);
    }
}

void CpuMonitor::mouseReleaseEvent(QMouseEvent *e)
{
    // Essora Monitor when installed (processes, memory, disks); nothing otherwise.
    if (e->button() == Qt::LeftButton && rect().contains(e->pos()))
        if (const QString monitor = QStandardPaths::findExecutable("essora-monitor");
            !monitor.isEmpty())
            QProcess::startDetached(monitor, {});
}

PanelSeparator::PanelSeparator(QWidget *parent) : QWidget(parent)
{
    setFixedWidth(9);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
}

void PanelSeparator::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    QColor c = palette().color(QPalette::WindowText);
    c.setAlpha(70);
    p.setPen(QPen(c, 1));
    p.drawLine(width() / 2, 8, width() / 2, height() - 8);
}

} // namespace luvarek
