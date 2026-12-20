// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-disk-probe: reads the health of the physical disks with luvarek-smart and
// prints it as JSON. Runs as root (pkexec, gksu or sudo, started by the system monitor).
//
//   luvarek-disk-probe            every physical disk
//   luvarek-disk-probe sda        one disk (block device basename, no partition)
//   luvarek-disk-probe --version
//
// Accepts nothing else: no paths, no options passed to devices, no shell.
#include "smart/smart.hpp"

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char **argv)
{
    using namespace luvarek::smart;
    if (argc > 2)
        return 2;
    std::vector<std::string> names;
    if (argc == 2)
    {
        std::string arg = argv[1];
        if (arg == "--version")
        {
            std::cout << "luvarek-disk-probe " << LUVAREK_SMART_VERSION << '\n';
            return 0;
        }
        if (!validDiskName(arg))
            return 2;
        names.push_back(arg);
    }
    else
        names = listDisks();
    std::vector<Device> devices;
    devices.reserve(names.size());
    for (const auto &n : names)
        devices.push_back(probe(n));
    std::cout << toJson(devices);
    return 0;
}
