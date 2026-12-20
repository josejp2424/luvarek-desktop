// SPDX-License-Identifier: GPL-3.0-or-later
// Disk tab: health (luvarek-smart, read as root), remaining life, temperature, free
// space per partition with the tray's thresholds, live activity and SMART attributes.
// Port of disk_tab.c of the GTK3 Essora Monitor.
#include "elevate.hpp"
#include "i18n.hpp"
#include "monitor.hpp"
#include "widgets.hpp"

#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cmath>

using luvarek::ltr;

namespace luvarek::monitor
{
namespace
{
QTreeWidget *table(const QStringList &headers, int expandColumn)
{
    auto t = new QTreeWidget;
    t->setHeaderLabels(headers);
    t->setRootIsDecorated(false);
    t->setUniformRowHeights(true);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->header()->setStretchLastSection(false);
    t->header()->setSectionsMovable(false);
    for (int i = 0; i < headers.size(); ++i)
        t->header()->setSectionResizeMode(i, i == expandColumn ? QHeaderView::Stretch : QHeaderView::ResizeToContents);
    return t;
}

QString suggestedStyle(const QPalette &p)
{
    return QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid %1; border-radius: 5px;"
                          " padding: 5px 16px; font-weight: bold; }"
                          "QPushButton:hover { background: %3; }"
                          "QPushButton:disabled { background: %4; color: %5; }")
        .arg(p.color(QPalette::Highlight).name(), p.color(QPalette::HighlightedText).name(),
             p.color(QPalette::Highlight).lighter(112).name(), alpha(p.color(QPalette::Highlight), 0.5).name(QColor::HexArgb),
             alpha(p.color(QPalette::HighlightedText), 0.7).name(QColor::HexArgb));
}
} // namespace

DiskTab::DiskTab(QWidget *parent) : QScrollArea(parent), elevated_(new Elevated(this))
{
    disks_ = sysfsDisks();
    qint64 mtime = 0;
    applyProbeJson(disks_, loadCache(&mtime), true);
    smartTime_ = mtime;

    auto outer = new QWidget;
    auto v = new QVBoxLayout(outer);
    v->setContentsMargins(12, 12, 12, 12);
    v->setSpacing(10);

    // top bar
    auto bar = new QHBoxLayout;
    bar->setSpacing(8);
    bar->addWidget(new QLabel(ltr("Disk")));
    combo_ = new QComboBox;
    combo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    bar->addWidget(combo_, 1);
    button_ = new QPushButton(ltr("Read SMART"));
    button_->setToolTip(ltr("Reads the SMART status with administrator privileges"));
    button_->setStyleSheet(suggestedStyle(palette()));
    bar->addWidget(button_);
    spinner_ = new Spinner;
    bar->addWidget(spinner_);
    v->addLayout(bar);
    status_ = new QLabel;
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(status_);

    // gauges + verdict
    auto row = new QHBoxLayout;
    row->setSpacing(12);
    health_ = new Gauge(ltr("Health"), false);
    life_ = new Gauge(ltr("Life remaining"), false);
    temperature_ = new Gauge(ltr("Temperature"), true);
    free_ = new Gauge(ltr("Free space"), false);
    for (auto g : {health_, life_, temperature_, free_})
        row->addWidget(g, 0);
    auto verdictBox = new QVBoxLayout;
    verdictBox->setSpacing(6);
    verdict_ = new QLabel;
    QFont vf = verdict_->font();
    vf.setPointSizeF(vf.pointSizeF() * 1.728); // Pango xx-large
    vf.setBold(true);
    verdict_->setFont(vf);
    problems_ = new QLabel;
    problems_->setWordWrap(true);
    problems_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    problems_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    verdictBox->addWidget(verdict_);
    verdictBox->addWidget(problems_, 1);
    row->addLayout(verdictBox, 1);
    auto statusCard = new Card(ltr("Disk status"));
    statusCard->setChildLayout(row);
    v->addWidget(statusCard);

    // details
    auto details = new Card(ltr("Disk details"));
    details->setChildLayout(infoGrid({ltr("Model"), ltr("Serial number"), ltr("Firmware"), ltr("Total capacity"),
                                      ltr("Type"), ltr("Power-on time"), ltr("Power cycles"), ltr("Written (total)"),
                                      ltr("Read (total)"), ltr("Estimated remaining lifetime")},
                                     info_, 2));
    v->addWidget(details);

    // partitions
    parts_ = table({ltr("Device"), ltr("Mounted on"), ltr("Filesystem"), ltr("Size"), ltr("Used"), ltr("Available"),
                    ltr("Free space"), ltr("Status")},
                   1);
    parts_->setItemDelegateForColumn(6, new ProgressDelegate(parts_));
    parts_->header()->setSectionResizeMode(6, QHeaderView::Fixed);
    parts_->header()->resizeSection(6, 150);
    parts_->setMinimumHeight(90);
    parts_->setMaximumHeight(120);
    v->addWidget(new Card(ltr("Partitions and free space"), parts_));

    // live activity
    io_ = new Graph(ltr("Disk activity"), QStringLiteral("KB/s"), {ltr("Read"), ltr("Write")},
                    {Graph::Accent, Graph::Warning}, 0);
    v->addWidget(new Card(QString(), io_));

    // SMART attributes
    attrs_ = table({QStringLiteral("ID"), ltr("Attribute"), ltr("Value"), ltr("Worst"), ltr("Threshold"), ltr("Raw"),
                    ltr("Status")},
                   1);
    attrs_->setMinimumHeight(220);
    v->addWidget(new Card(ltr("SMART attributes"), attrs_), 1);

    setWidget(outer);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    connect(combo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int)
            {
                selected_ = combo_->currentData().toString();
                prevValid_ = false;
                io_->clear();
                updateView();
            });
    connect(button_, &QPushButton::clicked, this, [this] { readSmart(); });
    connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
    timer_.setInterval(1000);
    rebuildCombo();
    updateView();
}

