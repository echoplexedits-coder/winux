; WINUX 11 — Limine boot protocol magic values (used by entry.s and kmain.c)
; These must match the Limine boot protocol specification exactly.

%define LIMINE_COMMON_MAGIC_0 0xc7b1d30e
%define LIMINE_COMMON_MAGIC_1 0x809dc966

%define LIMINE_BASE_MAGIC_0 0xf95660b3
%define LIMINE_BASE_MAGIC_1 0x6fe1a1c7

%define LIMINE_FRAMEBUFFER_REQUEST_MAGIC 0x9d582b5c
%define LIMINE_MEMMAP_REQUEST_MAGIC      0x67cf3d9d
%define LIMINE_EXECUTABLE_CMDLINE_REQUEST_MAGIC 0x51968709
%define LIMINE_5LEVEL_PAGING_MAGIC       0x94469551
%define LIMINE_HHDM_REQUEST_MAGIC        0x48dcf1cb
