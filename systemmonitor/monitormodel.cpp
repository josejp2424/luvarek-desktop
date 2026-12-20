// SPDX-License-Identifier: GPL-3.0-or-later
#include "monitormodel.hpp"
#include "i18n.hpp"
#include "metrics.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <sys/statvfs.h>

#include <algorithm>
#include <cmath>

using luvarek::ltr;

namespace luvarek::monitor
{
namespace
{
QString readTrim(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

bool wantDisk(const QString &n)
{
    static const char *skip[] = {"loop", "ram", "zram", "dm-", "md", "sr", "fd", "nbd", "zd"};
    for (auto s : skip)
        if (n.startsWith(QLatin1String(s)))
            return false;
    return !n.contains(QLatin1String("boot")) && !n.contains(QLatin1String("rpmb"));
}

QString typeFor(const QString &name, bool rotational)
{
    if (name.startsWith(QLatin1String("nvme")))
        return QStringLiteral("NVMe");
    return rotational ? QStringLiteral("HDD") : QStringLiteral("SSD");
}

QString number(double v) { return QLocale().toString(v, 'f', 0); }

QString formatTray(quint64 bytes) // Essora Storage Monitor's tray format
{
    static const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double v = double(bytes);
    int u = 0;
    while (v >= 1024.0 && u < 4)
    {
        v /= 1024.0;
        ++u;
    }
    return QLocale().toString(v, 'f', (u == 0 || v >= 100.0) ? 0 : 1) + ' ' + QLatin1String(units[u]);
}

int performanceLevel(double percent) { return percent >= 90 ? 2 : percent >= 70 ? 1 : 0; }

QString decodeMountEscapes(const QString &s)
{
    QString o;
    for (int i = 0; i < s.size(); ++i)
    {
        if (s[i] == '\\' && i + 3 < s.size() && s[i + 1].isDigit() && s[i + 2].isDigit() && s[i + 3].isDigit())
        {
            o += QChar(s.mid(i + 1, 3).toInt(nullptr, 8));
            i += 3;
        }
        else
            o += s[i];
    }
    return o;
}
} // namespace

// ------------------------------------------------------------------ disks
QList<DiskInfo> sysfsDisks()
{
    QList<DiskInfo> out;
    auto names = QDir(QStringLiteral("/sys/block")).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const auto &n : names)
    {
        if (!wantDisk(n))
            continue;
        const QString sys = "/sys/block/" + n;
        quint64 size = readTrim(sys + "/size").toULongLong() * 512ULL;
        if (!size)
            continue; // empty card reader
        DiskInfo d;
        d.name = n;
        d.size = size;
        d.rotational = readTrim(sys + "/queue/rotational") == QLatin1String("1");
        d.model = readTrim(sys + "/device/model");
        if (d.model.isEmpty())
            d.model = readTrim(sys + "/device/name");
        d.type = typeFor(n, d.rotational);
        out << d;
    }
    return out;
}

DiskInfo *findDisk(QList<DiskInfo> &disks, const QString &name)
{
    for (auto &d : disks)
        if (d.name == name)
            return &d;
    return nullptr;
}

static void resetSmart(DiskInfo &d)
{
    d.hasSmart = false;
    d.passed = d.temp = -1;
    d.poh = d.cycles = d.written = d.read = -1;
    d.ioApprox = false;
    d.life = d.health = -1;
    d.lifeSource.clear();
    d.remainingDays = -1;
    d.remainingAtLeast = false;
    d.severity = 0;
    d.problems.clear();
    d.smartMsg.clear();
    d.attrs.clear();
}

int applyProbeJson(QList<DiskInfo> &disks, const QByteArray &json, bool checkSize)
{
    auto doc = QJsonDocument::fromJson(json);
    auto root = doc.object();
    if (root.value("format").toString() != QLatin1String("luvarek-smart"))
        return 0;
    int n = 0;
    for (const auto &v : root.value("disks").toArray())
    {
        auto o = v.toObject();
        DiskInfo *d = findDisk(disks, o.value("name").toString());
        if (!d)
            continue;
        quint64 size = quint64(o.value("capacity").toDouble());
        if (checkSize && size && d->size && (size > d->size * 102 / 100 || size < d->size * 98 / 100))
            continue; // another disk now: the cached data is not about it
        resetSmart(*d);
        auto str = [&](const char *k) { return o.value(k).toString(); };
        auto i64 = [&](const char *k) { return qint64(o.value(k).toDouble(-1)); };
        if (!str("model").isEmpty())
            d->model = str("model");
        d->serial = str("serial");
        d->firmware = str("firmware");
        d->transport = str("transport");
        if (!str("type").isEmpty())
            d->type = str("type");
        d->hasSmart = o.value("has_smart").toBool();
        d->passed = o.value("passed").toInt(-1);
        d->temp = o.value("temperature").toInt(-1);
        d->poh = i64("power_on_hours");
        d->cycles = i64("power_cycles");
        d->written = i64("bytes_written");
        d->read = i64("bytes_read");
        d->ioApprox = o.value("io_approx").toBool();
        d->life = o.value("life").toDouble(-1);
        d->lifeSource = lifeSourceText(str("life_source"));
        d->health = o.value("health").toDouble(-1);
        d->remainingDays = i64("remaining_days");
        d->remainingAtLeast = o.value("remaining_at_least").toBool();
        d->severity = o.value("severity").toInt();
        for (const auto &pv : o.value("problems").toArray())
        {
            auto p = pv.toObject();
            QStringList args;
            for (const auto &a : p.value("args").toArray())
                args << a.toString();
            int sev = p.value("severity").toInt(1);
            d->problems << QString::fromUtf8(sev >= 2 ? "✖ " : "⚠ ") + problemText(p.value("code").toString(), args);
        }
        for (const auto &av : o.value("attributes").toArray())
        {
            auto a = av.toObject();
            SmartAttr s;
            int id = a.value("id").toInt();
            s.id = id ? QString::number(id) : QStringLiteral("-");
            s.name = id ? a.value("name").toString() : attributeLabel(a.value("name").toString());
            s.severity = a.value("severity").toInt();
            if (id)
            {
                s.value = QString::number(a.value("value").toInt());
                s.worst = QString::number(a.value("worst").toInt());
                s.thresh = QString::number(a.value("thresh").toInt());
            }
            s.raw = a.value("raw").toString();
            QString wf = a.value("when_failed").toString();
            if (!wf.isEmpty())
                s.status = wf;
            else if (s.severity >= 2)
                s.status = ltr("CRITICAL");
            else if (s.severity == 1)
                s.status = ltr("WARNING");
            d->attrs << s;
        }
        QString err = str("error");
        if (!d->hasSmart)
            d->smartMsg = err.isEmpty() ? ltr("This disk does not expose SMART data") : errorText(err);
        ++n;
    }
    return n;
}

int worstSeverity(const QList<DiskInfo> &disks)
{
    int worst = -1;
    for (const auto &d : disks)
        if (d.hasSmart)
            worst = std::max(worst, d.severity);
    return worst;
}

QString parentDiskOf(const QString &device)
{
    QString base = QFileInfo(QFileInfo(device).canonicalFilePath()).fileName();
    if (base.isEmpty())
        base = QFileInfo(device).fileName();
    for (int depth = 0; base.startsWith(QLatin1String("dm-")) && depth < 4; ++depth)
    {
        auto slaves = QDir("/sys/block/" + base + "/slaves").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        if (slaves.isEmpty())
            break;
        base = slaves.first();
    }
    const QString sys = "/sys/class/block/" + base;
    if (QFileInfo::exists(sys + "/partition"))
        return QFileInfo(QFileInfo(sys).canonicalFilePath()).dir().dirName();
    return base;
}

// ------------------------------------------------------------------ cache
QString cachePath()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    if (base.isEmpty())
        base = QDir::homePath() + "/.cache";
    return base + "/luvarek/disk-health.json";
}

