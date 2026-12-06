# Phase 2 review notes

Scope delivered on `phase-2` (branched from `phase-1`):

## New subsystems
- **VMM** (`kernel/vmm.c/.h`): own kernel PML4, 2MiB-huge-page HHDM rebuild
  (first 4 GiB), 4KiB map/unmap for scratch regions, TLB flush on map.
  CR3 loaded with the physical address of our own tables — the bootloader's
  tables are no longer a dependency.
- **Heap** (`kernel/kmalloc.c/.h`): free-list allocator over a dedicated
  64 MiB kernel heap window, 16-byte aligned, forward-coalescing, grows by
  mapping PMM pages. Double-free panics.
- **Timer** (`kernel/timer.c/.h`): PIT at 1000 Hz, monotonic ms counter,
  hlt-based sleep.
- **IRQ layer** (`kernel/irq.c/.h`, `irq_stubs.s`): PIC remap to vectors
  32–47, IRQ0 (PIT) + IRQ1 (keyboard) unmasked, scancode ring buffer for
  the future console/terminal.
- `idt_install_irq()` added to the IDT so IRQ registration is additive.

## Boot self-tests (run before the pass markers print)
- `selftest_vmm`: map a fresh page, write/read magic, verify `vmm_is_mapped`.
- `selftest_kmalloc`: alloc/memset/free round-trips incl. a 64 KiB block
  that forces heap growth, x8 iterations.
- `selftest_timer`: prove the PIT advances ≥25 ms while hlt-ing (dead IRQ
  path would show ~0 ms and panic).
A green `[WINUX-BOOT-COMPLETE]` therefore *proves* all three ran — per the
project rule, the test harness checks both markers plus absence of PANIC.

## Known limitations (documented)
- HHDM rebuild covers the first 4 GiB of physical memory; >4 GiB machines
  get extended mapping in Phase 4.
- Heap has no backward coalescing and no per-CPU caches; fragmentation is
  bounded by 16-byte rounding. Fine for Phases 2–4.
- PIC-only interrupts (no IOAPIC yet); keyboard layout decoding comes with
  the Phase 5 input stack. COM1 stays polling (no IRQ4).
- PMM still single-processor-unsafe; locks arrive with the scheduler.
- `panicf` still prints verbatim (formatting debt from Phase 1) — scheduled
  for Phase 3 cleanup since FAT32 error paths will want formatted panics.

## Build
- Makefile updated with the five new sources + new stub file.
- Boot test now requires `[WINUX-BOOT-OK]` **and** `[WINUX-BOOT-COMPLETE]`.
- Not yet compiled or QEMU-run in this environment: first real run is CI
  (see `docs/ci/workflow.yml`). Any failure logs from Actions get fixed
  before merge, per the no-fake-tests rule.
