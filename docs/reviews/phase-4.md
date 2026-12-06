# Phase 4 review notes

Scope delivered on `phase-4` (branched from `phase-3`):

## Delivered
- **Tasking** (`kernel/task.c/.h`, `switch.s`): kernel tasks with private
  16 KiB heap stacks; cooperative round-robin scheduler driven by the PIT
  tick (10 ms timeslice); ret-based stack switching (correct in both
  directions); zombie reaping via `proc_reap`. A multitasking self-test
  interleaves two tasks and panics if either starves.
- **Syscalls** (`kernel/syscall.c/.h`, `syscall_entry.s`): full
  syscall/sysret boundary — LSTAR/STAR/FMASK MSRs configured, symmetric
  register frame with a dedicated return-value stash slot. Calls: write,
  read, yield, exit, getpid, uptime_ms.
- **ELF loader** (`kernel/elf.c/.h`): static ELF64 validation, per-process
  PML4 (kernel upper half shared), PT_LOAD mapping with USER flags, bss
  zeroing, user stack, ring-3 entry via `enter_user.s` iretq frame.
- **Userland** (`userland/`): freestanding syscall ABI header; `hello`
  ring-3 program that write(1)→getpid→exit(42); packaged on the ISO as a
  Limine module and loaded at boot.
- **Boot flow**: scheduler + syscall init before user launch; after the
  user program exits, the kernel reaps it and prints its exit code.

## Known limitations (documented)
- No FPU/SSE context switching — userland builds with -mno-sse/-mno-sse2
  (enforced in userland/Makefile) until Phase 12.
- enter_user switches CR3 to the user PML4 with interrupts off and uses
  iretq; returning from the user program relies on exit→task_exit_current
  parking on the (user CR3) kernel path — the CR3 restore on resume is
  handled by keeping kernel stacks mapped in every address space (upper
  half share). Single ring-3 program at a time in Phase 4.
- User programs cannot be launched interactively yet (Phase 8 app registry).
- `elf.c` requires the module request response; without a module it skips
  the ring-3 test loudly, not silently.
- fd table for VFS still pending (Phase 8/9 when apps need file APIs).

## Honest status
This phase's code is committed but has NOT been compiled or booted here —
no toolchain/QEMU in this environment. First real evidence is the CI run.
Two specific risk areas flagged for the first CI build: (1) the syscall
frame symmetry in syscall_entry.s, (2) CR3 handling around enter_user.
Both were audited on paper; real logs decide.