DiskInfo *DiskTab::current() { return findDisk(disks_, selected_); }

void DiskTab::rebuildCombo()
{
    QString keep = selected_;
    QSignalBlocker block(combo_);
    combo_->clear();
    for (const auto &d : disks_)
    {
        const char *sym = !d.hasSmart ? "·" : d.severity >= 2 ? "✖" : d.severity == 1 ? "⚠" : "✔";
        combo_->addItem(QString::fromUtf8(sym) + ' ' + d.name + QString::fromUtf8(" — ") +
                            (d.model.isEmpty() ? ltr("Disk") : d.model) + " (" + d.type + ", " + formatSi(d.size) + ")",
                        d.name);
    }
    int i = combo_->findData(keep);
    combo_->setCurrentIndex(i >= 0 ? i : 0);
    selected_ = combo_->currentData().toString();
}

void DiskTab::rescan(bool force)
{
    auto fresh = sysfsDisks();
    bool changed = force || fresh.size() != disks_.size();
    for (int i = 0; !changed && i < fresh.size(); ++i)
        changed = fresh[i].name != disks_[i].name || fresh[i].size != disks_[i].size;
    if (!changed)
        return;
    // Keep what was already read for disks that are still there.
    for (auto &f : fresh)
        if (auto old = findDisk(disks_, f.name); old && old->size == f.size)
            f = *old;
    disks_ = fresh;
    rebuildCombo();
    updateView();
}

void DiskTab::updateStatusLine()
{
    if (smartTime_ > 0)
    {
        QDateTime t = QDateTime::fromSecsSinceEpoch(smartTime_);
        status_->setText(ltr("SMART data from %1").arg(QLocale().toString(t.date(), QLocale::ShortFormat) + ' ' +
                                                       t.toString(QStringLiteral("HH:mm"))));
    }
    else
        status_->clear();
}

