# Phase 3 review notes (Part 1 — VFS + RamFS)

Scope so far on `phase-3` (branched from `phase-2`):

## Delivered
- **VFS** (`kernel/vfs.c/.h`): mount table (8 slots), longest-prefix path
  resolution, backend ops table (open/read/write/create/delete/mkdir/stat).
  Backends register via `vfs_mount()`; path resolution is mount-relative.
- **RamFS** (`kernel/ramfs.c/.h`): full-op in-memory filesystem — hierarchical
  directories, file create/read/write/delete with growth-capable buffers,
  non-empty-directory delete refusal (Windows-style), stat with type/size/perms.
- **String helpers** (`kernel/string.c/.h`): freestanding memcpy/memmove/
  memset/strlen/strncmp/strncpy/strchr — replaces implicit libgcc/gcc builtins
  so linking is deterministic with any toolchain.
- **System tree**: /Windows /Windows/System32 /Windows/Fonts /System /Users
  /Users/Default /Program Files /ProgramData /Recovery /Temp created at boot,
  seeded with winver.txt and license.txt (original branding notice).
- **FS self-test at boot**: system dirs must stat as directories; a probe file
  must round-trip write/read/compare/delete and vanish from stat. Panics
  before the boot marker on any failure — CI green means it really passed.

## Known limitations (documented)
- fd table deferred to Phase 4 (open() returns existence check only).
- Permissions stored but not enforced (Phase 4 user model enforces).
- mtime not stamped yet (timer wiring to fs is a Phase 4 cleanup).
- FAT32 + ATA/AHCI block layer + persistence: next Phase 3 commits.

## Not yet run
No compile/QEMU in this environment; first real evidence comes from CI.
