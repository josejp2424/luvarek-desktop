// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-smart: byte buffers -> Device. Layouts follow the public ATA/ACS, SAT, NVMe
// and SPC/SBC specifications; no device access happens here.
#include "smart.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace luvarek::smart
{
namespace
{
uint64_t le(const uint8_t *p, int n)
{
    uint64_t v = 0;
    for (int i = n - 1; i >= 0; --i)
        v = (v << 8) | p[i];
    return v;
}

unsigned be16(const uint8_t *p) { return unsigned(p[0]) << 8 | p[1]; }

std::string trim(std::string s)
{
    const char *ws = " \t\r\n";
    auto a = s.find_first_not_of(ws);
    if (a == std::string::npos)
        return {};
    auto b = s.find_last_not_of(ws);
    return s.substr(a, b - a + 1);
}

// Printable ASCII only: firmware strings sometimes carry NULs or garbage.
std::string ascii(const uint8_t *p, int n)
{
    std::string s;
    for (int i = 0; i < n; ++i)
        s += (p[i] >= 0x20 && p[i] < 0x7f) ? char(p[i]) : ' ';
    return trim(s);
}

std::string number(uint64_t v) { return std::to_string(v); }

// Walks the parameters of a SCSI log page: header of 4 bytes, then parameter code (2),
// control (1), length (1) and data. Calls f(code, data, length) until it returns true.
template <class F> void scsiParameters(const uint8_t *page, int len, F f)
{
    if (len < 4)
        return;
    int end = std::min(len, int(be16(page + 2)) + 4);
    for (int i = 4; i + 4 <= end;)
    {
        unsigned code = be16(page + i);
        int plen = page[i + 3];
        if (i + 4 + plen > end)
            break;
        if (f(code, page + i + 4, plen))
            return;
        i += 4 + plen;
    }
}

// Minimum/maximum temperatures kept in the raw bytes r[0..5] of attributes 190/194, in
// the layouts drives commonly use (current temperature always in r[0]):
//   00 00 HL LH xx TT · 00 00 00 HL LH TT · xx HL xx LH xx TT · CC CC HL LH xx TT
bool temperatureRange(const uint8_t *r, int *lo, int *hi)
{
    const int t = int8_t(r[0]);
    auto pad = [](uint8_t b) { return b == 0x00 || b == 0xff; };
    auto range = [&](uint8_t a, uint8_t b)
    {
        int x = int8_t(a), y = int8_t(b);
        int l = std::min(x, y), h = std::max(x, y);
        if (l < -60 || h > 120 || l > t || t > h || (l == 0 && h == 0))
            return false;
        *lo = l;
        *hi = h;
        return true;
    };
    if (!r[4] && !r[5])
    {
        if (!r[2] && !r[3])
            return false;
        if (pad(r[1]) && range(r[2], r[3]))
            return true;
        return !r[3] && range(r[1], r[2]);
    }
    if (pad(r[1]) && pad(r[3]) && pad(r[5]) && range(r[2], r[4]))
        return true;
    return pad(r[1]) && range(r[2], r[3]) && *hi >= 40;
}
} // namespace

uint16_t ataWord(const uint8_t *id, int word) { return uint16_t(id[2 * word] | id[2 * word + 1] << 8); }

std::string ataString(const uint8_t *id, int firstWord, int words)
{
    std::string s;
    for (int w = firstWord; w < firstWord + words; ++w)
    {
        // ATA strings keep the first character of each pair in the high byte.
        for (uint8_t c : {id[2 * w + 1], id[2 * w]})
            s += (c >= 0x20 && c < 0x7f) ? char(c) : ' ';
    }
    return trim(s);
}

bool checksumOk(const uint8_t *s)
{
    unsigned sum = 0;
    for (int i = 0; i < 512; ++i)
        sum += s[i];
    return (sum & 0xff) == 0;
}

void decodeAtaIdentify(const uint8_t *id, Device &d)
{
    d.protocol = Protocol::Ata;
    d.serial = ataString(id, 10, 10);
    d.firmware = ataString(id, 23, 4);
    std::string model = ataString(id, 27, 20);
    if (!model.empty())
        d.model = model;

    auto valid = [&](int w) { uint16_t v = ataWord(id, w); return v != 0 && v != 0xffff; };
    uint64_t sectors = 0;
    if (valid(83) && (ataWord(id, 83) & (1u << 10)))
        sectors = le(id + 200, 8); // words 100-103
    if (!sectors)
        sectors = le(id + 120, 4); // words 60-61
    uint16_t w106 = ataWord(id, 106);
    d.logicalSector = 512;
    if ((w106 & 0xc000) == 0x4000 && (w106 & (1u << 12)))
    {
        uint32_t words = uint32_t(le(id + 234, 4)); // words 117-118
        if (words >= 256 && words <= 32768)
            d.logicalSector = words * 2;
    }
    if (sectors)
        d.capacity = sectors * d.logicalSector;

    uint16_t rot = ataWord(id, 217);
    if (rot == 1)
        d.rpm = 1;
    else if (rot >= 0x0401 && rot <= 0xfffe)
        d.rpm = rot;

    d.smartSupported = valid(82) && (ataWord(id, 82) & 1);
    d.smartEnabled = valid(85) && (ataWord(id, 85) & 1);
    uint16_t w84 = ataWord(id, 84), w87 = ataWord(id, 87);
    d.gplSupported = ((w84 & 0xc000) == 0x4000 && (w84 & (1u << 5))) ||
                     ((w87 & 0xc000) == 0x4000 && (w87 & (1u << 5)));
}

bool decodeAtaSmart(const uint8_t *data, const uint8_t *thr, Device &d)
{
    bool all0 = std::all_of(data, data + 362, [](uint8_t b) { return b == 0; });
    if (all0 || (!checksumOk(data) && le(data, 2) == 0))
        return false;
    bool solid = d.rpm == 1 || d.kind == Kind::Ssd;
    bool thresholdsOk = thr && checksumOk(thr);
    d.attributes.clear();
    for (int i = 0; i < 30; ++i)
    {
        const uint8_t *p = data + 2 + 12 * i;
        if (!p[0])
            continue;
        Attribute a;
        a.id = p[0];
        a.flags = int(le(p + 1, 2));
        a.prefailure = a.flags & 1;
        a.value = p[3];
        a.worst = p[4];
        a.raw = le(p + 5, 6);
        a.name = attributeName(a.id, solid);
        if (thresholdsOk)
            for (int k = 0; k < 30; ++k)
            {
                const uint8_t *t = thr + 2 + 12 * k;
                if (t[0] == p[0])
                {
                    a.threshold = t[1];
                    break;
                }
            }
        // A threshold of 0 never fails; 0xFE/0xFF are reserved ("always passing/failing" in
        // old drafts) and are not trusted. Normalised values 0, 0xFE and 0xFF are invalid.
        bool valueValid = a.value >= 1 && a.value <= 0xfd;
        if (a.threshold > 0 && a.threshold < 0xfe && valueValid)
        {
            if (a.value <= a.threshold)
                a.whenFailed = "FAILING_NOW";
            else if (a.worst >= 1 && a.worst <= 0xfd && a.worst <= a.threshold)
                a.whenFailed = "In_the_past";
        }
        uint32_t low = uint32_t(a.raw & 0xffffffffu);
        switch (a.id)
        {
        case 194:
        case 190:
        {
            int t = int(int8_t(p[5]));
            int lo = 0, hi = 0;
            if (temperatureRange(p + 5, &lo, &hi))
                a.rawText = std::to_string(t) + " (Min/Max " + std::to_string(lo) + "/" + std::to_string(hi) + ")";
            else
                a.rawText = std::to_string(t);
            if (t > 0 && t < 126 && (a.id == 194 || d.temperature < 0))
                d.temperature = t;
            break;
        }
        case 9:
            a.rawText = number(low);
            d.powerOnHours = low;
            break;
        case 12:
            a.rawText = number(low);
            d.powerCycles = low;
            break;
        case 241:
            a.rawText = number(a.raw);
            if (a.raw)
            {
                d.bytesWritten = int64_t(a.raw * d.logicalSector);
                d.ioApprox = true;
            }
            break;
        case 242:
            a.rawText = number(a.raw);
            if (a.raw)
            {
                d.bytesRead = int64_t(a.raw * d.logicalSector);
                d.ioApprox = true;
            }
            break;
        default:
            a.rawText = number(a.raw);
        }
        d.attributes.push_back(a);
    }
    d.hasSmart = d.hasSmart || !d.attributes.empty();
    return !d.attributes.empty();
}

void decodeDeviceStatisticsPage(const uint8_t *page, Device &d, int *percentageUsed)
{
    uint64_t header = le(page, 8);
    if ((header & 0xffff) != 1) // revision 1
        return;
    int number = int((header >> 16) & 0xff);
    auto stat = [&](int offset, uint64_t *value)
    {
        uint64_t q = le(page + offset, 8);
        if (!(q & (1ull << 63)) || !(q & (1ull << 62))) // supported, valid
            return false;
        *value = q & 0xffffffffffffull;
        return true;
    };
    uint64_t v = 0;
    switch (number)
    {
    case 1: // General Statistics
        if (stat(8, &v))
            d.powerCycles = int64_t(v);
        if (stat(16, &v))
            d.powerOnHours = int64_t(v & 0xffffffffu);
        if (stat(24, &v))
        {
            d.bytesWritten = int64_t(v * d.logicalSector);
            d.ioApprox = false;
        }
        if (stat(40, &v))
        {
            d.bytesRead = int64_t(v * d.logicalSector);
            d.ioApprox = false;
        }
        break;
    case 5: // Temperature Statistics
        if (stat(8, &v))
        {
            int t = int(int8_t(v & 0xff));
            if (t > -40 && t < 126)
                d.temperature = t;
        }
        break;
    case 7: // Solid State Device Statistics: Percentage Used Endurance Indicator
        if (stat(8, &v) && percentageUsed)
            *percentageUsed = int(v & 0xff);
        break;
    default:
        break;
    }
}

void decodeNvmeIdentifyController(const uint8_t *id, Device &d)
{
    d.protocol = Protocol::Nvme;
    d.kind = Kind::Nvme;
    d.serial = ascii(id + 4, 20);
    std::string model = ascii(id + 24, 40);
    if (!model.empty())
        d.model = model;
    d.firmware = ascii(id + 64, 8);
}

void decodeNvmeHealth(const uint8_t *p, Device &d)
{
    auto u128 = [&](int off) // counters are 128-bit; the low 64 bits are plenty
    { return int64_t(std::min<uint64_t>(le(p + off, 8), uint64_t(INT64_MAX))); };
    d.protocol = Protocol::Nvme;
    d.kind = Kind::Nvme;
    d.hasSmart = true;
    d.criticalWarning = p[0];
    unsigned kelvin = unsigned(le(p + 1, 2));
    if (kelvin > 200 && kelvin < 500)
        d.temperature = int(kelvin) - 273;
    d.spare = p[3];
    d.spareThreshold = p[4];
    d.percentageUsed = p[5];
    d.bytesRead = u128(32) * 512000;    // a data unit is 1000 blocks of 512 bytes
    d.bytesWritten = u128(48) * 512000;
    d.ioApprox = false;
    d.powerCycles = u128(112);
    d.powerOnHours = u128(128);
    d.unsafeShutdowns = u128(144);
    d.mediaErrors = u128(160);
    d.errorLogEntries = u128(176);
    d.passed = d.criticalWarning == 0 ? 1 : 0;

    // Shown in the attribute table like the GTK monitor (id 0 = no ATA id).
    auto add = [&](const char *name, std::string raw, int severity = 0)
    {
        Attribute a;
        a.name = name;
        a.rawText = std::move(raw);
        a.severity = severity;
        d.attributes.push_back(a);
    };
    char hex[16];
    std::snprintf(hex, sizeof hex, "0x%02x", d.criticalWarning);
    d.attributes.clear();
    add("Critical warning", hex, d.criticalWarning ? 2 : 0);
    add("Percentage used", std::to_string(d.percentageUsed) + " %");
    add("Available spare", std::to_string(d.spare) + " % (min " + std::to_string(d.spareThreshold) + " %)",
        d.spareThreshold > 0 && d.spare <= d.spareThreshold ? 2 : 0);
    add("Media and data integrity errors", std::to_string(d.mediaErrors),
        d.mediaErrors >= 10 ? 2 : d.mediaErrors > 0 ? 1 : 0);
    add("Error log entries", std::to_string(d.errorLogEntries));
    add("Unsafe shutdowns", std::to_string(d.unsafeShutdowns));
    if (d.temperature >= 0)
        add("Temperature", std::to_string(d.temperature) + " °C");
    add("Power-on hours", std::to_string(d.powerOnHours));
    add("Power cycles", std::to_string(d.powerCycles));
}

void decodeScsiInquiry(const uint8_t *inq, int len, Device &d)
{
    if (len < 36)
        return;
    std::string vendor = ascii(inq + 8, 8), product = ascii(inq + 16, 16);
    std::string model = vendor.empty() || vendor == "ATA" ? product : vendor + " " + product;
    if (!model.empty())
        d.model = model;
    if (d.firmware.empty())
        d.firmware = ascii(inq + 32, 4);
}

void decodeScsiTemperaturePage(const uint8_t *page, int len, Device &d)
{
    scsiParameters(page, len,
                   [&](unsigned code, const uint8_t *data, int plen)
                   {
                       if (code == 0 && plen >= 2 && data[1] != 0xff && data[1] < 126)
                       {
                           d.temperature = data[1];
                           return true;
                       }
                       return false;
                   });
}

void decodeScsiInformationalExceptions(const uint8_t *page, int len, Device &d, int *asc, int *ascq)
{
    scsiParameters(page, len,
                   [&](unsigned code, const uint8_t *data, int plen)
                   {
                       if (code != 0 || plen < 2)
                           return false;
                       if (asc)
                           *asc = data[0];
                       if (ascq)
                           *ascq = data[1];
                       d.hasSmart = true;
                       d.passed = data[0] == 0 ? 1 : 0;
                       if (plen >= 3 && data[2] && data[2] != 0xff && data[2] < 126 && d.temperature < 0)
                           d.temperature = data[2];
                       return true;
                   });
}

void decodeScsiSolidStatePage(const uint8_t *page, int len, int *percentageUsed)
{
    scsiParameters(page, len,
                   [&](unsigned code, const uint8_t *data, int plen)
                   {
                       if (code == 1 && plen >= 4)
                       {
                           if (percentageUsed)
                               *percentageUsed = data[3];
                           return true;
                       }
                       return false;
                   });
}

void decodeMmcLife(const std::string &lifeTime, const std::string &preEol, Device &d)
{
    unsigned a = 0, b = 0, eol = 0;
    int n = std::sscanf(lifeTime.c_str(), "%x %x", &a, &b);
    if (n >= 1 && (a || b))
    {
        // JEDEC: 0x01 = 0-10 % of the life used ... 0x0A = 90-100 %, 0x0B = exceeded.
        unsigned worst = std::max(a, n == 2 ? b : 0u);
        if (worst >= 1 && worst <= 0x0b)
        {
            d.life = std::clamp(105.0 - 10.0 * worst, 0.0, 100.0);
            d.lifeSource = "mmc";
            d.hasSmart = true;
        }
    }
    if (std::sscanf(preEol.c_str(), "%x", &eol) == 1 && eol >= 1 && eol <= 3)
    {
        d.hasSmart = true;
        d.passed = eol == 3 ? 0 : 1; // 3 = urgent: reserved blocks almost gone
    }
}
} // namespace luvarek::smart
