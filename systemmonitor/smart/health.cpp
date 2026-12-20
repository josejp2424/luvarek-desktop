// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-smart: problems, severity, overall health and estimated remaining lifetime.
//
// Health (HD Sentinel style, our own formula, documented here so it can be checked):
//   start   100 %, or the remaining endurance (wear) of an SSD/NVMe/eMMC when known,
//           and no more than what the NVMe spare blocks leave;
//   damage  penalty points: reallocated sectors 1, current pending and offline
//           uncorrectable 3, reported uncorrectable 2, reallocation events 0.5,
//           spin retries 0.2, NVMe media/integrity errors 2 each;
//           health *= exp(-points / 80)   (8 bad sectors ~ 90 %, 55 ~ 50 %);
//   caps    SMART overall FAILED, a pre-failure attribute at/below its threshold, an
//           NVMe critical warning other than temperature or a SCSI failure prediction
//           cap it at 10 %; an old-age attribute at its threshold at 25 %; an attribute
//           that failed in the past at 70 %.
// Interface CRC errors (cable/connector) and temperature do not lower it; they are
// reported as problems. The formula of HD Sentinel itself is not public, so values are
// similar in spirit, not identical.
#include "smart.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace luvarek::smart
{
namespace
{
void add(Device &d, int severity, const char *code, std::vector<std::string> args = {})
{
    d.problems.push_back({severity, code, std::move(args)});
    d.severity = std::max(d.severity, severity);
}

std::string pct(double v)
{
    char b[16];
    std::snprintf(b, sizeof b, "%.0f", v);
    return b;
}

const Attribute *attribute(const Device &d, int id)
{
    for (const auto &a : d.attributes)
        if (a.id == id)
            return &a;
    return nullptr;
}

int64_t count(const Device &d, int id)
{
    auto a = attribute(d, id);
    return a ? int64_t(a->raw & 0xffffffffu) : 0;
}

// Remaining endurance of a SATA SSD from vendor attributes (normalised values that
// count down from 100). Only for solid-state drives: HDDs reuse some of these ids.
bool vendorLife(Device &d)
{
    static const int ids[] = {231, 169, 233, 177, 202, 173, 248};
    for (int id : ids)
        if (auto a = attribute(d, id); a && a->value >= 0 && a->value <= 100)
        {
            d.life = a->value;
            d.lifeSource = "attr:" + std::to_string(id) + ":" + a->name;
            return true;
        }
    return false;
}
} // namespace

void evaluate(Device &d, int percentageUsed)
{
    d.problems.clear();
    d.severity = 0;
    if (!d.error.empty() && !d.hasSmart)
    {
        d.health = -1;
        return;
    }

    if (d.kind == Kind::Unknown)
        d.kind = d.protocol == Protocol::Nvme ? Kind::Nvme : d.rpm == 1 ? Kind::Ssd : d.rpm > 1 ? Kind::Hdd : Kind::Unknown;
    bool solid = d.kind == Kind::Ssd || d.kind == Kind::Nvme;

    // ---- remaining endurance (life) ----
    if (d.protocol == Protocol::Nvme && d.percentageUsed >= 0)
    {
        d.life = std::clamp(100.0 - d.percentageUsed, 0.0, 100.0);
        d.lifeSource = "nvme";
    }
    else if (percentageUsed >= 0 && (solid || d.protocol == Protocol::Scsi))
    {
        d.life = std::clamp(100.0 - percentageUsed, 0.0, 100.0);
        d.lifeSource = d.protocol == Protocol::Scsi ? "scsi" : "devstat";
    }
    else if (d.protocol == Protocol::Ata && solid)
        vendorLife(d);

    // ---- problems (same rules and wording as the GTK Essora Monitor) ----
    double cap = 100;
    for (auto &a : d.attributes)
    {
        if (a.id == 0)
            continue;
        if (a.whenFailed == "FAILING_NOW")
        {
            int sev = a.prefailure ? 2 : 1;
            a.severity = std::max(a.severity, sev);
            add(d, sev, "attribute_failing_now", {a.name});
            cap = std::min(cap, a.prefailure ? 10.0 : 25.0);
        }
        else if (a.whenFailed == "In_the_past")
        {
            a.severity = std::max(a.severity, 1);
            add(d, 1, "attribute_failed_past", {a.name});
            cap = std::min(cap, 70.0);
        }
        int64_t raw = int64_t(a.raw & 0xffffffffu);
        switch (a.id)
        {
        case 5:
            if (raw > 0)
            {
                int sev = raw >= 100 ? 2 : 1;
                a.severity = std::max(a.severity, sev);
                add(d, sev, "reallocated", {std::to_string(raw)});
            }
            break;
        case 187:
        case 197:
        case 198:
            if (raw > 0)
            {
                int sev = raw >= 10 ? 2 : 1;
                a.severity = std::max(a.severity, sev);
                add(d, sev, a.id == 197 ? "pending" : a.id == 198 ? "offline_uncorrectable" : "reported_uncorrectable",
                    {std::to_string(raw)});
            }
            break;
        case 10:
            if (raw > 0 && !solid)
            {
                a.severity = std::max(a.severity, 1);
                add(d, 1, "spin_retry", {std::to_string(raw)});
            }
            break;
        case 199:
            if (raw > 0)
            {
                a.severity = std::max(a.severity, 1);
                add(d, 1, "crc_errors", {std::to_string(raw)});
            }
            break;
        default:
            break;
        }
    }

    if (d.protocol == Protocol::Nvme)
    {
        if (d.criticalWarning > 0)
        {
            char hex[16];
            std::snprintf(hex, sizeof hex, "0x%02x", d.criticalWarning);
            add(d, 2, "nvme_critical_warning", {hex});
            if (d.criticalWarning & ~0x02) // anything but the temperature bit
                cap = std::min(cap, 10.0);
        }
        if (d.spare >= 0 && d.spareThreshold > 0 && d.spare <= d.spareThreshold)
            add(d, 2, "spare_low", {std::to_string(d.spare), std::to_string(d.spareThreshold)});
        if (d.mediaErrors > 0)
            add(d, d.mediaErrors >= 10 ? 2 : 1, "media_errors", {std::to_string(d.mediaErrors)});
    }

    if (d.passed == 0)
    {
        add(d, 2, "smart_failed");
        cap = std::min(cap, 10.0);
    }
    if (d.life >= 0)
    {
        if (d.life <= 10)
            add(d, 2, "life_very_low", {pct(d.life)});
        else if (d.life <= 20)
            add(d, 1, "life_low", {pct(d.life)});
    }
    int hot = d.kind == Kind::Hdd ? 55 : 70;
    if (d.temperature >= hot)
        add(d, 1, "high_temperature", {std::to_string(d.temperature)});

    // ---- health ----
    if (!d.hasSmart)
    {
        d.health = -1;
        return;
    }
    double h = d.life >= 0 ? d.life : 100.0;
    // Spare 0 with threshold 0 means "not reported" (some controllers and emulators).
    if (d.spare >= 0 && d.spare < 100 && d.spareThreshold > 0 && d.spareThreshold < 100)
        h = std::min(h, std::max(0.0, 100.0 * (d.spare - d.spareThreshold) / (100.0 - d.spareThreshold)));
    double points = 1.0 * count(d, 5) + 3.0 * count(d, 197) + 3.0 * count(d, 198) + 2.0 * count(d, 187) +
                    0.5 * count(d, 196) + (solid ? 0.0 : 0.2 * count(d, 10));
    if (d.mediaErrors > 0)
        points += 2.0 * double(d.mediaErrors);
    h *= std::exp(-points / 80.0);
    h = std::min(h, cap);
    d.health = std::round(std::clamp(h, 0.0, 100.0));

    // ---- estimated remaining lifetime (power-on time at the current wear rate) ----
    d.remainingDays = -1;
    d.remainingAtLeast = false;
    if (d.life >= 0 && d.powerOnHours > 24)
    {
        double used = 100.0 - d.life;
        if (used >= 1.0)
            d.remainingDays = int64_t(std::min(99999.0, double(d.powerOnHours) * d.life / used / 24.0));
        else if (d.life > 0)
        {
            // Less than 1 % used so far: at most 1 % per powerOnHours, so at least this much.
            d.remainingDays = int64_t(std::min(99999.0, double(d.powerOnHours) * d.life / 24.0));
            d.remainingAtLeast = true;
        }
    }
}
} // namespace luvarek::smart
