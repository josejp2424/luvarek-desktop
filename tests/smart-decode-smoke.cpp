// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-smart decoding and evaluation on synthetic sectors laid out as the ATA/ACS,
// NVMe and SPC specifications describe them. No device or root needed.
#include "smart/smart.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace luvarek::smart;

static int failures = 0;
#define CHECK(cond)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);         \
            ++failures;                                                                            \
        }                                                                                          \
    } while (0)

static void putWord(uint8_t *s, int w, uint16_t v)
{
    s[2 * w] = uint8_t(v);
    s[2 * w + 1] = uint8_t(v >> 8);
}

static void putString(uint8_t *s, int w, int words, const char *text)
{
    std::string t(text);
    t.resize(size_t(words) * 2, ' ');
    for (int i = 0; i < words; ++i)
    {
        s[2 * (w + i) + 1] = uint8_t(t[2 * i]);
        s[2 * (w + i)] = uint8_t(t[2 * i + 1]);
    }
}

static void seal(uint8_t *s) // ATA checksum in the last byte
{
    unsigned sum = 0;
    for (int i = 0; i < 511; ++i)
        sum += s[i];
    s[511] = uint8_t(-int(sum));
}

static void putAttr(uint8_t *data, int slot, int id, int flags, int value, int worst, uint64_t raw)
{
    uint8_t *p = data + 2 + 12 * slot;
    p[0] = uint8_t(id);
    p[1] = uint8_t(flags);
    p[2] = uint8_t(flags >> 8);
    p[3] = uint8_t(value);
    p[4] = uint8_t(worst);
    for (int i = 0; i < 6; ++i)
        p[5 + i] = uint8_t(raw >> (8 * i));
}

static void putThr(uint8_t *thr, int slot, int id, int t)
{
    thr[2 + 12 * slot] = uint8_t(id);
    thr[3 + 12 * slot] = uint8_t(t);
}

static bool hasProblem(const Device &d, const char *code)
{
    for (const auto &p : d.problems)
        if (p.code == code)
            return true;
    return false;
}

static void ataSsd()
{
    uint8_t id[512] = {};
    putWord(id, 0, 0x0040);
    putString(id, 10, 10, "50026B7782A1B2C3");
    putString(id, 23, 4, "SBFKB1H5");
    putString(id, 27, 20, "KINGSTON SA400S37240G");
    putWord(id, 82, 0x7469); // SMART supported
    putWord(id, 83, 0x7d09 | (1 << 10));
    putWord(id, 84, 0x4000 | (1 << 5)); // GPL
    putWord(id, 85, 0x7469); // SMART enabled
    putWord(id, 100, 0x6db0); // 468862128 sectors = 0x1BF244B0
    putWord(id, 100, 0x44b0);
    putWord(id, 101, 0x1bf2);
    putWord(id, 217, 1); // solid state
    id[510] = 0xa5;
    seal(id);
    CHECK(checksumOk(id));

    Device d;
    d.name = "sda";
    decodeAtaIdentify(id, d);
    CHECK(d.model == "KINGSTON SA400S37240G");
    CHECK(d.serial == "50026B7782A1B2C3");
    CHECK(d.firmware == "SBFKB1H5");
    CHECK(d.capacity == 468862128ull * 512);
    CHECK(d.rpm == 1);
    CHECK(d.smartSupported && d.smartEnabled && d.gplSupported);

    uint8_t data[512] = {}, thr[512] = {};
    data[0] = 0x10;
    putAttr(data, 0, 1, 0x0032, 100, 100, 0);
    putAttr(data, 1, 5, 0x0033, 100, 100, 0);
    putAttr(data, 2, 9, 0x0032, 100, 100, 15234);
    putAttr(data, 3, 12, 0x0032, 100, 100, 2211);
    putAttr(data, 4, 194, 0x0022, 34, 45, 34ull | 18ull << 16 | 45ull << 32);
    putAttr(data, 5, 231, 0x0000, 87, 87, 87);
    putAttr(data, 6, 241, 0x0032, 100, 100, 1000000);
    putAttr(data, 7, 190, 0x0032, 69, 69, 31ull | 31ull << 16 | 31ull << 24); // 00 00 HL LH xx TT
    seal(data);
    putThr(thr, 1, 5, 10);
    seal(thr);
    d.kind = Kind::Ssd;
    CHECK(decodeAtaSmart(data, thr, d));
    CHECK(d.attributes.size() == 8);
    CHECK(d.attributes[7].rawText == "31 (Min/Max 31/31)");
    CHECK(d.powerOnHours == 15234);
    CHECK(d.powerCycles == 2211);
    CHECK(d.temperature == 34);
    CHECK(d.attributes[4].rawText == "34 (Min/Max 18/45)");
    CHECK(d.attributes[5].name == "SSD_Life_Left");
    CHECK(d.attributes[1].threshold == 10);
    CHECK(d.ioApprox && d.bytesWritten == 1000000ll * 512);

    // Device Statistics page 1 and 7 (standard endurance, exact totals).
    uint8_t p1[512] = {}, p7[512] = {};
    auto q = [](uint8_t *pg, int off, uint64_t v)
    {
        v |= 3ull << 62;
        for (int i = 0; i < 8; ++i)
            pg[off + i] = uint8_t(v >> (8 * i));
    };
    p1[0] = 1, p1[2] = 1;
    q(p1, 16, 15300);
    q(p1, 24, 2000000);
    p7[0] = 1, p7[2] = 7;
    q(p7, 8, 13);
    int used = -1;
    decodeDeviceStatisticsPage(p1, d, &used);
    decodeDeviceStatisticsPage(p7, d, &used);
    CHECK(used == 13);
    CHECK(d.powerOnHours == 15300);
    CHECK(!d.ioApprox && d.bytesWritten == 2000000ll * 512);

    d.passed = 1;
    evaluate(d, used);
    CHECK(d.lifeSource == "devstat");
    CHECK(std::fabs(d.life - 87) < 0.01);
    CHECK(std::fabs(d.health - 87) < 0.01);
    CHECK(d.severity == 0 && d.problems.empty());
    // 15300 h for 13 %: 87 % more -> 15300*87/13/24 = 4266 days
    CHECK(d.remainingDays == 4266 && !d.remainingAtLeast);

    // Without Device Statistics: the vendor attribute 231 gives the same value.
    evaluate(d, -1);
    CHECK(d.lifeSource == "attr:231:SSD_Life_Left" && std::fabs(d.life - 87) < 0.01);
    std::printf("SSD health %.0f%% life %.0f%% (%s), %lld days\n", d.health, d.life, d.lifeSource.c_str(),
                (long long)d.remainingDays);
}

