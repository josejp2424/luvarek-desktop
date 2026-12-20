// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-smart: Device -> JSON, the format luvarek-disk-probe prints and the Qt
// programs (system monitor and panel tooltip) read. Format "luvarek-smart" version 1.
#include "smart.hpp"

#include <cmath>
#include <cstdio>

namespace luvarek::smart
{
namespace
{
std::string esc(const std::string &s)
{
    std::string o = "\"";
    for (unsigned char c : s)
    {
        switch (c)
        {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (c < 0x20)
            {
                char b[8];
                std::snprintf(b, sizeof b, "\\u%04x", c);
                o += b;
            }
            else
                o += char(c);
        }
    }
    return o + "\"";
}

const char *kindName(Kind k)
{
    switch (k)
    {
    case Kind::Hdd: return "HDD";
    case Kind::Ssd: return "SSD";
    case Kind::Nvme: return "NVMe";
    default: return "";
    }
}

const char *protocolName(Protocol p)
{
    switch (p)
    {
    case Protocol::Ata: return "ATA";
    case Protocol::Nvme: return "NVMe";
    case Protocol::Scsi: return "SCSI";
    default: return "";
    }
}

std::string num(double v)
{
    if (!std::isfinite(v))
        return "-1";
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", v);
    return b;
}
} // namespace

std::string toJson(const std::vector<Device> &devices)
{
    std::string o = "{\"format\":\"luvarek-smart\",\"version\":1,\"disks\":[";
    for (size_t i = 0; i < devices.size(); ++i)
    {
        const Device &d = devices[i];
        if (i)
            o += ',';
        o += "{\"name\":" + esc(d.name) + ",\"model\":" + esc(d.model) + ",\"serial\":" + esc(d.serial) +
             ",\"firmware\":" + esc(d.firmware) + ",\"transport\":" + esc(d.transport) +
             ",\"capacity\":" + std::to_string(d.capacity) + ",\"type\":" + esc(kindName(d.kind)) +
             ",\"protocol\":" + esc(protocolName(d.protocol)) + ",\"rpm\":" + std::to_string(d.rpm) +
             ",\"error\":" + esc(d.error) + ",\"has_smart\":" + (d.hasSmart ? "true" : "false") +
             ",\"passed\":" + std::to_string(d.passed) + ",\"temperature\":" + std::to_string(d.temperature) +
             ",\"power_on_hours\":" + std::to_string(d.powerOnHours) +
             ",\"power_cycles\":" + std::to_string(d.powerCycles) +
             ",\"bytes_written\":" + std::to_string(d.bytesWritten) +
             ",\"bytes_read\":" + std::to_string(d.bytesRead) + ",\"io_approx\":" + (d.ioApprox ? "true" : "false") +
             ",\"life\":" + num(d.life) + ",\"life_source\":" + esc(d.lifeSource) + ",\"health\":" + num(d.health) +
             ",\"remaining_days\":" + std::to_string(d.remainingDays) +
             ",\"remaining_at_least\":" + (d.remainingAtLeast ? "true" : "false") +
             ",\"severity\":" + std::to_string(d.severity) + ",\"problems\":[";
        for (size_t k = 0; k < d.problems.size(); ++k)
        {
            const Problem &p = d.problems[k];
            if (k)
                o += ',';
            o += "{\"severity\":" + std::to_string(p.severity) + ",\"code\":" + esc(p.code) + ",\"args\":[";
            for (size_t a = 0; a < p.args.size(); ++a)
                o += (a ? "," : "") + esc(p.args[a]);
            o += "]}";
        }
        o += "],\"attributes\":[";
        for (size_t k = 0; k < d.attributes.size(); ++k)
        {
            const Attribute &a = d.attributes[k];
            if (k)
                o += ',';
            o += "{\"id\":" + std::to_string(a.id) + ",\"name\":" + esc(a.name) + ",\"value\":" + std::to_string(a.value) +
                 ",\"worst\":" + std::to_string(a.worst) + ",\"thresh\":" + std::to_string(a.threshold) +
                 ",\"raw\":" + esc(a.rawText) + ",\"prefailure\":" + (a.prefailure ? "true" : "false") +
                 ",\"when_failed\":" + esc(a.whenFailed) + ",\"severity\":" + std::to_string(a.severity) + "}";
        }
        o += "]}";
    }
    return o + "]}\n";
}
} // namespace luvarek::smart
