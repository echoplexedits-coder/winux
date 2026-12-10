#!/usr/bin/env bash
# WINUX 11 — create the FAT32 test disk for storage/persistence tests.
# Produces dist/testdisk.img (64 MiB, one FAT32 volume, label WINUXTST).
# The BIOS/UEFI boot tests attach it so the FAT32 self-test exercises real
# write->reboot->read persistence instead of skipping.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST="$ROOT/dist"
IMG="$DIST/testdisk.img"
SIZE_MB=64

mkdir -p "$DIST"

# Sparse-ish: allocate with truncate (not dd) for speed.
truncate -s "${SIZE_MB}M" "$IMG"

# Build a FAT32 filesystem without partitions (whole-disk FAT32 at LBA 0).
if command -v mkfs.fat >/dev/null; then
    mkfs.fat -F 32 -n WINUXTST "$IMG"
elif command -v mkfs.vfat >/dev/null; then
    mkfs.vfat -F 32 -n WINUXTST "$IMG"
else
    echo "error: mkfs.fat/mkfs.vfat not installed (dosfstools package)" >&2
    exit 1
fi

echo "test disk ready: $IMG ($SIZE_MB MiB, FAT32)"
