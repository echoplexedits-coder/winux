#!/usr/bin/env bash
# WINUX 11 — automated QEMU boot test (BIOS or UEFI).
#
# Boots dist/winux11.iso headless with -serial stdio, waits for the kernel's
# [WINUX-BOOT-COMPLETE] marker (or [WINUX-PANIC] failure marker), and exits 0
# only if the marker appeared within the timeout. Results are appended to
# docs/test-results/<timestamp>-<mode>.log — a test result file is written
# ONLY from an actual run; no synthetic logs, ever.
#
# Usage: tests/qemu-boot-test.sh bios|uefi [iso]
set -euo pipefail

MODE="${1:?usage: qemu-boot-test.sh bios|uefi}"
ISO="${2:-dist/winux11.iso}"
TIMEOUT="${WINUX_BOOT_TIMEOUT:-90}"
LOGDIR="docs/test-results"
mkdir -p "$LOGDIR"
STAMP="$(date -u +%Y%m%d-%H%M%S)"
LOG="$LOGDIR/$STAMP-$MODE.log"

QEMU_ARGS=(-m 512M -cdrom "$ISO" -serial stdio -display none -no-reboot)

case "$MODE" in
    bios) : ;;
    uefi)
        OVMF_CODE="${OVMF_CODE:-/usr/share/ovmf/OVMF_CODE.fd}"
        [ -f "$OVMF_CODE" ] || { echo "OVMF not found at $OVMF_CODE" >&2; exit 2; }
        QEMU_ARGS+=(-bios "$OVMF_CODE")
        ;;
    *) echo "mode must be bios or uefi" >&2; exit 2 ;;
esac

echo "[$MODE] booting $ISO (timeout ${TIMEOUT}s)..." | tee "$LOG"

timeout "$TIMEOUT" qemu-system-x86_64 "${QEMU_ARGS[@]}" 2>&1 | tee -a "$LOG"

# A successful boot prints [WINUX-BOOT-COMPLETE] and then idles (hlt loop),
# so QEMU keeps running until timeout kills it. Marker presence decides pass.
if grep -q '\[WINUX-BOOT-COMPLETE\]' "$LOG"; then
    echo "PASS [$MODE] marker found" | tee -a "$LOG"
    exit 0
elif grep -q '\[WINUX-PANIC\]' "$LOG"; then
    echo "FAIL [$MODE] kernel panic during boot" | tee -a "$LOG"
    exit 1
else
    echo "FAIL [$MODE] no completion marker within ${TIMEOUT}s" | tee -a "$LOG"
    exit 1
fi
