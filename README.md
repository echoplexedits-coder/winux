# WINUX 11

A genuine, independently developed x86_64 operating system that boots from a real
ISO on BIOS and UEFI machines. WINUX 11 recreates the Windows 11 experience with
original branding and its own boot process, kernel, drivers, filesystem, and
native desktop environment. No browser-in-fullscreen, no Electron, no simulated
hardware pretending to be real.

## Status (kept honest — updated every phase)

| Deliverable | Status |
|---|---|
| Bootable ISO at `dist/winux11.iso` | Built by CI on every push — see Actions artifacts |
| BIOS + UEFI boot | Phase 1 (Limine boot protocol, hybrid ISO) |
| Kernel (GDT, IDT, PMM, scheduler, syscalls) | Phase 1–4 |
| Persistent filesystem (FAT32/ISO9660, VFS) | Phase 3 |
| Native desktop environment | Phase 5–7 |
| Native applications (20 planned) | Phase 8 |
| Drivers + networking | Phase 9 |
| Installer | Phase 10 |
| Automated QEMU test suite | Phase 1 (grows each phase) |

Test claims in this repository are only ever backed by logs under
`docs/test-results/`. If a feature is not implemented, this file says so.

## Build (Linux host)

Requirements: `gcc` (x86_64-elf cross-compiler recommended; see
`docs/toolchain.md`), `nasm`, `make`, `xorriso`, `qemu-system-x86_64`, `ovmf`
(for UEFI tests), `git`.

```sh
./build/fetch-limine.sh   # downloads Limine binaries (v8.x binary branch)
make iso                  # produces dist/winux11.iso, dist/winux11-debug.iso,
                          # dist/checksums.txt
```

## Run

```sh
make run-bios   # QEMU, SeaBIOS
make run-uefi   # QEMU, OVMF
```

## Test

```sh
make test-bios  # headless QEMU boot test, checks kernel serial markers
make test-uefi  # headless QEMU boot test via OVMF
```

## Phase roadmap

Phases 1–14 are tracked in `docs/PHASES.md`. Development happens on
`phase-N` branches; `main` always contains only phases whose tests pass.

## USB installation

Handled by the installer (Phase 10). Interim instructions appear in
`docs/usb-install.md` once the ISO boots reliably on real hardware targets.
