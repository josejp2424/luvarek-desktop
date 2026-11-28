// SPDX-License-Identifier: GPL-3.0-or-later
// Memory in use, in percent, from the text of /proc/meminfo.
#pragma once
#include <QByteArray>
#include <QFile>
#include <QList>
#include <algorithm>

namespace luvarek
{
// -1 when MemTotal is missing. Without MemAvailable (kernels before 3.14),
// free + buffers + cached is used instead.
inline int memoryUsedPercent(const QByteArray &meminfo)
{
    quint64 total = 0, available = 0, free = 0, buffers = 0, cached = 0;
    bool haveAvailable = false;
    for (const QByteArray &raw : meminfo.split('\n'))
    {
        const QList<QByteArray> f = raw.simplified().split(' ');
        if (f.size() < 2)
            continue;
        const quint64 kb = f[1].toULongLong();
        if (f[0] == "MemTotal:")
            total = kb;
        else if (f[0] == "MemAvailable:")
            available = kb, haveAvailable = true;
        else if (f[0] == "MemFree:")
            free = kb;
        else if (f[0] == "Buffers:")
            buffers = kb;
        else if (f[0] == "Cached:")
            cached = kb;
    }
    if (total == 0)
        return -1;
    if (!haveAvailable)
        available = std::min(total, free + buffers + cached);
    return std::clamp(int(100.0 * (1.0 - double(available) / double(total)) + 0.5), 0, 100);
}
// /proc files report size 0, so QFile::atEnd() is true before reading anything:
// they must be read with readAll(), never with an atEnd() loop.
inline int memoryUsedPercent()
{
    QFile f("/proc/meminfo");
    return f.open(QIODevice::ReadOnly) ? memoryUsedPercent(f.readAll()) : -1;
}
} // namespace luvarek
