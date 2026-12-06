#!/usr/bin/env bash
# WINUX 11 — automated QEMU boot test (BIOS or UEFI), Phase 3.
#
# Boots dist/winux11.iso headless, attaches dist/testdisk.img as the IDE
# primary master so the FAT32 self-test exercises a real volume, and
# requires:
#   [WINUX-BOOT-OK]       — subsystems initialised (incl. pci/ata/fat32)
#   [WINUX-BOOT-COMPLETE] — self-tests passed, kernel idle
# The filesystem self-tests (RamFS + FAT32 when disk present) run before
# the markers print, so PASS is real evidence. [WINUX-PANIC] fails loudly.
# Logs go to docs/test-results/<timestamp>-<mode>.log from the actual run.
#
# Usage: tests/qemu-boot-test.sh bios|uefi [iso]
set -euo pipefail

MODE="${1:?usage: qemu-boot-test.sh bios|uefi}"
ISO="${2:-dist/winux11.iso}"
DISK="${WINUX_TESTDISK:-dist/testdisk.img}"
TIMEOUT="${WINUX_BOOT_TIMEOUT:-90}"
LOGDIR="docs/test-results"
mkdir -p "$LOGDIR"
STAMP="$(date -u +%Y%m%d-%H%M%S)"
LOG="$LOGDIR/$STAMP-$MODE.log"

QEMU_ARGS=(-m 512M -cdrom "$ISO" -serial stdio -display none -no-reboot)

if [ -f "$DISK" ]; then
    QEMU_ARGS+=(-drive "file=$DISK,format=raw,if=ide")
else
    echo "note: no test disk at $DISK — FAT32 self-test will report 'skipped'" | tee "$LOG"
fi

case "$MODE" in
    bios) : ;;
    uefi)
        OVMF_CODE="${OVMF_CODE:-/usr/share/ovmf/OVMF_CODE.fd}"
        [ -f "$OVMF_CODE" ] || { echo "OVMF not found at $OVMF_CODE" >&2; exit 2; }
        QEMU_ARGS+=(-bios "$OVMF_CODE")
        ;;
    *) echo "mode must be bios or uefi" >&2; exit 2 ;;
esac

echo "[$MODE] booting $ISO (timeout ${TIMEOUT}s)..." | tee -a "$LOG"

timeout "$TIMEOUT" qemu-system-x86_64 "${QEMU_ARGS[@]}" 2>&1 | tee -a "$LOG"

if grep -q '\[WINUX-PANIC\]' "$LOG"; then
    echo "FAIL [$MODE] kernel panic during boot" | tee -a "$LOG"
    exit 1
elif grep -q '\[WINUX-BOOT-COMPLETE\]' "$LOG" \
  && grep -q '\[WINUX-BOOT-OK\]' "$LOG"; then
    echo "PASS [$MODE] markers found; self-tests passed" | tee -a "$LOG"
    exit 0
else
    echo "FAIL [$MODE] no completion markers within ${TIMEOUT}s" | tee -a "$LOG"
    exit 1
fi