static void ataDamagedHdd()
{
    Device d;
    d.name = "sdb";
    d.kind = Kind::Hdd;
    d.rpm = 7200;
    d.protocol = Protocol::Ata;
    uint8_t data[512] = {}, thr[512] = {};
    data[0] = 0x10;
    putAttr(data, 0, 5, 0x0033, 98, 98, 8);    // 8 reallocated
    putAttr(data, 1, 197, 0x0032, 100, 100, 2); // 2 pending
    putAttr(data, 2, 199, 0x003e, 200, 200, 5); // CRC (cable)
    putAttr(data, 3, 202, 0x0032, 100, 100, 0); // HDD: not an endurance attribute
    putAttr(data, 4, 3, 0x0027, 20, 20, 0);     // spin-up time at its threshold
    seal(data);
    putThr(thr, 0, 5, 36);
    putThr(thr, 4, 3, 21);
    seal(thr);
    CHECK(decodeAtaSmart(data, thr, d));
    d.passed = 1;
    evaluate(d, -1);
    CHECK(d.life < 0); // 202 ignored on a hard disk
    CHECK(hasProblem(d, "reallocated") && hasProblem(d, "pending") && hasProblem(d, "crc_errors"));
    CHECK(hasProblem(d, "attribute_failing_now"));
    CHECK(d.severity == 2);
    CHECK(d.health >= 0 && d.health <= 10); // pre-failure attribute failing caps at 10 %
    std::printf("damaged HDD health %.0f%%, %zu problems\n", d.health, d.problems.size());

    // Same counters without the failing attribute: 8 + 2*3 = 14 points -> 84 %.
    d.attributes.pop_back();
    evaluate(d, -1);
    CHECK(std::fabs(d.health - std::round(100 * std::exp(-14.0 / 80))) < 0.01);
    CHECK(d.remainingDays == -1);
    std::printf("HDD with 8 reallocated + 2 pending: health %.0f%%\n", d.health);
}

