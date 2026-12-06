#!/usr/bin/env bash
# WINUX 11 — ISO build pipeline (Phase 4).
# Produces dist/winux11.iso, dist/winux11-debug.iso, dist/checksums.txt.
# Hybrid ISO: BIOS (El Torito) + UEFI (ESP via Limine).
# Since Phase 4 the ISO carries /boot/hello (the ring-3 test user program)
# registered as a Limine module.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LIMINE="$ROOT/thirdparty/limine"
ISO_ROOT="$ROOT/build/iso_root"
DIST="$ROOT/dist"

[ -f "$LIMINE/limine-boot-deploy" ] || [ -f "$LIMINE/limine" ] || {
    echo "error: run ./build/fetch-limine.sh first" >&2
    exit 1
}
[ -f "$DIST/winux" ] || {
    echo "error: kernel binary missing — run 'make kernel' first" >&2
    exit 1
}

rm -rf "$ISO_ROOT"
mkdir -p "$ISO_ROOT/boot" "$ISO_ROOT/efi/boot" "$DIST"

cp "$DIST/winux" "$ISO_ROOT/boot/winux"
cp "$ROOT/build/limine.conf" "$ISO_ROOT/boot/limine.conf"

if [ -f "$DIST/user/hello" ]; then
    cp "$DIST/user/hello" "$ISO_ROOT/boot/hello"
else
    echo "note: dist/user/hello missing — ISO will boot without the ring-3 test module" >&2
fi

build_iso () {
    local out="$1"
    xorriso -as mkisofs \
        -b "$LIMINE/limine-bios.sys" \
        -c "boot/limine-boot-catalog" \
        -no-emul-boot -boot-load-size 4 -boot-info-table \
        --efi-boot "$LIMINE/limine-uefi-cd.bin" \
        -efi-boot-part --efi-boot-directory efi/ \
        -o "$out" \
        "$ISO_ROOT" 2>&1 | tail -n 5
    if [ -f "$LIMINE/limine-boot-deploy" ]; then
        "$LIMINE/limine-boot-deploy" "$out" \
            bios-dir="$LIMINE" uefi-dir="$LIMINE"
    else
        "$LIMINE/limine" bios-install "$out"
    fi
}

build_iso "$DIST/winux11.iso"

# Debug variant with verbose cmdline.
sed 's/winux.phase=4/winux.phase=4 winux.debug=1 winux.loglevel=debug/' \
    "$ROOT/build/limine.conf" > "$ISO_ROOT/boot/limine.conf"
build_iso "$DIST/winux11-debug.iso"

cd "$DIST"
sha256sum winux11.iso winux11-debug.iso > checksums.txt
echo "---- dist/ ----"
ls -la "$DIST"
echo "---- checksums ----"
cat checksums.txt