void DiskTab::updatePartitions(const DiskInfo *d)
{
    parts_->clear();
    if (!d)
    {
        free_->set(-1, ltr("n/a"), QString());
        return;
    }
    for (const auto &p : partitions(d->name))
    {
        auto it = new QTreeWidgetItem(parts_);
        it->setText(0, p.dev);
        it->setText(1, p.mount);
        it->setText(2, p.fstype);
        it->setText(3, formatIec(p.total));
        it->setText(4, formatIec(p.used));
        it->setText(5, formatIec(p.free));
        it->setText(6, QLocale().toString(p.freePct, 'f', 0) + " %");
        it->setData(6, Qt::UserRole, int(p.freePct + 0.5));
        it->setText(7, p.readonly ? ltr("Read-only") : spaceStateText(p.state));
        int lv = stateToLevel(p.state);
        if (lv >= 0 && !p.readonly)
            it->setForeground(7, statusColor(this, lv));
    }
    auto s = spaceSummary(d->name);
    if (s.valid)
    {
        free_->set(s.freePct / 100.0, QLocale().toString(s.freePct, 'f', 0) + " %",
                   formatIec(s.free) + " / " + formatIec(s.total));
        free_->setLevel(stateToLevel(s.state));
    }
    else
    {
        free_->set(-1, ltr("n/a"), ltr("not mounted"));
        free_->setLevel(-1);
    }
}

void DiskTab::updateView()
{
    DiskInfo *d = current();
    attrs_->clear();
    updateStatusLine();
    auto setInfo = [this](int i, const QString &s) { info_[i]->setText(s.isEmpty() ? QStringLiteral("—") : s); };
    if (!d)
    {
        for (auto g : {health_, life_, temperature_})
            g->set(-1, ltr("n/a"), QString());
        verdict_->clear();
        problems_->setText(ltr("No disks found."));
        for (int i = 0; i < info_.size(); ++i)
            setInfo(i, {});
        updatePartitions(nullptr);
        return;
    }
    setInfo(0, d->model);
    setInfo(1, d->serial);
    setInfo(2, d->firmware);
    setInfo(3, formatSi(d->size));
    setInfo(4, d->transport.isEmpty() || d->transport == d->type ? d->type : d->type + " · " + d->transport);
    setInfo(5, d->poh >= 0 ? ltr("%1 h (≈ %2 days)").arg(d->poh).arg(QLocale().toString(d->poh / 24.0, 'f', 0)) : QString());
    setInfo(6, d->cycles >= 0 ? QString::number(d->cycles) : QString());
    setInfo(7, d->written >= 0 ? QString(d->ioApprox ? QStringLiteral("≈ ") : QString()) + formatIec(quint64(d->written)) : QString());
    setInfo(8, d->read >= 0 ? QString(d->ioApprox ? QStringLiteral("≈ ") : QString()) + formatIec(quint64(d->read)) : QString());
    if (d->remainingDays >= 0)
        setInfo(9, d->remainingAtLeast ? ltr("more than %1 days of use").arg(d->remainingDays)
                                       : ltr("≈ %1 days of use at the current wear rate").arg(d->remainingDays));
    else
        setInfo(9, {});

    if (d->hasSmart && d->health >= 0)
    {
        health_->set(d->health / 100.0, QLocale().toString(d->health, 'f', 0) + " %", ltr("estimated"));
        health_->setLevel(d->health <= 25 || d->severity >= 2 ? 2 : d->health <= 60 || d->severity == 1 ? 1 : 0);
    }
    else
    {
        health_->set(-1, ltr("n/a"), QString());
        health_->setLevel(-1);
    }
    if (d->life >= 0)
        life_->set(d->life / 100.0, QLocale().toString(d->life, 'f', 0) + " %", ltr("remaining"));
    else
        life_->set(-1, ltr("n/a"), d->type == QLatin1String("HDD") ? ltr("HDD: no wear data") : ltr("no wear data"));
    if (d->temp >= 0)
        temperature_->set(d->temp / 80.0, QString::number(d->temp) + " °C", QString());
    else
        temperature_->set(-1, ltr("n/a"), QString());
    updatePartitions(d);

    QString text;
    QColor colour;
    if (!d->hasSmart)
        text = ltr("NO SMART DATA"), colour = QColor("#888888");
    else if (d->severity >= 2)
        text = ltr("CRITICAL"), colour = statusColor(this, 2);
    else if (d->severity == 1)
        text = ltr("WARNING"), colour = statusColor(this, 1);
    else
        text = ltr("HEALTHY"), colour = statusColor(this, 0);
    QPalette vp = verdict_->palette();
    vp.setColor(QPalette::WindowText, colour);
    verdict_->setPalette(vp);
    verdict_->setText(text);

    if (!d->hasSmart)
    {
        if (!attempted_ && smartTime_ == 0)
            problems_->setText(ltr("Press “Read SMART” to check the status (asks for administrator permissions)."));
        else
            problems_->setText(d->smartMsg.isEmpty() ? ltr("No SMART data for this disk.") : d->smartMsg);
    }
    else if (d->problems.isEmpty())
        problems_->setText(QString::fromUtf8("✔ ") + ltr("No problems detected by SMART.") + '\n' +
                           ltr("A healthy SMART status does not guarantee the disk will not fail."));
    else
    {
        QString all = d->problems.join('\n');
        if (!d->lifeSource.isEmpty())
            all += "\n(" + ltr("remaining life") + ": " + d->lifeSource + ")";
        problems_->setText(all);
    }

    for (const auto &a : d->attrs)
    {
        auto it = new QTreeWidgetItem(attrs_, {a.id, a.name, a.value, a.worst, a.thresh, a.raw, a.status});
        if (a.severity > 0)
            for (int c = 0; c < 7; ++c)
                it->setForeground(c, statusColor(this, a.severity));
    }
}