static void nvme()
{
    uint8_t id[4096] = {};
    std::memcpy(id + 4, "S4EWNX0R123456      ", 20);
    std::memcpy(id + 24, "Samsung SSD 970 EVO Plus 500GB          ", 40);
    std::memcpy(id + 64, "2B2QEXM7", 8);
    uint8_t log[512] = {};
    log[0] = 0;
    log[1] = 0x36, log[2] = 0x01; // 310 K = 37 °C
    log[3] = 100, log[4] = 10, log[5] = 3;
    log[48] = 0x40, log[49] = 0x42, log[50] = 0x0f; // 1000000 data units
    log[112] = 0xe8, log[113] = 0x03;               // 1000 cycles
    log[128] = 0x88, log[129] = 0x13;               // 5000 h
    Device d;
    d.name = "nvme0n1";
    decodeNvmeIdentifyController(id, d);
    decodeNvmeHealth(log, d);
    evaluate(d);
    CHECK(d.model == "Samsung SSD 970 EVO Plus 500GB");
    CHECK(d.serial == "S4EWNX0R123456");
    CHECK(d.temperature == 37);
    CHECK(d.bytesWritten == 1000000ll * 512000);
    CHECK(d.powerOnHours == 5000 && d.powerCycles == 1000);
    CHECK(std::fabs(d.life - 97) < 0.01 && d.lifeSource == "nvme");
    CHECK(std::fabs(d.health - 97) < 0.01);
    CHECK(d.passed == 1 && d.severity == 0);
    CHECK(d.remainingDays == int64_t(5000.0 * 97 / 3 / 24));

    // Spare 0 / threshold 0 is "not reported" (QEMU, some controllers): no penalty.
    {
        uint8_t z[512] = {};
        z[1] = 0x36, z[2] = 0x01;
        Device e;
        decodeNvmeHealth(z, e);
        evaluate(e);
        CHECK(std::fabs(e.health - 100) < 0.01 && e.severity == 0);
    }

    log[0] = 0x04; // reliability degraded
    log[160] = 12; // media errors
    Device bad;
    decodeNvmeHealth(log, bad);
    evaluate(bad);
    CHECK(bad.passed == 0 && bad.severity == 2);
    CHECK(hasProblem(bad, "nvme_critical_warning") && hasProblem(bad, "media_errors") &&
          hasProblem(bad, "smart_failed"));
    CHECK(bad.health <= 10);
    std::printf("NVMe health %.0f%% (%lld days), degraded %.0f%%\n", d.health, (long long)d.remainingDays, bad.health);
}

static void scsiAndMmc()
{
    uint8_t temp[] = {0x0d, 0, 0, 12, 0, 0, 0x03, 2, 0, 41, 0, 1, 0x03, 2, 0, 65};
    uint8_t ie[] = {0x2f, 0, 0, 8, 0, 0, 0x03, 4, 0x5d, 0x10, 39, 0};
    uint8_t ssm[] = {0x11, 0, 0, 8, 0, 1, 0x03, 4, 0, 0, 0, 22};
    Device d;
    d.protocol = Protocol::Scsi;
    d.kind = Kind::Ssd;
    decodeScsiTemperaturePage(temp, sizeof temp, d);
    int asc = 0, ascq = 0, used = -1;
    decodeScsiInformationalExceptions(ie, sizeof ie, d, &asc, &ascq);
    decodeScsiSolidStatePage(ssm, sizeof ssm, &used);
    CHECK(d.temperature == 41);
    CHECK(asc == 0x5d && ascq == 0x10 && d.passed == 0);
    CHECK(used == 22);
    evaluate(d, used);
    CHECK(std::fabs(d.life - 78) < 0.01 && d.health <= 10);

    Device m;
    m.kind = Kind::Ssd;
    decodeMmcLife("0x02 0x03", "0x01", m);
    evaluate(m);
    CHECK(std::fabs(m.life - 75) < 0.01 && m.passed == 1 && std::fabs(m.health - 75) < 0.01);
}

static void json()
{
    Device d;
    d.name = "sda";
    d.model = "Quote \" and \\ back";
    d.problems.push_back({1, "pending", {"2"}});
    std::string j = toJson({d});
    CHECK(j.find("\"model\":\"Quote \\\" and \\\\ back\"") != std::string::npos);
    CHECK(j.find("\"code\":\"pending\",\"args\":[\"2\"]") != std::string::npos);
    CHECK(attributeName(231, true) == "SSD_Life_Left");
    CHECK(attributeName(202, false) == "Data_Address_Mark_Errs");
}

int main()
{
    ataSsd();
    ataDamagedHdd();
    nvme();
    scsiAndMmc();
    json();
    if (failures)
        std::fprintf(stderr, "%d check(s) failed\n", failures);
    else
        std::printf("luvarek-smart decode: all checks passed\n");
    return failures ? 1 : 0;
}