bool saveCache(const QByteArray &json)
{
    QString path = cachePath();
    QDir().mkpath(QFileInfo(path).path());
    QFile::setPermissions(QFileInfo(path).path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(json);
    return f.commit();
}

QByteArray loadCache(qint64 *mtime)
{
    QFileInfo fi(cachePath());
    if (mtime)
        *mtime = fi.exists() ? fi.lastModified().toSecsSinceEpoch() : 0;
    QFile f(fi.filePath());
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

qint64 cacheTime()
{
    QFileInfo fi(cachePath());
    return fi.exists() ? fi.lastModified().toSecsSinceEpoch() : 0;
}

// ------------------------------------------------------------------ free space
int spaceState(quint64 total, quint64 free)
{
    if (!total)
        return SpaceUnknown;
    const double pct = 100.0 * double(free) / double(total);
    const quint64 gib = 1024ULL * 1024ULL * 1024ULL, freeGib = free / gib, totalGib = total / gib;
    // On small filesystems percentages are more meaningful than fixed GiB.
    if (pct < 5 || (totalGib >= 64 && freeGib < 2))
        return SpaceCritical;
    if (pct < 15 || (totalGib >= 64 && freeGib < 10))
        return SpaceLow;
    return pct < 40 ? SpaceNormal : SpaceGood;
}

QString spaceStateText(int state)
{
    switch (state)
    {
    case SpaceCritical: return ltr("Critical space");
    case SpaceLow: return ltr("Low space");
    case SpaceNormal: return ltr("Normal space");
    case SpaceGood: return ltr("Good space");
    default: return ltr("Unavailable");
    }
}

int stateToLevel(int state)
{
    switch (state)
    {
    case SpaceCritical: return 2;
    case SpaceLow: return 1;
    case SpaceNormal:
    case SpaceGood: return 0;
    default: return -1;
    }
}

QList<PartSpace> partitions(const QString &disk)
{
    QList<PartSpace> out;
    QFile f(QStringLiteral("/proc/self/mounts"));
    if (disk.isEmpty() || !f.open(QIODevice::ReadOnly))
        return out;
    static const QSet<QString> roFs = {"squashfs", "iso9660", "udf", "erofs", "cramfs"};
    QSet<QString> seen;
    for (const auto &line : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts))
    {
        auto c = line.split(' ');
        if (c.size() < 4 || !c[0].startsWith(QLatin1String("/dev/")) || seen.contains(c[0]))
            continue; // bind mounts and subvolumes share the device
        if (parentDiskOf(c[0]) != disk)
            continue;
        QString mount = decodeMountEscapes(c[1]);
        struct statvfs sv{};
        if (statvfs(mount.toLocal8Bit().constData(), &sv) != 0 || sv.f_blocks == 0)
            continue;
        seen.insert(c[0]);
        PartSpace p;
        p.dev = c[0];
        p.mount = mount;
        p.fstype = c[2];
        p.total = quint64(sv.f_blocks) * sv.f_frsize;
        p.free = quint64(sv.f_bavail) * sv.f_frsize;
        p.used = p.total > p.free ? p.total - p.free : 0;
        p.freePct = p.total ? 100.0 * double(p.free) / double(p.total) : 0;
        p.readonly = c[3].split(',').contains(QStringLiteral("ro")) || roFs.contains(p.fstype);
        p.state = p.readonly ? SpaceUnknown : spaceState(p.total, p.free);
        out << p;
    }
    return out;
}

SpaceSummary spaceSummary(const QString &disk)
{
    SpaceSummary s;
    for (const auto &p : partitions(disk))
    {
        if (p.readonly)
            continue; // a full squashfs is normal
        s.total += p.total;
        s.free += p.free;
    }
    if (s.total)
    {
        s.valid = true;
        s.used = s.total > s.free ? s.total - s.free : 0;
        s.freePct = 100.0 * double(s.free) / double(s.total);
        s.state = spaceState(s.total, s.free);
    }
    return s;
}

QList<PartSpace> mountedVolumes()
{
    QList<PartSpace> out;
    QFile f(QStringLiteral("/proc/self/mounts"));
    if (!f.open(QIODevice::ReadOnly))
        return out;
    static const QSet<QString> roFs = {"squashfs", "iso9660", "udf", "erofs", "cramfs"};
    QSet<QString> seen;
    for (const auto &line : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts))
    {
        auto c = line.split(' ');
        if (c.size() < 4 || !c[0].startsWith(QLatin1String("/dev/")) || seen.contains(c[0]))
            continue; // bind mounts and subvolumes share the device
        if (c[3].split(',').contains(QStringLiteral("ro")) || roFs.contains(c[2]))
            continue; // a full read-only image (live squashfs, CD) is normal
        QString mount = decodeMountEscapes(c[1]);
        struct statvfs sv{};
        if (statvfs(mount.toLocal8Bit().constData(), &sv) != 0 || sv.f_blocks == 0)
            continue;
        seen.insert(c[0]);
        PartSpace p;
        p.dev = c[0];
        p.mount = mount;
        p.fstype = c[2];
        p.total = quint64(sv.f_blocks) * sv.f_frsize;
        p.free = quint64(sv.f_bavail) * sv.f_frsize;
        p.used = p.total > p.free ? p.total - p.free : 0;
        p.freePct = p.total ? 100.0 * double(p.free) / double(p.total) : 0;
        p.state = spaceState(p.total, p.free);
        out << p;
    }
    std::sort(out.begin(), out.end(), [](const PartSpace &a, const PartSpace &b) { return a.mount < b.mount; });
    return out;
}

