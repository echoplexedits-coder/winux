# Phase 1 review notes

Reviewer checklist for merging `phase-1` into `main`:

## Code integrity
- entry.s: GDT load before segment reload; stack aligned; kmain receives
  requests block pointer.
- pmm.c: bitmap sized from memory map; bitmap's own pages marked used;
  double-free and out-of-range frees panic (correct for kernel debugging).
- idt.c + exceptions.s: all 32 exception vectors stubbed; breakpoint (3) is
  non-fatal; every other exception panics with vector/err/rip.
- console.c: supports 24/32bpp RGB memory model (QEMU/OVMF both satisfy);
  unsupported modes fall back to serial-only, non-fatal.
- kprintf.c: variadic formatting verified against -Wformat at compile.

## Known limitations (documented, not hidden)
- Single-core only; no SMP, no locks (PMM is not yet thread-safe).
- No virtual memory manager yet — kernel runs in the map created by Limine.
  Heap (kmalloc) arrives in Phase 2.
- panicf prints the reason verbatim (no % expansion) until Phase 2.
- Test harness relies on timeout-kill of the hlt loop; QEMU -no-reboot
  guards against triple-fault reboot loops.

## Test expectations
- `make test` passes only when both BIOS and UEFI QEMU runs show
  [WINUX-BOOT-COMPLETE] in serial logs under docs/test-results/.
- CI artifacts: both ISOs + checksums + raw boot logs.
