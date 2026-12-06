# WINUX 11 — Building from source

## Toolchain

The kernel is freestanding C built with an x86_64 cross-compiler.

- Recommended: `x86_64-elf-gcc` (see `docs/toolchain.md` for build instructions).
- Fallback: host `gcc` with `-ffreestanding -mcmodel=kernel` (set `CROSS=` in
  the Makefile environment). CI currently uses the fallback.

Other tools: `nasm`, `make`, `xorriso`, `qemu-system-x86_64`, `ovmf` (UEFI
test), `mtools`, `git`, `curl`.

## Steps

```sh
git clone https://github.com/echoplexedits-coder/winux
cd winux
./build/fetch-limine.sh    # pins Limine v8.7-1.binary into thirdparty/
make kernel                # dist/winux (x86_64 ELF, higher-half)
make iso                   # dist/winux11.iso, dist/winux11-debug.iso,
                           # dist/checksums.txt
```

`make iso` fails loudly if the kernel is missing — it never produces a stub
ISO without a kernel.

## Running

```sh
make run-bios              # SeaBIOS + serial to stdout
make run-uefi              # OVMF + serial to stdout (OVMF_CODE= override)
```

## Testing

```sh
make test                  # BIOS + UEFI headless boot tests
```

Each test boots the real ISO in headless QEMU and waits for the kernel's
`[WINUX-BOOT-COMPLETE]` serial marker. A run only counts as passing if that
marker appears in the log written to `docs/test-results/`. Panics produce
`[WINUX-PANIC]` and a test failure. Logs are committed after review.

## Debugging

- `dist/winux11-debug.iso` boots with `winux.debug=1 winux.loglevel=debug`.
- QEMU with `-d int -no-reboot` shows raw exceptions.
- Serial COM1 is the primary test channel.
