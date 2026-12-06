# WINUX 11 — Phase Roadmap

Status legend: `[ ]` not started · `[~]` in progress · `[x]` complete (tests pass)

## Phase 1 — Bootable kernel `[~]`
- [x] Repository, README, roadmap
- [ ] Limine boot protocol integration (BIOS + UEFI, framebuffer request)
- [ ] `kernel/arch/x86_64/entry.s` — boot entry, stack setup, handoff to C
- [ ] GDT, IDT, early exception handlers with panic output
- [ ] Physical memory manager (bitmap, from Limine memory map)
- [ ] Framebuffer console driver (8x16 bitmap font, serial logging)
- [ ] Kernel logging (`kprintf` to framebuffer + serial)
- [ ] Command-line parsing from bootloader config
- [ ] `build/fetch-limine.sh`, Makefile, xorriso ISO pipeline
- [ ] `dist/winux11.iso` + debug ISO + SHA256 checksums
- [ ] Headless QEMU BIOS/UEFI tests asserting serial markers
- [ ] GitHub Actions CI: build ISO, run both boot tests, upload artifacts

## Phase 2 — Memory, interrupts, time
- Virtual memory manager, kernel heap (kmalloc/kfree), paging tables
- PIT/APIC timer, HPET where available
- Exception hardening, stack traces on panic

## Phase 3 — Filesystem and storage
- VFS abstraction; FAT32 read/write; ISO9660 read for live medium
- PCI enumeration; AHCI driver (QEMU-first); block cache
- Windows-inspired root layout: /Windows /System /Users /Program Files /ProgramData /Recovery /Temp
- Persistence to a writable disk image / installed partition

## Phase 4 — User-mode processes
- Higher-half kernel, user segments, ELF loader, syscall interface (syscall/sysret)
- Process/thread management, round-robin scheduler, basic IPC, userland shell

## Phase 5 — Graphics subsystem
- Double-buffered framebuffer renderer, font renderer, damage tracking

## Phase 6 — Window manager and compositor
- Windows, z-order, decorations, resize/move, compositor, mouse cursor, Alt+Tab, workspaces, snap layouts

## Phase 7 — Desktop shell
- Taskbar, Start menu, desktop icons, notification centre, quick settings, lock/login, power menu, Fluent-inspired theme (dark/light, rounded, translucency, wallpapers)

## Phase 8 — Native applications
- App framework + registry; the 20 applications from the charter, each functional within documented limits

## Phase 9 — Drivers and networking
- Keyboard/mouse (PS/2 + USB where feasible), audio, NVMe/ATA where feasible
- Ethernet + DHCP + DNS + TCP/IP, HTTP client, network manager app

## Phase 10 — Installer
- Boot-menu → welcome → language → destination (with explicit confirm before any disk write) → user setup → progress → first boot
- Safe virtual-disk workflow for testing

## Phase 11 — BIOS/UEFI compatibility hardening
## Phase 12 — Performance optimization
## Phase 13 — Comprehensive automated testing
## Phase 14 — Final release (checksums, release docs, USB instructions)

## Rules
- Never claim a test passed without a real log in `docs/test-results/`.
- Never overwrite a disk without explicit confirmation.
- Prefer a small working feature over a large fake one; document limitations.
