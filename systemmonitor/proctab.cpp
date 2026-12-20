// SPDX-License-Identifier: GPL-3.0-or-later
// Processes tab: CPU load and CPU temperature dials, per-core bars with frequency,
// system information, CPU/temperature history, hardware sensors (sysfs hwmon, no
// lm-sensors) and an htop-like list; ending a process asks for confirmation and, for
// processes of other users, for administrator authorization.
// Port of proc_tab.c and sensor_tab.c of the GTK3 Essora Monitor.
#include "elevate.hpp"
#include "i18n.hpp"
#include "monitor.hpp"
#include "widgets.hpp"

#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSet>
#include <QThread>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <pwd.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <cerrno>
#include <cmath>
#include <cstring>

using luvarek::ltr;

namespace luvarek::monitor
{
namespace
{
enum Column { CPid, CUser, CCpu, CMem, CRss, CState, CCmd };
constexpr int UidRole = Qt::UserRole + 1;

QString readTrim(const QString &p)
{
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

QByteArray readRaw(const QString &p)
{
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

class ProcItem : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &o) const override
    {
        int c = treeWidget() ? treeWidget()->sortColumn() : 0;
        QVariant a = data(c, Qt::UserRole), b = o.data(c, Qt::UserRole);
        if (a.isValid() && b.isValid())
            return a.toDouble() < b.toDouble();
        return text(c).localeAwareCompare(o.text(c)) < 0;
    }
};

QLabel *dimLabel(const QString &text = {})
{
    auto l = new QLabel(text);
    QPalette p = l->palette();
    p.setColor(QPalette::WindowText, alpha(p.color(QPalette::WindowText), 0.55));
    l->setPalette(p);
    return l;
}

QString uptimeText(double s)
{
    return QStringLiteral("%1d %2h %3m")
        .arg(int(s / 86400))
        .arg(int(std::fmod(s / 3600, 24)), 2, 10, QLatin1Char('0'))
        .arg(int(std::fmod(s / 60, 60)), 2, 10, QLatin1Char('0'));
}
} // namespace

ProcessTab::ProcessTab(QWidget *parent) : QWidget(parent), elevated_(new Elevated(this))
{
    auto v = new QVBoxLayout(this);
    v->setContentsMargins(12, 12, 12, 12);
    v->setSpacing(8);

    // CPU load, temperature and per-core use together (same 176×160 canvases).
    auto top = new QHBoxLayout;
    top->setSpacing(12);
    auto cpuPanel = new QVBoxLayout;
    cpuPanel->setSpacing(2);
    auto cpuTitle = new QLabel(ltr("Total CPU"));
    cpuTitle->setAlignment(Qt::AlignHCenter);
    cpuPanel->addWidget(cpuTitle);
    cpuDial_ = new Dial(Dial::CpuLoad);
    cpuDial_->setToolTip(ltr("Total CPU"));
    cpuPanel->addWidget(cpuDial_, 0, Qt::AlignHCenter);
    cpuPanel->addStretch(1);
    top->addLayout(cpuPanel);

    auto sensorPanel = new QVBoxLayout;
    sensorPanel->setSpacing(2);
    headline_ = new QLabel(ltr("CPU temperature"));
    headline_->setAlignment(Qt::AlignHCenter);
    sensorPanel->addWidget(headline_);
    tempDial_ = new Dial(Dial::Temperature);
    sensorPanel->addWidget(tempDial_, 0, Qt::AlignHCenter);
    freq_ = new QLabel;
    minmax_ = new QLabel;
    limits_ = dimLabel();
    model_ = new QLabel;
    topology_ = dimLabel();
    for (auto l : {freq_, minmax_, limits_, model_, topology_})
    {
        l->setAlignment(Qt::AlignHCenter);
        l->setMaximumWidth(420);
        sensorPanel->addWidget(l);
    }
    sensorPanel->addStretch(1);
    top->addLayout(sensorPanel);
    cores_ = new CoresView;
    top->addWidget(cores_, 1, Qt::AlignVCenter);
    auto topCard = new Card(QString());
    topCard->setChildLayout(top);
    v->addWidget(topCard);

    summary_ = new QLabel;
    v->addWidget(summary_);
    top_ = dimLabel();
    v->addWidget(top_);

    auto systemBox = new QWidget;
    auto sl = new QVBoxLayout(systemBox);
    sl->setContentsMargins(8, 8, 8, 8);
    system_ = new QLabel;
    system_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    sl->addWidget(system_);
    v->addWidget(new Expander(ltr("System information"), QStringLiteral("system"), systemBox));

    auto charts = new QWidget;
    auto cl = new QHBoxLayout(charts);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(12);
    cpuHistory_ = new Graph(ltr("CPU usage history"), QStringLiteral("%"), {QString()}, {Graph::Accent}, 100.0);
    tempHistory_ = new Graph(ltr("Temperature history"), QStringLiteral("°C"), {QString()}, {Graph::Accent}, 0);
    cl->addWidget(cpuHistory_, 1);
    cl->addWidget(tempHistory_, 1);
    v->addWidget(new Expander(ltr("Recent CPU and temperature history"), QStringLiteral("history"), charts));

    auto sensorScroll = new QScrollArea;
    sensorScroll->setWidgetResizable(true);
    sensorScroll->setFrameShape(QFrame::NoFrame);
    sensorScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sensorScroll->setFixedHeight(142);
    sensorRows_ = new QWidget;
    sensorLayout_ = new QVBoxLayout(sensorRows_);
    sensorLayout_->setContentsMargins(8, 8, 8, 8);
    sensorLayout_->setSpacing(3);
    sensorScroll->setWidget(sensorRows_);
    sensorsExpander_ = new Expander(ltr("Hardware sensors"), QStringLiteral("sensors"), sensorScroll);
    sensorsExpander_->toggled = [this](bool on)
    {
        if (on && timer_.isActive())
            refreshSensors();
    };
    v->addWidget(sensorsExpander_);

    // actions
    auto bar = new QHBoxLayout;
    bar->setSpacing(8);
    search_ = new QLineEdit;
    search_->setPlaceholderText(ltr("Filter by name, user or PID…"));
    search_->setClearButtonEnabled(true);
    bar->addWidget(search_, 1);
    auto term = new QPushButton(ltr("End (SIGTERM)"));
    auto kill = new QPushButton(ltr("Kill (SIGKILL)"));
    term->setToolTip(ltr("Asks the process to end cleanly (Delete key)"));
    kill->setToolTip(ltr("Forces the process to die immediately"));
    kill->setStyleSheet(QStringLiteral("QPushButton { color: %1; font-weight: bold; }").arg(hex(statusColor(this, 2))));
    bar->addWidget(term);
    bar->addWidget(kill);
    v->addLayout(bar);

    list_ = new QTreeWidget;
    list_->setHeaderLabels({QStringLiteral("PID"), ltr("User"), QStringLiteral("CPU %"), QStringLiteral("MEM %"), ltr("RAM"),
                            ltr("State"), ltr("Command")});
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    list_->setAlternatingRowColors(false);
    list_->setSortingEnabled(true);
    list_->sortByColumn(CCpu, Qt::DescendingOrder);
    list_->setTextElideMode(Qt::ElideRight);
    for (int c = 0; c < CCmd; ++c)
        list_->header()->setSectionResizeMode(c, QHeaderView::Interactive);
    list_->header()->setSectionResizeMode(CCmd, QHeaderView::Stretch);
    list_->header()->resizeSection(CPid, 70);
    list_->header()->resizeSection(CUser, 100);
    list_->header()->resizeSection(CCpu, 70);
    list_->header()->resizeSection(CMem, 70);
    list_->header()->resizeSection(CRss, 90);
    list_->header()->resizeSection(CState, 60);
    list_->installEventFilter(this);
    v->addWidget(new Card(QString(), list_), 1);

    status_ = new QLabel;
    v->addWidget(status_);

    connect(search_, &QLineEdit::textChanged, this, [this] { applyFilter(); });
    connect(term, &QPushButton::clicked, this, [this] { signal(SIGTERM); });
    connect(kill, &QPushButton::clicked, this, [this] { signal(SIGKILL); });
    timer_.setInterval(2000);
    connect(&timer_, &QTimer::timeout, this,
            [this]
            {
                refresh();
                refreshSensors();
            });
    readCpu();
    cpuIdentity();
}

bool ProcessTab::eventFilter(QObject *o, QEvent *e)
{
    if (o == list_ && e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Delete)
    {
        signal(SIGTERM);
        return true;
    }
    return QWidget::eventFilter(o, e);
}

void ProcessTab::readCpu()
{
    QVector<Tick> now;
    for (const auto &line : readTrim(QStringLiteral("/proc/stat")).split('\n'))
    {
        if (!line.startsWith(QLatin1String("cpu")))
            continue;
        auto c = line.simplified().split(' ');
        if (c.size() < 9)
            continue;
        Tick t;
        for (int i = 1; i <= 8; ++i)
            t.total += c[i].toULongLong();
        t.busy = t.total - c[4].toULongLong() - c[5].toULongLong();
        now << t;
    }
    if (now.isEmpty())
        return;
    if (primed_ && now.size() == cur_.size())
    {
        corePct_.resize(now.size() - 1);
        for (int i = 0; i < now.size(); ++i)
        {
            quint64 dt = now[i].total - cur_[i].total, db = now[i].busy - cur_[i].busy;
            double pct = dt ? 100.0 * double(db) / double(dt) : 0;
            if (i == 0)
            {
                total_ = pct;
                sysDelta_ = dt;
            }
            else
                corePct_[i - 1] = pct;
        }
    }
    else
        corePct_ = QVector<double>(now.size() - 1, 0.0);
    cur_ = now;
    primed_ = true;
}

void ProcessTab::refresh()
{
    bool hadSample = primed_;
    readCpu();
    memTotal_ = 0;
    for (const auto &line : readTrim(QStringLiteral("/proc/meminfo")).split('\n'))
        if (line.startsWith(QLatin1String("MemTotal:")))
            memTotal_ = line.simplified().split(' ').value(1).toULongLong() * 1024ULL;
    if (hadSample)
        cpuHistory_->push({std::clamp(total_, 0.0, 100.0)});
    QVector<unsigned> mhz(corePct_.size(), 0);
    for (int i = 0; i < corePct_.size() && i < 64; ++i) // never hundreds of sysfs reads per sample
        mhz[i] = unsigned(readTrim(QStringLiteral("/sys/devices/system/cpu/cpu%1/cpufreq/scaling_cur_freq").arg(i))
                              .toDouble() / 1000.0);
    cpuDial_->setLoad(total_);
    cores_->setData(corePct_, mhz);

    const long pageSize = sysconf(_SC_PAGESIZE);
    const int ncpu = std::max(1, int(corePct_.size()));
    QHash<uint, QTreeWidgetItem *> rows;
    for (int i = 0; i < list_->topLevelItemCount(); ++i)
    {
        auto it = list_->topLevelItem(i);
        rows.insert(it->data(CPid, Qt::UserRole).toUInt(), it);
    }
    list_->setSortingEnabled(false);
    QSet<uint> alive;
    int count = 0;
    double maxCpu = -1, maxMem = -1;
    QString cpuName, ramName;
    QHash<uint, quint64> nextTicks;
    const QColor warn = statusColor(this, 1), crit = statusColor(this, 2);
    for (const auto &entry : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        bool ok = false;
        uint pid = entry.toUInt(&ok);
        if (!ok)
            continue;
        QByteArray stat = readRaw("/proc/" + entry + "/stat");
        int lp = stat.indexOf('('), rp = stat.lastIndexOf(')');
        if (lp < 0 || rp < lp)
            continue;
        QString comm = QString::fromUtf8(stat.mid(lp + 1, rp - lp - 1));
        auto f = QString::fromLatin1(stat.mid(rp + 2)).split(' ');
        if (f.size() < 22)
            continue;
        ++count;
        alive.insert(pid);
        quint64 ticks = f[11].toULongLong() + f[12].toULongLong();
        quint64 rss = quint64(std::max(0LL, f[21].toLongLong())) * quint64(pageSize);
        double memp = memTotal_ ? 100.0 * double(rss) / double(memTotal_) : 0;
        if (memp > maxMem)
            maxMem = memp, ramName = comm;
        double cpu = 0;
        auto old = ticks_.find(pid);
        if (old != ticks_.end() && sysDelta_ && ticks >= old.value())
            cpu = 100.0 * double(ticks - old.value()) / double(sysDelta_) * ncpu;
        nextTicks.insert(pid, ticks);
        if (old != ticks_.end() && cpu > maxCpu)
            maxCpu = cpu, cpuName = comm;

        QTreeWidgetItem *it = rows.value(pid);
        if (!it)
        {
            it = new ProcItem(list_);
            struct stat sb{};
            uint uid = ::stat(("/proc/" + entry).toLocal8Bit().constData(), &sb) == 0 ? uint(sb.st_uid) : 0;
            struct passwd *pw = getpwuid(uid);
            QByteArray cmdline = readRaw("/proc/" + entry + "/cmdline");
            cmdline.replace('\0', ' ');
            QString cmd = QString::fromUtf8(cmdline).trimmed();
            if (cmd.isEmpty())
                cmd = '[' + comm + ']';
            it->setText(CPid, entry);
            it->setData(CPid, Qt::UserRole, pid);
            it->setText(CUser, pw ? QString::fromLocal8Bit(pw->pw_name) : QString::number(uid));
            it->setData(CUser, UidRole, uid);
            it->setText(CCmd, cmd);
            it->setToolTip(CCmd, cmd);
            for (int c : {CCpu, CMem, CRss})
                it->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
        }
        it->setText(CCpu, QLocale().toString(cpu, 'f', 1));
        it->setData(CCpu, Qt::UserRole, cpu);
        it->setText(CMem, QLocale().toString(memp, 'f', 1));
        it->setData(CMem, Qt::UserRole, memp);
        it->setText(CRss, rss ? formatIec(rss) : QStringLiteral("—"));
        it->setData(CRss, Qt::UserRole, double(rss));
        it->setText(CState, f[0]);
        // Emphasise resource-hungry processes; CPU % can exceed 100 on multicore.
        auto emphasise = [&](int column, int level)
        {
            QFont font = it->font(column);
            font.setBold(level >= 0);
            it->setFont(column, font);
            if (level >= 0)
                it->setForeground(column, level == 2 ? crit : warn);
            else
                it->setData(column, Qt::ForegroundRole, QVariant());
        };
        emphasise(CCpu, cpu >= 100 ? 2 : cpu >= 60 ? 1 : -1);
        emphasise(CMem, memp >= 25 ? 2 : memp >= 10 ? 1 : -1);
    }
    for (auto i = rows.begin(); i != rows.end(); ++i)
        if (!alive.contains(i.key()))
            delete i.value();
    ticks_ = nextTicks;
    list_->setSortingEnabled(true);
    applyFilter();

    top_->setText(ltr("Top CPU: %1 (%2%)   ·   Top RAM: %3 (%4%)")
                      .arg(cpuName.isEmpty() ? QStringLiteral("—") : cpuName, QLocale().toString(std::max(0.0, maxCpu), 'f', 1),
                           ramName.isEmpty() ? QStringLiteral("—") : ramName, QLocale().toString(std::max(0.0, maxMem), 'f', 1)));
    auto la = readTrim(QStringLiteral("/proc/loadavg")).split(' ');
    double up = readTrim(QStringLiteral("/proc/uptime")).section(' ', 0, 0).toDouble();
    summary_->setText(ltr("Tasks: %1   ·   Load: %2 %3 %4   ·   Uptime: %5d %6h %7m")
                          .arg(count)
                          .arg(la.value(0), la.value(1), la.value(2))
                          .arg(QString::number(int(up / 86400)),
                               QStringLiteral("%1").arg(int(std::fmod(up / 3600, 24)), 2, 10, QLatin1Char('0')),
                               QStringLiteral("%1").arg(int(std::fmod(up / 60, 60)), 2, 10, QLatin1Char('0'))));
    static QString os;
    if (os.isEmpty())
    {
        for (const auto &line : readTrim(QStringLiteral("/etc/os-release")).split('\n'))
            if (line.startsWith(QLatin1String("PRETTY_NAME=")))
                os = line.mid(12).remove('"');
        if (os.isEmpty())
            os = QStringLiteral("—");
    }
    struct utsname uts{};
    bool kernel = uname(&uts) == 0;
    system_->setText(ltr("Distribution") + ": " + os + '\n' + ltr("Kernel") + ": " +
                     (kernel ? QString::fromLocal8Bit(uts.release) : QStringLiteral("—")) + '\n' + ltr("Architecture") + ": " +
                     (kernel ? QString::fromLocal8Bit(uts.machine) : QStringLiteral("—")) + '\n' + ltr("System RAM") +
                     ": " + (memTotal_ ? formatIec(memTotal_) : QStringLiteral("—")) + '\n' + ltr("Uptime") + ": " +
                     uptimeText(up));
}

void ProcessTab::applyFilter()
{
    const QString q = search_->text().trimmed();
    for (int i = 0; i < list_->topLevelItemCount(); ++i)
    {
        auto it = list_->topLevelItem(i);
        bool show = q.isEmpty() || it->text(CPid).contains(q) || it->text(CUser).contains(q, Qt::CaseInsensitive) ||
                    it->text(CCmd).contains(q, Qt::CaseInsensitive);
        it->setHidden(!show);
    }
}

void ProcessTab::cpuIdentity()
{
    for (const auto &line : readTrim(QStringLiteral("/proc/cpuinfo")).split('\n'))
    {
        QString key = line.section(':', 0, 0).trimmed(), val = line.section(':', 1).trimmed();
        if ((key == QLatin1String("model name") || key == QLatin1String("Hardware")) && !val.isEmpty())
        {
            model_->setText(ltr("Processor: %1").arg(val));
            model_->setToolTip(model_->text());
            break;
        }
    }
    int threads = QThread::idealThreadCount();
    QSet<QString> cores;
    bool coreInfo = true;
    for (int i = 0; i < threads; ++i)
    {
        QString base = QStringLiteral("/sys/devices/system/cpu/cpu%1/topology/").arg(i);
        QString pk = readTrim(base + "physical_package_id"), co = readTrim(base + "core_id");
        if (pk.isEmpty() || co.isEmpty())
            coreInfo = false;
        else
            cores.insert(pk + ':' + co);
    }
    topology_->setText(coreInfo && !cores.isEmpty() ? ltr("Cores: %1 · Threads: %2").arg(cores.size()).arg(threads)
                                                    : ltr("Threads: %1").arg(threads));
}

void ProcessTab::refreshSensors()
{
    auto t = cpuTemperature();
    tempDial_->setTemperature(t.valid, t.celsius, t.high, t.critical);
    double mhz = readTrim(QStringLiteral("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq")).toDouble() / 1000.0;
    double max = readTrim(QStringLiteral("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq")).toDouble() / 1000.0;
    if (mhz > 0 && max > 0)
        freq_->setText(ltr("Frequency: %1 / %2 MHz (current / maximum)")
                           .arg(QLocale().toString(mhz, 'f', 0), QLocale().toString(max, 'f', 0)));
    else if (mhz > 0)
        freq_->setText(ltr("CPU frequency: %1 MHz").arg(QLocale().toString(mhz, 'f', 0)));
    else
        freq_->setText(ltr("CPU frequency unavailable"));
    headline_->setText(t.valid ? ltr("CPU temperature") : ltr("Temperature unavailable"));
    if (t.valid)
    {
        if (t.source != tempSource_)
        {
            tempExtrema_ = false;
            tempSource_ = t.source;
            tempHistory_->clear();
        }
        if (!tempExtrema_)
            tempMin_ = tempMax_ = t.celsius, tempExtrema_ = true;
        else
            tempMin_ = std::min(tempMin_, t.celsius), tempMax_ = std::max(tempMax_, t.celsius);
        minmax_->setText(ltr("Session min: %1°C · max: %2°C")
                             .arg(QLocale().toString(tempMin_, 'f', 1), QLocale().toString(tempMax_, 'f', 1)));
        tempHistory_->push({t.celsius});
        QString limits;
        if (t.critical > 0 && t.high > 0)
            limits = ltr("Hardware limits: high %1°C · critical %2°C")
                         .arg(QLocale().toString(t.high, 'f', 0), QLocale().toString(t.critical, 'f', 0));
        else if (t.critical > 0)
            limits = ltr("Hardware critical limit: %1°C").arg(QLocale().toString(t.critical, 'f', 0));
        else if (t.high > 0)
            limits = ltr("Hardware high limit: %1°C").arg(QLocale().toString(t.high, 'f', 0));
        else
            limits = ltr("Hardware temperature limits unavailable");
        limits_->setText(limits);
        tempDial_->setToolTip(limits);
    }
    else
    {
        minmax_->clear();
        limits_->setText(ltr("Hardware temperature limits unavailable"));
    }

    if (!sensorsExpander_->expanded())
        return;
    while (auto item = sensorLayout_->takeAt(0))
    {
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }
    static const QRegularExpression input(QStringLiteral("^(temp|fan|in|power|curr)(\\d+)_input$"));
    for (const auto &e : QDir("/sys/class/hwmon").entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        const QString p = "/sys/class/hwmon/" + e, chip = readTrim(p + "/name");
        for (const auto &file : QDir(p).entryList(QDir::Files, QDir::Name))
        {
            auto m = input.match(file);
            if (!m.hasMatch())
                continue;
            bool ok = false;
            double raw = readTrim(p + '/' + file).toDouble(&ok);
            if (!ok)
                continue;
            const QString kind = m.captured(1), idx = m.captured(2);
            QString label = readTrim(p + '/' + kind + idx + "_label");
            if (label.isEmpty())
                label = kind + idx;
            double value = raw;
            QString unit;
            if (kind == QLatin1String("temp"))
                value = raw / 1000.0, unit = QStringLiteral("°C");
            else if (kind == QLatin1String("fan"))
                unit = QStringLiteral("RPM");
            else if (kind == QLatin1String("in"))
                value = raw / 1000.0, unit = QStringLiteral("V");
            else if (kind == QLatin1String("power"))
                value = raw / 1e6, unit = QStringLiteral("W");
            else
                value = raw / 1000.0, unit = QStringLiteral("A");
            auto row = new QWidget;
            auto h = new QHBoxLayout(row);
            h->setContentsMargins(0, 0, 0, 0);
            h->setSpacing(12);
            auto name = new QLabel(chip + QStringLiteral(" · ") + label);
            name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            h->addWidget(name, 1);
            h->addWidget(new QLabel(QLocale().toString(value, 'f', 1) + ' ' + unit));
            sensorLayout_->addWidget(row);
        }
    }
    sensorLayout_->addStretch(1);
}

void ProcessTab::signal(int sig)
{
    const char *signame = sig == SIGKILL ? "SIGKILL" : "SIGTERM";
    auto sel = list_->selectedItems();
    if (sel.isEmpty())
    {
        status_->setText(ltr("Select a process first"));
        return;
    }
    auto it = sel.first();
    uint pid = it->data(CPid, Qt::UserRole).toUInt(), uid = it->data(CUser, UidRole).toUInt();
    if (pid <= 1)
    {
        status_->setText(ltr("Acting on process 1 (init) is not allowed"));
        return;
    }
    bool other = uid != getuid() && geteuid() != 0;
    QString cmd = it->text(CCmd);
    if (cmd.size() > 90)
        cmd.truncate(90);
    QString details = ltr("Process: %1\nUser: %2").arg(cmd, it->text(CUser));
    if (other)
        details += ltr("\n\nIt belongs to another user: administrator authorization will be requested.");
    else if (uid == 0)
        details += ltr("\n\nThis is a system process: ending it may leave the session unstable.");
    if (sig == SIGKILL)
        details += ltr("\n\nSIGKILL gives the process no chance to save data or clean up. Use it only if SIGTERM did not work.");
    QMessageBox box(QMessageBox::Warning, ltr("Processes"), ltr("Send %1 to process %2?").arg(signame).arg(pid),
                    QMessageBox::NoButton, this);
    box.setInformativeText(details);
    auto cancel = box.addButton(ltr("Cancel"), QMessageBox::RejectRole);
    auto act = box.addButton(sig == SIGKILL ? ltr("Kill") : ltr("End"), QMessageBox::DestructiveRole);
    act->setStyleSheet(QStringLiteral("QPushButton { color: %1; font-weight: bold; }").arg(hex(statusColor(this, 2))));
    box.setDefaultButton(cancel);
    box.exec();
    if (box.clickedButton() != act)
        return;
    if (!other)
    {
        if (::kill(pid_t(pid), sig) == 0)
            status_->setText(ltr("%1 sent to process %2").arg(signame).arg(pid));
        else
            status_->setText(ltr("Could not send %1 to process %2: %3").arg(signame).arg(pid).arg(QString::fromLocal8Bit(strerror(errno))));
        QTimer::singleShot(600, this, [this] { refresh(); });
        return;
    }
    status_->setText(ltr("Waiting for administrator authorization…"));
    elevated_->run(QStringLiteral("luvarek-monitor-helper"),
                   {QStringLiteral("kill"), sig == SIGKILL ? QStringLiteral("KILL") : QStringLiteral("TERM"), QString::number(pid)},
                   [this, signame, pid](bool ok, int, const QByteArray &, const QString &err)
                   {
                       if (ok)
                           status_->setText(ltr("%1 sent to process %2").arg(signame).arg(pid));
                       else
                           status_->setText(ltr("Could not send %1 to process %2 (authorization cancelled?) %3")
                                                .arg(signame)
                                                .arg(pid)
                                                .arg(err.section('\n', 0, 0)));
                       QTimer::singleShot(600, this, [this] { refresh(); });
                   });
}

void ProcessTab::setActive(bool active)
{
    if (!active)
    {
        timer_.stop();
        list_->clear();
        ticks_.clear();
        primed_ = false; // the first reading after a pause only sets the base
        return;
    }
    if (timer_.isActive())
        return;
    primed_ = false;
    refresh();
    refreshSensors();
    timer_.start();
}
} // namespace luvarek::monitor