// ------------------------------------------------------------------ texts
QString problemText(const QString &code, const QStringList &a)
{
    auto arg = [&](int i) { return i < a.size() ? a[i] : QStringLiteral("?"); };
    if (code == "smart_failed")
        return ltr("Overall SMART: FAILED. The drive predicts a failure; back up your data now");
    if (code == "life_very_low")
        return ltr("Remaining life is very low: %1 %").arg(arg(0));
    if (code == "life_low")
        return ltr("Remaining life is low: %1 %").arg(arg(0));
    if (code == "high_temperature")
        return ltr("High temperature: %1 °C").arg(arg(0));
    if (code == "nvme_critical_warning")
        return ltr("The NVMe drive reports a critical warning (0x%1)").arg(arg(0).remove(QStringLiteral("0x")));
    if (code == "spare_low")
        return ltr("Spare blocks running out: %1 % (minimum %2 %)").arg(arg(0), arg(1));
    if (code == "media_errors")
        return ltr("%1 media or data integrity errors").arg(arg(0));
    if (code == "attribute_failing_now")
        return ltr("Attribute %1 is failing now").arg(arg(0));
    if (code == "attribute_failed_past")
        return ltr("Attribute %1 fell below its threshold in the past").arg(arg(0));
    if (code == "reallocated")
        return ltr("%1 reallocated sectors: the drive is remapping damaged areas").arg(arg(0));
    if (code == "pending")
        return ltr("%1 sectors pending reallocation").arg(arg(0));
    if (code == "offline_uncorrectable")
        return ltr("%1 uncorrectable offline sectors").arg(arg(0));
    if (code == "reported_uncorrectable")
        return ltr("%1 reported uncorrectable errors").arg(arg(0));
    if (code == "spin_retry")
        return ltr("Motor spin retries: %1").arg(arg(0));
    if (code == "crc_errors")
        return ltr("%1 link CRC errors (usually a cable or connector)").arg(arg(0));
    if (code == "scsi_failure_prediction")
        return ltr("The drive predicts a failure (SCSI sense %1/%2)").arg(arg(0), arg(1));
    return code;
}

