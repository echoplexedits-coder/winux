# Toolchain notes

## Cross-compiler (recommended)

Build `x86_64-elf-gcc` per the OSDev guide:

```sh
export PREFIX="$HOME/opt/cross"
export TARGET=x86_64-elf
export PATH="$PREFIX/bin:$PATH"
# binutils
../binutils/configure --target=$TARGET --prefix="$PREFIX" --with-sysroot \
    --disable-nls --disable-werror
make && make install
# gcc
../gcc/configure --target=$TARGET --prefix="$PREFIX" \
    --disable-nls --enable-languages=c,c++ --without-headers
make all-gcc all-target-libgcc && make install-gcc install-target-libgcc
```

Then: `make CROSS=x86_64-elf- iso`

## Host-gcc fallback

The Makefile compiles with `-ffreestanding -fno-pic -fno-pie -mno-red-zone
-mcmodel=kernel -mno-sse`, which is safe on a 64-bit host gcc. Limitations:
linking can pull host libgcc symbols in edge cases; a proper cross-compiler
removes that risk. CI upgrades to the cross-compiler in an early hardening pass.

## Pinned versions (CI)

- Limine: v8.7-1.binary (pinned in `build/fetch-limine.sh`)
- QEMU: distro version (7.x/8.x acceptable)
- OVMF: distro package (used only in the UEFI test)
