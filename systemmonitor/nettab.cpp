// SPDX-License-Identifier: GPL-3.0-or-later
// Network tab (Luvarek addition, in the same card style): total traffic history and
// per-interface counters from /proc/net/dev.
#include "i18n.hpp"
#include "monitor.hpp"
#include "widgets.hpp"

#include <QFile>
#include <QHeaderView>
#include <QLocale>
#include <QTreeWidget>
#include <QVBoxLayout>

using luvarek::ltr;

namespace luvarek::monitor
{
NetworkTab::NetworkTab(QWidget *parent) : QScrollArea(parent)
{
    auto outer = new QWidget;
    auto v = new QVBoxLayout(outer);
    v->setContentsMargins(12, 12, 12, 12);
    v->setSpacing(10);
    graph_ = new Graph(ltr("Network activity"), QStringLiteral("KB/s"), {ltr("Received"), ltr("Sent")},
                       {Graph::Accent, Graph::Warning}, 0);
    v->addWidget(new Card(QString(), graph_));
    table_ = new QTreeWidget;
    table_->setHeaderLabels({ltr("Interface"), ltr("Received"), ltr("Sent"), ltr("Download"), ltr("Upload")});
    table_->setRootIsDecorated(false);
    table_->setUniformRowHeights(true);
    table_->header()->setSectionResizeMode(QHeaderView::Stretch);
    table_->setMinimumHeight(220);
    v->addWidget(new Card(ltr("Network"), table_), 1);
    setWidget(outer);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
}

void NetworkTab::tick()
{
    QFile f(QStringLiteral("/proc/net/dev"));
    if (!f.open(QIODevice::ReadOnly))
        return;
    double secs = elapsed_.isValid() ? elapsed_.nsecsElapsed() / 1e9 : 0;
    elapsed_.start();
    QHash<QString, QPair<quint64, quint64>> next;
    double rxRate = 0, txRate = 0;
    table_->clear();
    for (const auto &line : QString::fromLatin1(f.readAll()).split('\n'))
    {
        if (!line.contains(':'))
            continue;
        QString name = line.section(':', 0, 0).trimmed();
        auto c = line.section(':', 1).simplified().split(' ');
        if (c.size() < 16)
            continue;
        quint64 rx = c[0].toULongLong(), tx = c[8].toULongLong();
        next[name] = {rx, tx};
        QString down = QStringLiteral("—"), up = QStringLiteral("—");
        if (previous_.contains(name) && secs > 0)
        {
            auto o = previous_.value(name);
            double r = rx >= o.first ? (rx - o.first) / secs / 1024.0 : 0, t = tx >= o.second ? (tx - o.second) / secs / 1024.0 : 0;
            down = QLocale().toString(r, 'f', 1) + " KB/s";
            up = QLocale().toString(t, 'f', 1) + " KB/s";
            if (name != QLatin1String("lo"))
                rxRate += r, txRate += t;
        }
        new QTreeWidgetItem(table_, {name, formatIec(rx), formatIec(tx), down, up});
    }
    if (!previous_.isEmpty() && secs > 0)
        graph_->push({rxRate, txRate});
    previous_ = next;
}

void NetworkTab::setActive(bool active)
{
    if (!active)
    {
        timer_.stop();
        previous_.clear();
        elapsed_.invalidate();
        return;
    }
    if (timer_.isActive())
        return;
    tick();
    timer_.start();
}
} // namespace luvarek::monitor
