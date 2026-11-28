// SPDX-License-Identifier: GPL-3.0-or-later
// The desktop widget's RAM meter (dev26-fix1: it always showed 0 %).
#include "meminfo.hpp"
#include <iostream>
int main()
{
    const QByteArray sample = "MemTotal:       16000000 kB\nMemFree:         2000000 kB\n"
                              "MemAvailable:    4000000 kB\nBuffers:          500000 kB\nCached:          3000000 kB\n";
    if (luvarek::memoryUsedPercent(sample) != 75)
        return 1;
    // Old kernels: no MemAvailable -> free + buffers + cached = 5.5 GB of 16 GB.
    if (luvarek::memoryUsedPercent("MemTotal: 16000000 kB\nMemFree: 2000000 kB\nBuffers: 500000 kB\nCached: 3000000 kB\n") != 66)
        return 2;
    if (luvarek::memoryUsedPercent("garbage") != -1)
        return 3;
    // The real file: a running system uses more than 0 % and less than 100 %.
    const int real = luvarek::memoryUsedPercent();
    if (real <= 0 || real >= 100)
        return 4;
    std::cout << "PASS: RAM in use " << real << "%\n";
    return 0;
}
