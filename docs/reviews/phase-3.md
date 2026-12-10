# Phase 3 review notes

Scope delivered on `phase-3` (branched from `phase-2`):

## Delivered
- **VFS** (`kernel/vfs.c/.h`): mount table (8 slots), longest-prefix path
  resolution, backend ops table. Backends: RamFS (always), FAT32 (if disk).
- **RamFS** (`kernel/ramfs.c/.h`): full-op in-memory filesystem hosting the
  boot/live tree.
- **String helpers** (`kernel/string.c/.h`): freestanding libc subset so the
  link is deterministic with any toolchain.
- **PCI discovery** (`kernel/pci.c/.h`): full bus scan, device registry,
  class-code identification (IDE/AHCI/NVMe/network/display/USB), per-device
  logging at boot.
- **ATA/IDE driver** (`kernel/ata.c/.h`): PIO mode, 28-bit LBA, primary
  master + slave probe, sector read/write with robust status polling.
  Reliability-first: no DMA/IRQ dependence in Phase 3.
- **FAT32** (`kernel/fat32.c/.h`): real on-disk FAT32 — BPB validation,
  FAT chain walking, cluster allocation with zeroing, file create/read/
  write/delete in the root directory, EOC chain handling, 8.3 names.
  Mounted at /System/Volumes/Disk0 when a valid volume exists.
- **System tree**: /Windows (+System32, Fonts) /System /Users /Program
  Files /ProgramData /Recovery /Temp created at boot, seeded with
  winver.txt and license.txt.
- **Self-tests**: fs self-test (dir stat + file round-trip + delete), FAT32
  persistent round-trip when a disk is attached (skips loudly, not silently,
  when no disk).
- **Test disk** (`build/make-testdisk.sh`): 64 MiB FAT32 image; boot tests
  attach it via -drive if=ide so the storage path is actually exercised.
- **Makefile/CI**: new sources, testdisk target, dosfstools in CI.

## Known limitations (documented)
- FAT32: 8.3 names only (no LFN), root-dir entries only (subdirectory file
  ops land with installer phase), single-sector FAT caching, MBR partition
  table not parsed (whole-disk volume at LBA 0).
- ATA: PIO + 28-bit LBA (128 GiB cap). DMA and 48-bit LBA are Phase 12.
- PCI: BARs not decoded (drivers use legacy ports first); MMIO BAR mapping
  joins with AHCI/NVMe.
- fd table still deferred to Phase 4; open() is existence-only.
- AHCI and NVMe: not yet implemented; QEMU default IDE is the supported
  storage path. AHCI is next (Phase 3.1) for -machine q35 setups.

## Not yet run
No compile/QEMU in this environment; the first real evidence comes from
the CI run (workflow at docs/ci/workflow.yml — move to
.github/workflows/ci.yml to activate). Any Actions failure logs get fixed
before merge, per the no-fake-tests rule.