void DiskTab::readSmart()
{
    if (elevated_->busy())
        return;
    button_->setEnabled(false);
    spinner_->start();
    status_->setText(ltr("Waiting for administrator authorization…"));
    elevated_->run(QStringLiteral("luvarek-disk-probe"), {},
                   [this](bool ok, int, const QByteArray &out, const QString &err)
                   {
                       spinner_->stop();
                       button_->setEnabled(true);
                       attempted_ = true;
                       if (!ok || applyProbeJson(disks_, out, false) == 0)
                       {
                           updateView(); // first the view: it rewrites the status line
                           status_->setText(ltr("Could not read SMART (authorization cancelled?) %1")
                                                .arg(err.section('\n', 0, 0)));
                           return;
                       }
                       saveCache(out); // the panel tooltip reads it
                       smartTime_ = cacheTime();
                       if (!smartTime_)
                           smartTime_ = QDateTime::currentSecsSinceEpoch();
                       rebuildCombo();
                       updateView();
                   });
}

void DiskTab::tick()
{
    if (++ticks_ % 5 == 0)
    {
        rescan(false);
        updatePartitions(current());
    }
    if (selected_.isEmpty())
        return;
    QFile f(QStringLiteral("/proc/diskstats"));
    if (!f.open(QIODevice::ReadOnly))
        return;
    for (const auto &line : QString::fromLatin1(f.readAll()).split('\n', Qt::SkipEmptyParts))
    {
        auto c = line.simplified().split(' ');
        if (c.size() < 10 || c[2] != selected_)
            continue;
        quint64 rsec = c[5].toULongLong(), wsec = c[9].toULongLong();
        if (prevValid_ && prevTime_.isValid())
        {
            double dt = prevTime_.nsecsElapsed() / 1e9;
            if (dt > 0)
                io_->push({double(rsec - prevRead_) * 512.0 / 1024.0 / dt, double(wsec - prevWrite_) * 512.0 / 1024.0 / dt});
        }
        prevRead_ = rsec;
        prevWrite_ = wsec;
        prevTime_.start();
        prevValid_ = true;
        break;
    }
}

void DiskTab::setActive(bool active)
{
    if (!active)
    {
        timer_.stop();
        return;
    }
    if (timer_.isActive())
        return;
    rescan(false);
    updateView();
    prevValid_ = false;
    ticks_ = 0;
    timer_.start();
}
} // namespace luvarek::monitor