QString errorText(const QString &code)
{
    if (code == "permission")
        return ltr("Administrator permissions are needed to read SMART");
    if (code == "smart_unsupported")
        return ltr("This disk does not support SMART");
    if (code == "smart_disabled")
        return ltr("SMART is disabled on this disk");
    if (code == "open")
        return ltr("The disk could not be opened");
    return ltr("This disk does not expose SMART data");
}

QString lifeSourceText(const QString &s)
{
    if (s.isEmpty())
        return {};
    if (s == "nvme")
        return ltr("100 − percentage used (NVMe)");
    if (s == "devstat")
        return ltr("100 − percentage used (ATA Device Statistics)");
    if (s == "scsi")
        return ltr("100 − percentage used (SCSI)");
    if (s == "mmc")
        return ltr("eMMC life time estimate");
    if (s.startsWith("attr:"))
        return ltr("attribute %1 %2 (normalized value)").arg(s.section(':', 1, 1), s.section(':', 2));
    return s;
}

QString attributeLabel(const QString &n)
{
    static const char *names[] = {LTR_NOOP("Critical warning"), LTR_NOOP("Percentage used"),
                                  LTR_NOOP("Available spare"), LTR_NOOP("Media and data integrity errors"),
                                  LTR_NOOP("Error log entries"), LTR_NOOP("Unsafe shutdowns"),
                                  LTR_NOOP("Temperature"), LTR_NOOP("Power-on hours"), LTR_NOOP("Power cycles")};
    for (auto name : names)
        if (n == QLatin1String(name))
            return ltr(name);
    return n;
}

