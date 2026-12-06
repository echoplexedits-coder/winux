#!/usr/bin/env bash
# WINUX 11 — ISO build pipeline.
# Produces dist/winux11.iso, dist/winux11-debug.iso (verbose cmdline),
# and dist/checksums.txt (SHA256). Hybrid ISO: BIOS (El Torito) + UEFI (ESP).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LIMINE="$ROOT/thirdparty/limine"
ISO_ROOT="$ROOT/build/iso_root"
DIST="$ROOT/dist"

[ -f "$LIMINE/limine-boot-deploy" ] || [ -f "$LIMINE/limine" ] || {
    echo "error: run ./build/fetch-limine.sh first" >&2
    exit 1
}
[ -f "$ROOT/dist/winux" ] || {
    echo "error: kernel binary missing — run 'make kernel' first" >&2
    exit 1
}

rm -rf "$ISO_ROOT"
mkdir -p "$ISO_ROOT/boot" "$ISO_ROOT/efi/boot" "$ISO_ROOT/images" "$DIST"

cp "$ROOT/dist/winux" "$ISO_ROOT/boot/winux"
cp "$ROOT/build/limine.conf" "$ISO_ROOT/boot/limine.conf"

# xorriso: El Torito BIOS boot + UEFI via Limine's prebuilt efi image.
xorriso -as mkisofs \
    -b "$LIMINE/limine-bios.sys" \
    -c "boot/limine-boot-catalog" \
    -no-emul-boot -boot-load-size 4 -boot-info-table \
    --efi-boot "$LIMINE/limine-uefi-cd.bin" \
    -efi-boot-part --efi-boot-directory efi/ \
    -o "$DIST/winux11.iso" \
    "$ISO_ROOT" 2>&1 | tail -n 5

# Install Limine into the ISO (patches BIOS stage + UEFI image).
if [ -f "$LIMINE/limine-boot-deploy" ]; then
    "$LIMINE/limine-boot-deploy" "$DIST/winux11.iso" \
        bios-dir="$LIMINE" uefi-dir="$LIMINE"
else
    "$LIMINE/limine" bios-install "$DIST/winux11.iso"
fi

# Debug variant: same ISO, verbose cmdline in its own config.
sed 's/winux.phase=1/winux.phase=1 winux.debug=1 winux.loglevel=debug/' \
    "$ROOT/build/limine.conf" > "$ISO_ROOT/boot/limine.conf"
cp "$ROOT/dist/winux" "$ISO_ROOT/boot/winux"
xorriso -as mkisofs \
    -b "$LIMINE/limine-bios.sys" \
    -c "boot/limine-boot-catalog" \
    -no-emul-boot -boot-load-size 4 -boot-info-table \
    --efi-boot "$LIMINE/limine-uefi-cd.bin" \
    -efi-boot-part --efi-boot-directory efi/ \
    -o "$DIST/winux11-debug.iso" \
    "$ISO_ROOT" 2>&1 | tail -n 5
if [ -f "$LIMINE/limine-boot-deploy" ]; then
    "$LIMINE/limine-boot-deploy" "$DIST/winux11-debug.iso" \
        bios-dir="$LIMINE" uefi-dir="$LIMINE"
else
    "$LIMINE/limine" bios-install "$DIST/winux11-debug.iso"
fi

cd "$DIST"
sha256sum winux11.iso winux11-debug.iso > checksums.txt
echo "---- dist/ ----"
ls -la "$DIST"
echo "---- checksums ----"
cat checksums.txt
