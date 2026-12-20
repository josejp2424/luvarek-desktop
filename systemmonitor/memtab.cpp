// SPDX-License-Identifier: GPL-3.0-or-later
// Memory tab: RAM, swap, zram (algorithm, compression) and the wear of the disk that
// holds the swap. Port of mem_tab.c of the GTK3 Essora Monitor.
#include "i18n.hpp"
#include "monitor.hpp"
#include "widgets.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QSet>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <unistd.h>

using luvarek::ltr;

namespace luvarek::monitor
{
namespace
{
QString readTrim(const QString &p)
{
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

QHash<QString, quint64> keyValues(const QString &path, bool kib)
{
    QHash<QString, quint64> m;
    for (const auto &line : readTrim(path).split('\n'))
    {
        auto c = line.simplified().split(' ');
        if (c.size() < 2)
            continue;
        QString k = c[0];
        if (k.endsWith(':'))
            k.chop(1);
        m[k] = c[1].toULongLong() * (kib ? 1024ULL : 1ULL);
    }
    return m;
}

QString zramDetail(const QString &name, quint64 *orig)
{
    QString alg = readTrim("/sys/block/" + name + "/comp_algorithm");
    int l = alg.indexOf('['), r = alg.indexOf(']');
    QString sel = (l >= 0 && r > l) ? alg.mid(l + 1, r - l - 1) : (alg.isEmpty() ? QStringLiteral("?") : alg);
    auto mm = readTrim("/sys/block/" + name + "/mm_stat").simplified().split(' ');
    quint64 o = mm.size() > 0 ? mm[0].toULongLong() : 0, c = mm.size() > 1 ? mm[1].toULongLong() : 0,
            u = mm.size() > 2 ? mm[2].toULongLong() : 0;
    if (orig)
        *orig = o;
    if (!o || !c)
        return ltr("%1 · empty for now").arg(sel);
    return ltr("%1 · %2 compressed to %3 (%4:1) · actual RAM used: %5")
        .arg(sel, formatIec(o), formatIec(c), QLocale().toString(double(o) / double(c), 'f', 1), formatIec(u));
}
} // namespace

MemoryTab::MemoryTab(QWidget *parent) : QScrollArea(parent)
{
    auto outer = new QWidget;
    auto v = new QVBoxLayout(outer);
    v->setContentsMargins(12, 12, 12, 12);
    v->setSpacing(10);

    auto row = new QHBoxLayout;
    row->setSpacing(12);
    ram_ = new Gauge(ltr("RAM memory"), true);
    swap_ = new Gauge(ltr("Swap used"), true);
    wear_ = new Gauge(ltr("Swap wear"), false);
    for (auto g : {ram_, swap_, wear_})
        row->addWidget(g, 1);
    auto summary = new Card(ltr("Summary"));
    summary->setChildLayout(row);
    v->addWidget(summary);

    usage_ = new Graph(ltr("Memory usage"), QStringLiteral("%"), {QStringLiteral("RAM"), QStringLiteral("Swap")},
                       {Graph::Accent, Graph::Warning}, 100.0);
    swapIo_ = new Graph(ltr("Swap activity"), QStringLiteral("KB/s"), {ltr("In"), ltr("Out")},
                        {Graph::Accent, Graph::Warning}, 0);
    auto graphs = new QHBoxLayout;
    graphs->setSpacing(12);
    graphs->addWidget(usage_, 1);
    graphs->addWidget(swapIo_, 1);
    auto graphCard = new Card(QString());
    graphCard->setChildLayout(graphs);
    v->addWidget(graphCard);

    auto details = new Card(ltr("Memory details"));
    details->setChildLayout(infoGrid({ltr("Total RAM"), ltr("In use (excluding cache)"), ltr("Available"),
                                      ltr("Cache + buffers"), ltr("Shared (shmem)"), ltr("Total swap"), ltr("Swap used"),
                                      ltr("Sent to swap since boot")},
                                     info_, 2));
    v->addWidget(details);

    swaps_ = new QTreeWidget;
    swaps_->setHeaderLabels({ltr("Device"), ltr("Type"), ltr("Size"), ltr("Used"), ltr("Priority"), ltr("Details")});
    swaps_->setRootIsDecorated(false);
    swaps_->setUniformRowHeights(true);
    swaps_->setTextElideMode(Qt::ElideRight);
    for (int i = 0; i < 5; ++i)
        swaps_->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    swaps_->header()->setSectionResizeMode(5, QHeaderView::Stretch);
    swaps_->setMinimumHeight(130);
    v->addWidget(new Card(ltr("Swap and zram"), swaps_), 1);

    setWidget(outer);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
}

void MemoryTab::tick()
{
    auto m = keyValues(QStringLiteral("/proc/meminfo"), true);
    quint64 total = m.value("MemTotal"), avail = m.value("MemAvailable");
    if (!total)
        return;
    quint64 used = total > avail ? total - avail : 0;
    quint64 cache = m.value("Cached") + m.value("Buffers") + m.value("SReclaimable");
    quint64 swTotal = m.value("SwapTotal"), swFree = m.value("SwapFree");
    quint64 swUsed = swTotal > swFree ? swTotal - swFree : 0;
    double ramF = double(used) / double(total), swF = swTotal ? double(swUsed) / double(swTotal) : -1;

    ram_->set(ramF, QLocale().toString(ramF * 100, 'f', 0) + " %", formatIec(used) + " / " + formatIec(total));
    if (swTotal)
        swap_->set(swF, QLocale().toString(swF * 100, 'f', 0) + " %", formatIec(swUsed) + " / " + formatIec(swTotal));
    else
        swap_->set(-1, QStringLiteral("—"), ltr("no active swap"));

    const QList<quint64> values = {total, used, avail, cache, m.value("Shmem"), swTotal, swUsed};
    for (int i = 0; i < values.size(); ++i)
        info_[i]->setText(formatIec(values[i]));
    auto vm = keyValues(QStringLiteral("/proc/vmstat"), false);
    quint64 pin = vm.value("pswpin"), pout = vm.value("pswpout");
    const quint64 page = quint64(sysconf(_SC_PAGESIZE));
    info_[7]->setText(formatIec(pout * page));
    if (prevValid_ && prevTime_.isValid())
    {
        double dt = prevTime_.nsecsElapsed() / 1e9;
        if (dt > 0)
            swapIo_->push({double(pin - prevIn_) * page / 1024.0 / dt, double(pout - prevOut_) * page / 1024.0 / dt});
    }
    prevIn_ = pin;
    prevOut_ = pout;
    prevTime_.start();
    prevValid_ = true;
    usage_->push({ramF * 100.0, swF >= 0 ? swF * 100.0 : 0.0});

    // swap areas and wear of the disk behind them
    int kind = 0; // 0 no swap, 1 only zram/file, 2 swap on a disk
    double life = -1;
    bool hdd = false;
    QString sub;
    QList<DiskInfo> disks = sysfsDisks();
    applyProbeJson(disks, loadCache(), true);
    swaps_->clear();
    QSet<QString> seen;
    const auto lines = readTrim(QStringLiteral("/proc/swaps")).split('\n');
    for (int i = 1; i < lines.size(); ++i)
    {
        auto c = lines[i].simplified().split(' ');
        if (c.size() < 5)
            continue;
        const QString fn = c[0], type = c[1];
        seen.insert(fn);
        const QString base = QFileInfo(fn).fileName();
        QString tname, detail;
        if (base.startsWith(QLatin1String("zram")))
        {
            tname = QStringLiteral("zram");
            detail = zramDetail(base, nullptr);
            kind = std::max(kind, 1);
        }
        else if (type == QLatin1String("file"))
        {
            tname = ltr("file");
            detail = ltr("Swap file (wears like the disk it lives on)");
            kind = std::max(kind, 1);
        }
        else
        {
            tname = ltr("partition");
            QString pd = parentDiskOf(fn);
            DiskInfo *d = findDisk(disks, pd);
            if (d)
            {
                if (d->type == QLatin1String("HDD"))
                    detail = ltr("on %1 (HDD): no wear from writes").arg(pd);
                else if (d->life >= 0)
                    detail = ltr("on %1 (%2): remaining life %3 %").arg(pd, d->type, QLocale().toString(d->life, 'f', 0));
                else
                    detail = ltr("on %1 (%2): remaining life unknown (read SMART in Disk)").arg(pd, d->type);
                if (kind < 2)
                {
                    kind = 2;
                    life = d->life;
                    hdd = d->type == QLatin1String("HDD");
                    sub = ltr("disk %1 (%2)").arg(pd, d->type);
                }
            }
            else
                detail = ltr("Could not determine the physical disk");
        }
        auto it = new QTreeWidgetItem(swaps_, {fn, tname, formatIec(c[2].toULongLong() * 1024ULL),
                                               formatIec(c[3].toULongLong() * 1024ULL), c[4], detail});
        it->setToolTip(5, detail);
    }
    // zram devices that exist but are not used as swap
    for (const auto &n : QDir(QStringLiteral("/sys/block")).entryList({"zram*"}, QDir::Dirs))
    {
        const QString dev = "/dev/" + n;
        if (seen.contains(dev))
            continue;
        quint64 orig = 0;
        QString detail = zramDetail(n, &orig);
        auto it = new QTreeWidgetItem(swaps_, {dev, ltr("zram (no swap)"),
                                               formatIec(readTrim("/sys/block/" + n + "/disksize").toULongLong()),
                                               formatIec(orig), QStringLiteral("—"), detail});
        it->setToolTip(5, detail);
    }

    if (kind == 2)
    {
        if (hdd)
            wear_->set(-1, QStringLiteral("HDD"), ltr("no flash wear"));
        else if (life >= 0)
            wear_->set(life / 100.0, QLocale().toString(life, 'f', 0) + " %", sub);
        else
            wear_->set(-1, ltr("n/a"), ltr("read SMART in Disk"));
    }
    else if (kind == 1)
        wear_->set(-1, QStringLiteral("N/A"), ltr("does not wear an SSD"));
    else
        wear_->set(-1, QStringLiteral("—"), ltr("no active swap"));
}

void MemoryTab::setActive(bool active)
{
    if (!active)
    {
        timer_.stop();
        return;
    }
    if (timer_.isActive())
        return;
    prevValid_ = false;
    tick();
    timer_.start();
}
} // namespace luvarek::monitor
