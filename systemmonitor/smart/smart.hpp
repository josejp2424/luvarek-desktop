// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-smart: Luvarek's own disk health library (0.1.4-17).
//
// Reads ATA/SATA (through SCSI/ATA Translation, as libata and USB bridges expose it),
// NVMe and plain SCSI devices on Linux with fixed, read-only commands, and decodes
// them without smartmontools, hdsentinel or any other program or database.
//
//   transport.cpp  Linux ioctls (SG_IO, NVME_IOCTL_ADMIN_CMD); only this file touches
//                  a device. Everything else works on byte buffers, so it is testable.
//   decode.cpp     IDENTIFY, SMART data/thresholds, Device Statistics, NVMe logs, SCSI
//                  log pages: bytes -> Device.
//   health.cpp     problems, severity, "Health" percentage (HD Sentinel style) and the
//                  estimated remaining lifetime.
//   names.cpp      common names of the ATA attributes.
//   json.cpp       Device -> JSON (the probe's output, read by the Qt programs).
//
// No Qt: the probe that links it runs as root and stays small.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace luvarek::smart
{
enum class Protocol { Unknown, Ata, Nvme, Scsi };
enum class Kind { Unknown, Hdd, Ssd, Nvme };

struct Attribute
{
    int id = 0;
    std::string name;
    int flags = 0;
    int value = 0, worst = 0, threshold = 0;
    uint64_t raw = 0;     // 48-bit raw value
    std::string rawText;  // as shown to the user
    bool prefailure = false;
    std::string whenFailed; // "", "FAILING_NOW", "In_the_past"
    int severity = 0;       // 0 ok, 1 warning, 2 critical
};

// Problems carry a code and arguments; the GUI translates them.
//   smart_failed · life_very_low(pct) · life_low(pct) · high_temperature(°C)
//   nvme_critical_warning(hex) · spare_low(spare, threshold) · media_errors(n)
//   attribute_failing_now(name) · attribute_failed_past(name)
//   attribute_below_threshold(name, value, threshold) · reallocated(n) · pending(n)
//   offline_uncorrectable(n) · reported_uncorrectable(n) · spin_retry(n) · crc_errors(n)
//   scsi_failure_prediction(asc, ascq) · reallocation_events(n)
struct Problem
{
    int severity = 1;
    std::string code;
    std::vector<std::string> args;
};

struct Device
{
    std::string name; // sda, nvme0n1
    std::string model, serial, firmware;
    std::string transport; // "SATA", "USB", "NVMe", "SCSI", "virtio", "MMC"
    uint64_t capacity = 0; // bytes
    unsigned logicalSector = 512;
    Protocol protocol = Protocol::Unknown;
    Kind kind = Kind::Unknown;
    int rpm = -1; // 1 = solid state, >1 rotation rate, -1 unknown

    // empty when the device was read; otherwise
    // permission · open · unsupported · smart_unsupported · smart_disabled · invalid
    std::string error;
    bool hasSmart = false;
    int passed = -1; // -1 unknown, 0 failing, 1 passed
    int temperature = -1;
    int64_t powerOnHours = -1, powerCycles = -1;
    int64_t bytesWritten = -1, bytesRead = -1;
    bool ioApprox = false; // totals from vendor attributes, units depend on the maker

    double life = -1;       // remaining endurance (wear), %
    std::string lifeSource; // nvme · devstat · attr:<id>:<name> · scsi · mmc
    double health = -1;     // overall health, %
    int64_t remainingDays = -1; // estimated power-on days left at the current wear rate
    bool remainingAtLeast = false; // wear below 1 %: remainingDays is a lower bound
    int severity = 0;           // 0 healthy, 1 warning, 2 critical

    // ATA
    bool smartSupported = false, smartEnabled = false, gplSupported = false;

    // NVMe
    int criticalWarning = -1, spare = -1, spareThreshold = -1, percentageUsed = -1;
    int64_t mediaErrors = -1, errorLogEntries = -1, unsafeShutdowns = -1;

    std::vector<Problem> problems;
    std::vector<Attribute> attributes;
};

// Physical disks under /sys/block (no loop, ram, zram, dm, md, sr, ...), sorted.
std::vector<std::string> listDisks();
// A block device basename that may be probed (letters, digits, '-', '_', no partition).
bool validDiskName(const std::string &name);
// Opens /dev/<name> and reads everything it can. Needs root for the ATA/NVMe commands.
Device probe(const std::string &name);

// ---- decoding: byte buffers -> Device (no device access) ----
uint16_t ataWord(const uint8_t *identify, int word);
std::string ataString(const uint8_t *identify, int firstWord, int words);
bool checksumOk(const uint8_t *sector512);
void decodeAtaIdentify(const uint8_t *identify512, Device &d);
// data and thresholds are the 512-byte SMART READ DATA / READ THRESHOLDS sectors;
// thresholds may be nullptr.
bool decodeAtaSmart(const uint8_t *data512, const uint8_t *thresholds512, Device &d);
// One 512-byte page of the ATA Device Statistics log (log address 04h).
void decodeDeviceStatisticsPage(const uint8_t *page512, Device &d, int *percentageUsed);
void decodeNvmeIdentifyController(const uint8_t *identify4096, Device &d);
void decodeNvmeHealth(const uint8_t *log512, Device &d);
void decodeScsiInquiry(const uint8_t *inq, int len, Device &d);
void decodeScsiTemperaturePage(const uint8_t *page, int len, Device &d);
// Informational exceptions page 2Fh: sets asc/ascq (0 when no failure is predicted).
void decodeScsiInformationalExceptions(const uint8_t *page, int len, Device &d, int *asc,
                                       int *ascq);
void decodeScsiSolidStatePage(const uint8_t *page, int len, int *percentageUsed);
// eMMC: sysfs device/life_time ("0x01 0x02") and device/pre_eol_info ("0x01").
void decodeMmcLife(const std::string &lifeTime, const std::string &preEol, Device &d);

std::string attributeName(int id, bool solidState);

// ---- evaluation ----
// Fills life (from the decoded data), problems, severity, health and remainingDays.
// percentageUsed: ATA Device Statistics / SCSI endurance indicator, -1 if absent.
void evaluate(Device &d, int percentageUsed = -1);

std::string toJson(const std::vector<Device> &devices);
} // namespace luvarek::smart
