// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-smart: the only part that talks to devices. Every command is fixed and
// read-only: IDENTIFY, SMART RETURN STATUS / READ DATA / READ THRESHOLDS / READ LOG,
// READ LOG EXT, NVMe Identify and Get Log Page, SCSI INQUIRY and LOG SENSE. Nothing is
// written, enabled, tested or reset.
#include "smart.hpp"

#include <fcntl.h>
#include <linux/nvme_ioctl.h>
#include <scsi/sg.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace luvarek::smart
{
namespace
{
std::string readFile(const fs::path &p)
{
    std::ifstream f(p);
    std::string s;
    std::getline(f, s, '\0');
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    while (!s.empty() && s.front() == ' ')
        s.erase(s.begin());
    return s;
}

class Fd
{
public:
    explicit Fd(int fd) : fd_(fd) {}
    ~Fd()
    {
        if (fd_ >= 0)
            ::close(fd_);
    }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    int get() const { return fd_; }

private:
    int fd_;
};

// ---------------------------------------------------------------- SCSI generic
enum class Dir { None, In };

struct SgResult
{
    bool ok = false;     // command completed (GOOD, or CHECK CONDITION we can read)
    int status = -1;     // SCSI status
    int senseKey = -1, asc = -1, ascq = -1;
    std::array<uint8_t, 64> sense{};
    int senseLen = 0;
    int err = 0;         // errno of the ioctl
};

SgResult sgio(int fd, const uint8_t *cdb, int cdbLen, uint8_t *data, int len, Dir dir, unsigned timeoutMs = 5000)
{
    SgResult r;
    sg_io_hdr_t h{};
    h.interface_id = 'S';
    h.cmd_len = static_cast<unsigned char>(cdbLen);
    h.cmdp = const_cast<uint8_t *>(cdb);
    h.mx_sb_len = sizeof r.sense;
    h.sbp = r.sense.data();
    h.dxfer_direction = dir == Dir::In ? SG_DXFER_FROM_DEV : SG_DXFER_NONE;
    h.dxferp = dir == Dir::In ? data : nullptr;
    h.dxfer_len = dir == Dir::In ? unsigned(len) : 0;
    h.timeout = timeoutMs;
    if (ioctl(fd, SG_IO, &h) < 0)
    {
        r.err = errno;
        return r;
    }
    r.status = h.status;
    r.senseLen = h.sb_len_wr;
    if (r.senseLen > 2)
    {
        if ((r.sense[0] & 0x7f) >= 0x72) // descriptor format
        {
            r.senseKey = r.sense[1] & 0x0f;
            r.asc = r.sense[2];
            r.ascq = r.sense[3];
        }
        else if (r.senseLen > 13)
        {
            r.senseKey = r.sense[2] & 0x0f;
            r.asc = r.sense[12];
            r.ascq = r.sense[13];
        }
    }
    const int driver = h.driver_status & 0x0f; // DRIVER_OK 0, DRIVER_SENSE 8
    if (h.host_status || (driver != 0 && driver != 0x08))
        return r;
    if (h.status == 0)
        r.ok = true;
    else if (h.status == 2 && (r.senseKey == 0 || r.senseKey == 1)) // no sense / recovered
        r.ok = true;
    return r;
}

// ---------------------------------------------------------------- ATA over SAT
struct AtaTaskfile
{
    uint16_t features = 0, count = 0;
    uint64_t lba = 0;
    uint8_t device = 0, command = 0;
};

enum class Sat { Sat16, Sat12 };

struct AtaResult
{
    bool ok = false;
    bool haveRegs = false;
    uint8_t status = 0, error = 0;
    uint64_t lba = 0; // returned LBA (lba low/mid/high)
    int err = 0;
};

// Returned registers: SAT "ATA Status Return" sense descriptor (type 09h) or, from some
// bridges, the fixed sense format with the registers in the information fields.
bool returnedRegisters(const SgResult &s, AtaResult &a)
{
    if (s.senseLen < 8)
        return false;
    const uint8_t *b = s.sense.data();
    if ((b[0] & 0x7f) >= 0x72)
    {
        int total = std::min(s.senseLen, 8 + b[7]);
        for (int i = 8; i + 1 < total;)
        {
            int len = b[i + 1] + 2;
            if (i + len > total)
                break;
            if (b[i] == 0x09 && len >= 14)
            {
                a.error = b[i + 3];
                a.status = b[i + 13];
                a.lba = uint64_t(b[i + 7]) | uint64_t(b[i + 9]) << 8 | uint64_t(b[i + 11]) << 16;
                return a.haveRegs = true;
            }
            if (len <= 2)
                break;
            i += len;
        }
        return false;
    }
    if (s.senseLen >= 12 && (b[0] & 0x7f) == 0x70)
    {
        a.error = b[3];
        a.status = b[4];
        a.lba = uint64_t(b[9]) | uint64_t(b[10]) << 8 | uint64_t(b[11]) << 16;
        return a.haveRegs = true;
    }
    return false;
}

AtaResult ata(int fd, Sat sat, const AtaTaskfile &t, uint8_t *data, int sectors, bool wantRegisters)
{
    AtaResult a;
    const bool in = data && sectors > 0;
    const bool ext = t.command == 0x2f; // READ LOG EXT is the only 48-bit command used
    // protocol: 3 = non-data, 4 = PIO data-in
    uint8_t protocol = in ? 4 : 3;
    // ck_cond | t_dir | byte_block | t_length (2 = transfer length in the count field)
    uint8_t flags = uint8_t((wantRegisters ? 0x20 : 0) | (in ? 0x0e : 0));
    std::array<uint8_t, 16> cdb{};
    int cdbLen;
    if (sat == Sat::Sat16)
    {
        cdb[0] = 0x85;
        cdb[1] = uint8_t(protocol << 1 | (ext ? 1 : 0));
        cdb[2] = flags;
        cdb[3] = uint8_t(t.features >> 8);
        cdb[4] = uint8_t(t.features);
        cdb[5] = uint8_t(t.count >> 8);
        cdb[6] = uint8_t(t.count);
        cdb[7] = uint8_t(t.lba >> 24);
        cdb[8] = uint8_t(t.lba);
        cdb[9] = uint8_t(t.lba >> 32);
        cdb[10] = uint8_t(t.lba >> 8);
        cdb[11] = uint8_t(t.lba >> 40);
        cdb[12] = uint8_t(t.lba >> 16);
        cdb[13] = t.device;
        cdb[14] = t.command;
        cdbLen = 16;
    }
    else
    {
        if (ext)
            return a; // 12-byte pass-through has no 48-bit form
        cdb[0] = 0xa1;
        cdb[1] = uint8_t(protocol << 1);
        cdb[2] = flags;
        cdb[3] = uint8_t(t.features);
        cdb[4] = uint8_t(t.count);
        cdb[5] = uint8_t(t.lba);
        cdb[6] = uint8_t(t.lba >> 8);
        cdb[7] = uint8_t(t.lba >> 16);
        cdb[8] = t.device;
        cdb[9] = t.command;
        cdbLen = 12;
    }
    SgResult s = sgio(fd, cdb.data(), cdbLen, data, in ? sectors * 512 : 0, in ? Dir::In : Dir::None);
    a.err = s.err;
    returnedRegisters(s, a);
    if (!s.ok)
        return a;
    if (a.haveRegs && (a.status & 0x01)) // ERR: command aborted by the drive
        return a;
    a.ok = !wantRegisters || a.haveRegs;
    return a;
}

constexpr uint8_t SmartCmd = 0xb0;
constexpr uint64_t SmartLba = 0xc24f00; // lba mid 4Fh, lba high C2h

bool identifyAta(int fd, Sat sat, uint8_t *id)
{
    std::memset(id, 0, 512);
    AtaTaskfile t;
    t.command = 0xec;
    t.count = 1;
    if (!ata(fd, sat, t, id, 1, false).ok)
        return false;
    if (std::all_of(id, id + 512, [](uint8_t b) { return b == 0; }))
        return false;
    if (ataWord(id, 0) & 0x8000) // ATAPI or not an ATA device
        return false;
    if (id[510] == 0xa5 && !checksumOk(id))
        return false;
    return !ataString(id, 27, 20).empty();
}

bool smartRead(int fd, Sat sat, uint8_t feature, uint8_t *data, int sectors = 1, uint8_t log = 0)
{
    std::memset(data, 0, size_t(sectors) * 512);
    AtaTaskfile t;
    t.command = SmartCmd;
    t.features = feature;
    t.count = uint16_t(sectors);
    t.lba = SmartLba | log;
    return ata(fd, sat, t, data, sectors, false).ok;
}

int smartStatus(int fd, Sat sat)
{
    AtaTaskfile t;
    t.command = SmartCmd;
    t.features = 0xda; // RETURN STATUS
    t.lba = SmartLba;
    AtaResult r = ata(fd, sat, t, nullptr, 0, true);
    if (!r.haveRegs)
        return -1;
    uint32_t midHigh = uint32_t((r.lba >> 8) & 0xffff);
    if (midHigh == 0xc24f)
        return 1;
    if (midHigh == 0x2cf4) // threshold exceeded
        return 0;
    return -1;
}

bool readLogExt(int fd, uint8_t log, uint16_t page, uint8_t *data)
{
    std::memset(data, 0, 512);
    AtaTaskfile t;
    t.command = 0x2f;
    t.count = 1;
    t.lba = uint64_t(log) | uint64_t(page & 0xff) << 8 | uint64_t(page >> 8) << 32;
    return ata(fd, Sat::Sat16, t, data, 1, false).ok;
}

bool validStatisticsPage(const uint8_t *p, int number)
{
    return p[0] == 1 && p[1] == 0 && p[2] == number;
}

// ATA Device Statistics (log 04h): pages 1 (general), 5 (temperature), 7 (SSD).
void deviceStatistics(int fd, Sat sat, Device &d, int *percentageUsed)
{
    std::array<uint8_t, 512> page{};
    bool gpl = d.gplSupported && sat == Sat::Sat16;
    std::array<bool, 8> listed{};
    if (gpl && readLogExt(fd, 0x04, 0, page.data()) && validStatisticsPage(page.data(), 0))
    {
        int n = page[8];
        for (int i = 0; i < n && 9 + i < 512; ++i)
            if (page[9 + i] < listed.size())
                listed[page[9 + i]] = true;
        for (int number : {1, 5, 7})
            if (listed[number] && readLogExt(fd, 0x04, uint16_t(number), page.data()) &&
                validStatisticsPage(page.data(), number))
                decodeDeviceStatisticsPage(page.data(), d, percentageUsed);
        return;
    }
    // Without GPL: SMART READ LOG, sector N is page N.
    std::array<uint8_t, 512 * 8> all{};
    if (!smartRead(fd, sat, 0xd5, all.data(), 8, 0x04) || !validStatisticsPage(all.data(), 0))
        return;
    int n = all[8];
    for (int i = 0; i < n && 9 + i < 512; ++i)
        if (all[9 + i] < listed.size())
            listed[all[9 + i]] = true;
    for (int number : {1, 5, 7})
        if (listed[number] && validStatisticsPage(all.data() + 512 * number, number))
            decodeDeviceStatisticsPage(all.data() + 512 * number, d, percentageUsed);
}

bool probeAta(int fd, Device &d)
{
    std::array<uint8_t, 512> id{};
    Sat sat = Sat::Sat16;
    if (!identifyAta(fd, sat, id.data()))
    {
        sat = Sat::Sat12;
        if (!identifyAta(fd, sat, id.data()))
            return false;
    }
    decodeAtaIdentify(id.data(), d);
    if (d.rpm == 1)
        d.kind = Kind::Ssd;
    else if (d.rpm > 1)
        d.kind = Kind::Hdd;
    if (!d.smartSupported)
    {
        d.error = "smart_unsupported";
        return true;
    }
    if (!d.smartEnabled)
    {
        d.error = "smart_disabled";
        return true;
    }
    d.passed = smartStatus(fd, sat);
    if (d.passed >= 0)
        d.hasSmart = true;
    std::array<uint8_t, 512> data{}, thr{};
    bool haveData = smartRead(fd, sat, 0xd0, data.data());
    bool haveThr = haveData && smartRead(fd, sat, 0xd1, thr.data());
    if (haveData)
        decodeAtaSmart(data.data(), haveThr ? thr.data() : nullptr, d);
    int used = -1;
    deviceStatistics(fd, sat, d, &used);
    if (!d.hasSmart)
        d.error = "unsupported";
    evaluate(d, used);
    return true;
}

// ---------------------------------------------------------------- SCSI
bool inquiry(int fd, uint8_t *buf, int len, bool vpd = false, uint8_t page = 0)
{
    std::memset(buf, 0, size_t(len));
    uint8_t cdb[6] = {0x12, uint8_t(vpd ? 1 : 0), page, uint8_t(len >> 8), uint8_t(len), 0};
    return sgio(fd, cdb, 6, buf, len, Dir::In).ok;
}

int logSense(int fd, uint8_t page, uint8_t *buf, int len)
{
    std::memset(buf, 0, size_t(len));
    uint8_t cdb[10] = {0x4d, 0, uint8_t(0x40 | page), 0, 0, 0, 0, uint8_t(len >> 8), uint8_t(len), 0};
    if (!sgio(fd, cdb, 10, buf, len, Dir::In).ok || (buf[0] & 0x3f) != page)
        return 0;
    return std::min(len, 4 + int(buf[2] << 8 | buf[3]));
}

bool probeScsi(int fd, Device &d)
{
    std::array<uint8_t, 252> b{};
    if (!inquiry(fd, b.data(), 96))
        return false;
    d.protocol = Protocol::Scsi;
    decodeScsiInquiry(b.data(), 96, d);
    if (inquiry(fd, b.data(), 252, true, 0x80) && b[1] == 0x80)
    {
        std::string s;
        for (int i = 0; i < b[3] && 4 + i < int(b.size()); ++i)
            if (b[4 + i] >= 0x20 && b[4 + i] < 0x7f)
                s += char(b[4 + i]);
        while (!s.empty() && s.front() == ' ')
            s.erase(s.begin());
        while (!s.empty() && s.back() == ' ')
            s.pop_back();
        if (!s.empty())
            d.serial = s;
    }
    if (inquiry(fd, b.data(), 64, true, 0xb1) && b[1] == 0xb1)
    {
        unsigned rate = unsigned(b[4]) << 8 | b[5];
        if (rate == 1)
            d.rpm = 1, d.kind = Kind::Ssd;
        else if (rate >= 0x0401 && rate <= 0xfffe)
            d.rpm = int(rate), d.kind = Kind::Hdd;
    }
    std::array<uint8_t, 1024> page{};
    if (int n = logSense(fd, 0x0d, page.data(), int(page.size())))
        decodeScsiTemperaturePage(page.data(), n, d);
    int asc = 0, ascq = 0, used = -1;
    if (int n = logSense(fd, 0x2f, page.data(), int(page.size())))
        decodeScsiInformationalExceptions(page.data(), n, d, &asc, &ascq);
    if (int n = logSense(fd, 0x11, page.data(), int(page.size())))
        decodeScsiSolidStatePage(page.data(), n, &used);
    if (!d.hasSmart && used < 0 && d.temperature < 0)
        d.error = "unsupported";
    else
        d.hasSmart = true;
    evaluate(d, used);
    if (asc)
    {
        char a[16];
        std::snprintf(a, sizeof a, "%02x", asc);
        char q[16];
        std::snprintf(q, sizeof q, "%02x", ascq);
        d.problems.push_back({2, "scsi_failure_prediction", {a, q}});
        d.severity = 2;
    }
    return true;
}

// ---------------------------------------------------------------- NVMe
bool nvmeAdmin(int fd, uint8_t opcode, uint32_t nsid, uint32_t cdw10, uint8_t *buf, uint32_t len, int *err)
{
    std::memset(buf, 0, len);
    nvme_admin_cmd c{};
    c.opcode = opcode;
    c.nsid = nsid;
    c.addr = reinterpret_cast<uintptr_t>(buf);
    c.data_len = len;
    c.cdw10 = cdw10;
    c.timeout_ms = 5000;
    int r = ioctl(fd, NVME_IOCTL_ADMIN_CMD, &c);
    if (r < 0 && err)
        *err = errno;
    return r == 0;
}

void probeNvme(int fd, Device &d)
{
    d.protocol = Protocol::Nvme;
    d.kind = Kind::Nvme;
    d.transport = "NVMe";
    int err = 0;
    std::array<uint8_t, 4096> id{};
    if (nvmeAdmin(fd, 0x06, 0, 1, id.data(), uint32_t(id.size()), &err)) // Identify Controller
        decodeNvmeIdentifyController(id.data(), d);
    std::array<uint8_t, 512> log{};
    const uint32_t cdw10 = (uint32_t(512 / 4 - 1) << 16) | 0x02; // SMART / Health Information
    if (nvmeAdmin(fd, 0x02, 0xffffffffu, cdw10, log.data(), 512, &err) ||
        nvmeAdmin(fd, 0x02, 0, cdw10, log.data(), 512, &err))
        decodeNvmeHealth(log.data(), d);
    else
        d.error = (err == EACCES || err == EPERM) ? "permission" : "unsupported";
    evaluate(d);
}

std::string transportOf(const std::string &name)
{
    std::error_code ec;
    auto real = fs::canonical(fs::path("/sys/block") / name, ec).string();
    if (name.rfind("nvme", 0) == 0)
        return "NVMe";
    if (name.rfind("mmcblk", 0) == 0)
        return "MMC";
    if (real.find("/usb") != std::string::npos)
        return "USB";
    if (name.rfind("vd", 0) == 0) // virtio-blk has no pass-through; virtio-scsi is SCSI
        return "virtio";
    if (real.find("/ata") != std::string::npos)
        return "SATA";
    return "SCSI";
}
} // namespace

bool validDiskName(const std::string &name)
{
    if (name.empty() || name.size() > 31)
        return false;
    for (char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return false;
    std::error_code ec;
    fs::path sys = fs::path("/sys/class/block") / name;
    return fs::exists(sys, ec) && !fs::exists(sys / "partition", ec);
}

std::vector<std::string> listDisks()
{
    static const char *skip[] = {"loop", "ram", "zram", "dm-", "md", "sr", "fd", "nbd", "zd"};
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto &e : fs::directory_iterator("/sys/block", ec))
    {
        std::string n = e.path().filename().string();
        if (std::any_of(std::begin(skip), std::end(skip), [&](const char *p) { return n.rfind(p, 0) == 0; }))
            continue;
        if (n.find("boot") != std::string::npos || n.find("rpmb") != std::string::npos)
            continue;
        if (readFile(e.path() / "size") == "0") // empty card reader
            continue;
        out.push_back(n);
    }
    std::sort(out.begin(), out.end());
    return out;
}

Device probe(const std::string &name)
{
    Device d;
    d.name = name;
    if (!validDiskName(name))
    {
        d.error = "invalid";
        return d;
    }
    fs::path sys = fs::path("/sys/block") / name;
    d.capacity = std::stoull("0" + readFile(sys / "size")) * 512ull;
    d.model = readFile(sys / "device/model");
    if (d.model.empty())
        d.model = readFile(sys / "device/name"); // MMC
    d.transport = transportOf(name);
    std::string rotational = readFile(sys / "queue/rotational");

    if (d.transport == "MMC")
    {
        d.serial = readFile(sys / "device/serial");
        d.firmware = readFile(sys / "device/fwrev");
        d.kind = Kind::Ssd;
        d.rpm = 1;
        decodeMmcLife(readFile(sys / "device/life_time"), readFile(sys / "device/pre_eol_info"), d);
        if (!d.hasSmart)
            d.error = "unsupported";
        evaluate(d);
        return d;
    }
    if (d.transport == "virtio")
    {
        d.error = "unsupported";
        d.kind = rotational == "0" ? Kind::Ssd : Kind::Unknown;
        return d;
    }

    std::string dev = "/dev/" + name;
    Fd fd(::open(dev.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW));
    if (fd.get() < 0)
    {
        d.error = (errno == EACCES || errno == EPERM) ? "permission" : "open";
        return d;
    }
    struct stat st{};
    if (fstat(fd.get(), &st) != 0 || !S_ISBLK(st.st_mode))
    {
        d.error = "invalid";
        return d;
    }
    if (name.rfind("nvme", 0) == 0)
    {
        probeNvme(fd.get(), d);
        return d;
    }
    if (geteuid() != 0)
    {
        // SG_IO pass-through needs CAP_SYS_RAWIO; do not even try without it.
        d.error = "permission";
        return d;
    }
    // SATA reports rotation reliably in sysfs; USB bridges always say "rotational".
    // IDENTIFY word 217 (rotation rate), when present, takes precedence.
    if (d.transport == "SATA")
        d.kind = rotational == "0" ? Kind::Ssd : Kind::Hdd;
    if (probeAta(fd.get(), d))
        return d;
    if (probeScsi(fd.get(), d))
        return d;
    d.error = "unsupported";
    if (d.kind == Kind::Unknown)
        d.kind = rotational == "0" ? Kind::Ssd : rotational == "1" ? Kind::Hdd : Kind::Unknown;
    return d;
}
} // namespace luvarek::smart
