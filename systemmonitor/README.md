# Luvarek System Monitor

The GTK3 Essora Monitor (Essora Storage Monitor 1.1.9) brought to Qt6 with the same
layout and its own code: tabs **Disk**, **Memory** and **Processes** (with the CPU
temperature), plus **Network**. The panel's tray icon shows the same rich tooltip as
Essora Storage Monitor.

## Pieces

| File | What |
|---|---|
| `smart/` | **luvarek-smart**, Luvarek's own disk health library. No Qt, no smartmontools, no hdsentinel, no drive database. |
| `diskprobe.cpp` | `luvarek-disk-probe`: reads every physical disk with luvarek-smart and prints JSON. The only program that runs as root for disks. |
| `helper.cpp` | `luvarek-monitor-helper kill TERM\|KILL PID`: ends a process of another user (PID > 1 only). |
| `monitormodel.*` | Shared with the panel: disks, JSON cache, free space per mount, CPU temperature (sysfs), tray tooltip. |
| `widgets.*` | Cards, 270° gauges, history graphs, CPU/temperature dials, per-core bars, tab header — the Cairo drawing of the GTK version ported to QPainter. |
| `disktab.cpp`, `memtab.cpp`, `proctab.cpp`, `nettab.cpp` | The tabs. |
| `elevate.*` | pkexec → gksu → `sudo -n` (or `$LUVAREK_ELEVATE` / `$ESSORA_ELEVATE`). |

## Root

As soon as the window opens, it asks for authorization (the Luvarek polkit agent through
pkexec; Essora's gksu or `sudo -n` as fallbacks) and reads every disk as root, so the
window is complete from the start. "Read SMART" reads again. The policy
`org.essora.luvarek.system-monitor.policy` keeps the authorization for a few minutes
(`auth_admin_keep`). The GUI itself never runs as root.

The result is saved in `~/.cache/luvarek/disk-health.json`; the panel tooltip and the
Memory tab (swap wear) read it. The panel never asks for privileges.

The tray tooltip (0.1.4-18) shows without root: CPU, RAM, CPU temperature (sysfs hwmon)
and the free space of every writable mounted drive. Disk health is added only for disks
the monitor has already read as root.

## luvarek-smart

Fixed, read-only commands only (nothing is written, enabled, tested or reset):

* **ATA/SATA** through SCSI/ATA Translation (16-byte, 12-byte fallback), as libata, AHCI
  and most USB bridges expose it: IDENTIFY DEVICE, SMART RETURN STATUS, READ DATA,
  READ THRESHOLDS, and the standard **Device Statistics** log (READ LOG EXT or SMART
  READ LOG): exact power-on hours, bytes written/read, temperature and the
  vendor-independent *Percentage Used Endurance Indicator* of SATA SSDs.
* **NVMe**: Identify Controller and the SMART/Health log.
* **SCSI/SAS**: INQUIRY, VPD 80h/B1h, LOG SENSE temperature, informational exceptions and
  solid-state media pages.
* **eMMC**: `life_time` and `pre_eol_info` from sysfs.

Remaining life (wear): NVMe *percentage used*, ATA Device Statistics, then the common
vendor attributes of SATA SSDs (231, 169, 233, 177, 202, 173, 248 — only on solid-state
drives, because hard disks reuse some of these ids).

### Health (like HD Sentinel, without HD Sentinel)

HD Sentinel's formula is not public, so this is our own, documented in `smart/health.cpp`:

* start at 100 %, or at the remaining life of an SSD/NVMe/eMMC;
* penalty points: reallocated sectors 1, pending and offline uncorrectable 3, reported
  uncorrectable 2, reallocation events 0.5, spin retries 0.2, NVMe media errors 2;
  health × e^(−points/80) (8 bad sectors ≈ 90 %, 8 reallocated + 2 pending ≈ 84 %);
* caps: SMART FAILED, a pre-failure attribute at its threshold, an NVMe critical warning
  (except temperature) or a SCSI failure prediction → 10 %; an old-age attribute at its
  threshold → 25 %; an attribute that failed in the past → 70 %.

Values are similar in spirit to HD Sentinel's, not identical. Interface CRC errors (cable)
and temperature are reported as problems but do not lower the health.

**Estimated remaining lifetime**: power-on time left at the current wear rate
(power-on hours × remaining % / used %). It counts days of use, not calendar days, and is
coarse while the wear is only a few percent. Hard disks have no wear indicator.

## Validation

* `ctest -R smart-decode-smoke`: decoding and evaluation on synthetic sectors laid out as
  the ATA/ACS, NVMe and SPC specifications describe them.
* Real kernel paths checked in QEMU (Linux 6.8): IDE/libata and AHCI disks (SAT),
  an NVMe controller and a virtio-scsi disk. ATA attributes, values, thresholds, raw
  values and flags matched `smartctl -x -j` 7.5 on the same disks; NVMe fields too.
* Not yet tested on real Essora hardware: physical SATA SSD/HDD, NVMe, USB bridges
  (JMicron/ASMedia/Realtek), SAS and eMMC.

Not implemented: self-tests, error/self-test logs, RAID controllers (MegaRAID, 3ware,
Areca), USB bridges that need vendor pass-through (some old JMicron/Prolific), SCT
temperature history.
