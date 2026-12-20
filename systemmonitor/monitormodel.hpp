// SPDX-License-Identifier: GPL-3.0-or-later
// Data shared by the system monitor window and the panel tray (0.1.4-17): disks from
// sysfs plus the luvarek-smart JSON read as root, free space per mount, CPU temperature
// and the rich tray tooltip of Essora Storage Monitor. Qt Core only, no widgets.
#pragma once
#include <QByteArray>
#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>

namespace luvarek::monitor
{
struct SmartAttr
{
    QString id, name, value, worst, thresh, raw, status;
    int severity = 0;
};

struct DiskInfo
{
    QString name, model, serial, firmware, transport;
    QString type; // NVMe, SSD, HDD
    quint64 size = 0;
    bool rotational = false;
    bool hasSmart = false;
    int passed = -1;
    int temp = -1;
    qint64 poh = -1, cycles = -1, written = -1, read = -1;
    bool ioApprox = false;
    double life = -1;   // remaining endurance (wear) %
    QString lifeSource; // translated
    double health = -1; // overall health % (HD Sentinel style)
    qint64 remainingDays = -1;
    bool remainingAtLeast = false;
    int severity = 0;
    QStringList problems; // translated, "✖ …" / "⚠ …"
    QString smartMsg;     // translated reason when there is no SMART data
    QList<SmartAttr> attrs;
};

enum SpaceState { SpaceUnknown = 0, SpaceCritical, SpaceLow, SpaceNormal, SpaceGood };

struct PartSpace
{
    QString dev, mount, fstype;
    quint64 total = 0, free = 0, used = 0;
    double freePct = 0;
    int state = SpaceUnknown;
    bool readonly = false;
};

struct SpaceSummary
{
    bool valid = false;
    quint64 total = 0, free = 0, used = 0;
    double freePct = 0;
    int state = SpaceUnknown;
};

struct CpuTemperature
{
    bool valid = false;
    double celsius = 0, high = 0, critical = 0; // limits 0 = not published by the sensor
    QString source;
};

// ---- disks ----
QList<DiskInfo> sysfsDisks();
// Applies the probe's JSON to the matching disks. checkSize: data from a disk whose size
// changed (another disk in the same slot) is ignored. Returns the disks updated.
int applyProbeJson(QList<DiskInfo> &disks, const QByteArray &json, bool checkSize);
DiskInfo *findDisk(QList<DiskInfo> &disks, const QString &name);
int worstSeverity(const QList<DiskInfo> &disks); // -1 without SMART data
QString parentDiskOf(const QString &device);

// ---- shared cache (~/.cache/luvarek/disk-health.json), written after each root read ----
QString cachePath();
bool saveCache(const QByteArray &json);
QByteArray loadCache(qint64 *mtime = nullptr);
qint64 cacheTime(); // seconds since the epoch, 0 = never read

// ---- free space (same thresholds as Essora Storage Monitor) ----
int spaceState(quint64 total, quint64 free);
QString spaceStateText(int state);
int stateToLevel(int state); // 0 ok, 1 warning, 2 critical, -1 unknown
QList<PartSpace> partitions(const QString &disk);
SpaceSummary spaceSummary(const QString &disk);
// Every writable mounted /dev filesystem (one entry per device), sorted by mount point.
QList<PartSpace> mountedVolumes();

// ---- texts ----
QString problemText(const QString &code, const QStringList &args);
QString errorText(const QString &code);
QString lifeSourceText(const QString &source);
QString attributeLabel(const QString &englishName); // translates the NVMe rows
QString formatIec(quint64 bytes);                   // KiB, MiB, GiB
QString formatSi(quint64 bytes);                    // kB, MB, GB (disk makers)

// ---- sensors ----
CpuTemperature cpuTemperature();

// ---- colours ----
// GUI: the success/warning/error colours of the Luvarek GTK3 themes for this palette.
QColor levelColor(int level, bool darkPalette);
// Tray tooltip: the fixed Essora Storage Monitor colours.
QString trayColor(int level); // 0 normal, 1 high, 2 critical, -1 grey

// ---- tray ----
// The panel's tooltip and status icon, built like Essora Storage Monitor's.
class TraySummary
{
public:
    // cpuPercent < 0 when not sampled yet.
    void refresh(double cpuPercent);
    QString tooltip() const { return tooltip_; }
    QString iconState() const { return icon_; } // unknown, critical, low, normal, good

private:
    QList<DiskInfo> disks_;
    qint64 cacheMtime_ = -1;
    QString tooltip_, icon_ = QStringLiteral("unknown");
};
} // namespace luvarek::monitor