QString formatIec(quint64 b)
{
    if (b < 1024)
        return ltr("%1 bytes").arg(b);
    static const char *units[] = {"KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    double v = double(b) / 1024.0;
    int u = 0;
    while (v >= 1024.0 && u < 5)
    {
        v /= 1024.0;
        ++u;
    }
    return QLocale().toString(v, 'f', 1) + ' ' + QLatin1String(units[u]);
}

QString formatSi(quint64 b)
{
    if (b < 1000)
        return ltr("%1 bytes").arg(b);
    static const char *units[] = {"kB", "MB", "GB", "TB", "PB", "EB"};
    double v = double(b) / 1000.0;
    int u = 0;
    while (v >= 1000.0 && u < 5)
    {
        v /= 1000.0;
        ++u;
    }
    return QLocale().toString(v, 'f', 1) + ' ' + QLatin1String(units[u]);
}

// ------------------------------------------------------------------ sensors
static int driverScore(const QString &chip)
{
    if (chip.startsWith("coretemp") || chip.startsWith("k10temp") || chip.startsWith("zenpower"))
        return 300;
    if (chip.startsWith("cpu_thermal") || chip.startsWith("cpu-thermal"))
        return 250;
    return 0; // motherboard, GPU and disk temperatures must never be called CPU
}

static int featureScore(const QString &label)
{
    if (label.contains("Package") || label.contains("Tdie"))
        return 120;
    if (label.contains("Tctl"))
        return 90;
    if (label.contains("Core"))
        return 60;
    return 0;
}

CpuTemperature cpuTemperature()
{
    CpuTemperature best;
    int bestScore = 0;
    auto consider = [&](double t, double hi, double crit, int score, const QString &source)
    {
        if (score <= bestScore || !std::isfinite(t) || t < -30 || t > 150)
            return;
        bestScore = score;
        best.valid = true;
        best.celsius = t;
        best.high = (hi >= 30 && hi <= 160) ? hi : 0;
        best.critical = (crit >= 35 && crit <= 160) ? crit : 0;
        if (best.high > 0 && best.critical > 0 && best.high > best.critical)
            best.high = 0;
        best.source = source;
    };
    static const QRegularExpression input(QStringLiteral("^temp(\\d+)_input$"));
    for (const auto &e : QDir("/sys/class/hwmon").entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        const QString p = "/sys/class/hwmon/" + e;
        const QString driver = readTrim(p + "/name");
        int ds = driverScore(driver);
        if (!ds)
            continue;
        for (const auto &file : QDir(p).entryList({"temp*_input"}, QDir::Files))
        {
            auto m = input.match(file);
            if (!m.hasMatch())
                continue;
            const QString idx = m.captured(1);
            bool ok = false;
            double t = readTrim(p + "/" + file).toDouble(&ok) / 1000.0;
            if (!ok)
                continue;
            double hi = readTrim(p + "/temp" + idx + "_max").toDouble() / 1000.0;
            double crit = readTrim(p + "/temp" + idx + "_crit").toDouble() / 1000.0;
            QString label = readTrim(p + "/temp" + idx + "_label");
            consider(t, hi, crit, ds + featureScore(label), driver + " · " + (label.isEmpty() ? file : label));
        }
    }
    if (best.valid)
        return best;
    for (const auto &e : QDir("/sys/class/thermal").entryList({"thermal_zone*"}, QDir::Dirs))
    {
        const QString p = "/sys/class/thermal/" + e;
        const QString type = readTrim(p + "/type");
        bool cpu = type.contains("x86_pkg_temp") || type.contains("cpu-thermal") || type.contains("cpu_thermal") ||
                   type.contains("k10temp");
        bool ok = false;
        double t = readTrim(p + "/temp").toDouble(&ok) / 1000.0;
        if (cpu && ok)
            consider(t, 0, 0, 150, type);
    }
    return best;
}

// ------------------------------------------------------------------ colours
QColor levelColor(int level, bool dark)
{
    // success/warning/error of the Luvarek (adw-gtk3) GTK themes: dark themes mix the
    // base colour with 40 % white, light themes with 17 % black.
    static const QColor darkBase[3] = {QColor("#26a269"), QColor("#e5a50a"), QColor("#c01c28")};
    static const QColor lightBase[3] = {QColor("#2ec27e"), QColor("#e5a50a"), QColor("#e01b24")};
    level = std::clamp(level, 0, 2);
    QColor c = dark ? darkBase[level] : lightBase[level];
    const double t = dark ? 0.4 : 0.17;
    const int to = dark ? 255 : 0;
    return QColor(int(c.red() * (1 - t) + to * t + 0.5), int(c.green() * (1 - t) + to * t + 0.5),
                  int(c.blue() * (1 - t) + to * t + 0.5));
}

QString trayColor(int level)
{
    switch (level)
    {
    case 0: return QStringLiteral("#7D9B37");
    case 1: return QStringLiteral("#E0A329");
    case 2: return QStringLiteral("#D84A3A");
    default: return QStringLiteral("#8A8F98");
    }
}

// ------------------------------------------------------------------ tray
void TraySummary::refresh(double cpuPercent)
{
    // Disks: sysfs plus the last root reading, reloaded when the cache changes.
    qint64 mtime = 0;
    QFileInfo cache(cachePath());
    mtime = cache.exists() ? cache.lastModified().toMSecsSinceEpoch() : 0;
    auto fresh = sysfsDisks();
    bool changed = fresh.size() != disks_.size();
    for (int i = 0; !changed && i < fresh.size(); ++i)
        changed = fresh[i].name != disks_[i].name || fresh[i].size != disks_[i].size;
    if (changed || mtime != cacheMtime_)
    {
        disks_ = fresh;
        applyProbeJson(disks_, loadCache(), true);
        cacheMtime_ = mtime;
    }

    auto span = [](int level, const QString &html) { return "<span style=\"color:" + trayColor(level) + "\">" + html + "</span>"; };
    QString cpu = cpuPercent >= 0
                      ? span(performanceLevel(cpuPercent), "<b>CPU</b>: " + number(cpuPercent) + "%")
                      : QStringLiteral("CPU: —");
    auto mem = ::monitor::memory();
    QString ram = QStringLiteral("RAM: —");
    quint64 total = mem.value("MemTotal") * 1024ULL, avail = mem.value("MemAvailable") * 1024ULL;
    if (total && avail <= total)
    {
        double pct = 100.0 * double(total - avail) / double(total);
        ram = span(performanceLevel(pct), "<b>RAM</b>: " + number(pct) + "% (" + formatTray(total - avail) + " / " +
                                              formatTray(total) + ")");
    }

    // Free space of every mounted drive: statvfs only, no privileges. The status icon keeps
    // following the root filesystem, as in Essora Storage Monitor.
    int state = SpaceUnknown;
    struct statvfs sv{};
    if (statvfs("/", &sv) == 0 && sv.f_blocks)
        state = spaceState(quint64(sv.f_blocks) * sv.f_frsize, quint64(sv.f_bavail) * sv.f_frsize);
    QString drives = "<b>" + ltr("Drives").toHtmlEscaped() + "</b>";
    const auto volumes = mountedVolumes();
    for (const auto &v : volumes)
        drives += "<br><b>" + v.mount.toHtmlEscaped() + "</b> (" + QFileInfo(v.dev).fileName().toHtmlEscaped() + ") · " +
                  span(stateToLevel(v.state), ltr("Free: %1 of %2 (%3%)")
                                                  .arg(formatTray(v.free), formatTray(v.total), number(v.freePct))
                                                  .toHtmlEscaped());
    if (volumes.isEmpty())
        drives += "<br>" + ltr("Unavailable").toHtmlEscaped();

    int health = worstSeverity(disks_);
    if (health >= 2)
        state = SpaceCritical;
    else if (health == 1 && (state == SpaceNormal || state == SpaceGood || state == SpaceUnknown))
        state = SpaceLow;

    QString temperature;
    auto t = cpuTemperature();
    if (t.valid)
    {
        int level = (t.critical > 0 && t.celsius >= t.critical) ? 2 : (t.high > 0 && t.celsius >= t.high) ? 1 : 0;
        if (level == 2)
            state = SpaceCritical;
        else if (level == 1 && (state == SpaceNormal || state == SpaceGood || state == SpaceUnknown))
            state = SpaceLow;
        QString note = (t.high <= 0 && t.critical <= 0) ? ltr(" (limits unavailable)") : QString();
        temperature = span(level, "<b>" + ltr("CPU temperature").toHtmlEscaped() + "</b>: " + number(t.celsius) +
                                      " °C" + note.toHtmlEscaped());
    }
    else
        temperature = ltr("CPU temperature").toHtmlEscaped() + QStringLiteral(": —");

    // Disk health only from the last root reading of the system monitor (the panel never
    // asks for privileges); until then, one line saying how to get it.
    QString disks;
    int withSmart = 0;
    for (const auto &d : disks_)
        withSmart += d.hasSmart ? 1 : 0;
    if (withSmart)
    {
        disks = "<b>" + ltr("Disks").toHtmlEscaped() + "</b>";
        int shown = 0;
        for (const auto &d : disks_)
        {
            if (!d.hasSmart)
                continue;
            if (shown >= 6)
            {
                disks += "<br>… +" + QString::number(withSmart - shown);
                break;
            }
            int level = d.severity >= 2 ? 2 : d.severity;
            QString verdict = d.severity >= 2 ? ltr("CRITICAL") : d.severity == 1 ? ltr("WARNING") : ltr("HEALTHY");
            disks += "<br>" + d.name.toHtmlEscaped() + " · " + (d.model.isEmpty() ? d.name : d.model).toHtmlEscaped() +
                     " · " + span(level, "<b>" + verdict.toHtmlEscaped() + "</b>");
            if (d.health >= 0)
                disks += " · " + ltr("health %1%").arg(number(d.health)).toHtmlEscaped();
            if (d.life >= 0)
                disks += " · " + ltr("%1% life").arg(number(d.life)).toHtmlEscaped();
            if (d.temp >= 0)
                disks += " · " + QString::number(d.temp) + " °C";
            ++shown;
        }
    }
    else if (cacheTime() == 0)
        disks = "<i>" + ltr("SMART not read yet. Open Luvarek System Monitor to check disk health.").toHtmlEscaped() + "</i>";

    // A padded block, like the GTK tooltip of Essora Storage Monitor.
    tooltip_ = "<table cellspacing=\"0\" cellpadding=\"4\"><tr><td style=\"white-space:nowrap\"><b>" + ltr("Luvarek System Monitor").toHtmlEscaped() + "</b><br>" + cpu +
               "<br>" + ram + "<br>" + temperature + "<br><br>" + drives +
               (disks.isEmpty() ? QString() : "<br><br>" + disks) + "</td></tr></table>";
    static const char *icons[] = {"unknown", "critical", "low", "normal", "good"};
    icon_ = QLatin1String(icons[std::clamp(state, 0, 4)]);
}
} // namespace luvarek::monitor
