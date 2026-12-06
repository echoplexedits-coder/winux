#!/usr/bin/env bash
# WINUX 11 — fetch Limine binaries (v8.x binary branch).
# Downloads into thirdparty/limine and pins the version used by CI so builds
# are reproducible. Run once per clean checkout: ./build/fetch-limine.sh
set -euo pipefail

LIMINE_VERSION="v8.7-1.binary"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST="$ROOT/thirdparty/limine"

if [ -f "$DEST/limine-boot-deploy" ] || [ -f "$DEST/limine" ]; then
    echo "limine already present at $DEST"
    exit 0
fi

mkdir -p "$DEST"
cd "$DEST"
echo "Fetching Limine $LIMINE_VERSION ..."
curl -fsSL -o limine.tar.gz \
    "https://github.com/limine-bootloader/limine.git/archive/refs/tags/${LIMINE_VERSION}.tar.gz"
tar -xzf limine.tar.gz --strip-components=1
rm limine.tar.gz

# Binary branch ships prebuilt; if source-only, build host utilities.
if [ -f "$DEST/limine-boot-deploy" ]; then
    echo "prebuilt utilities found"
else
    echo "building limine-boot-deploy from source..."
    make -C "$DEST" -j"$(nproc)" limine-boot-deploy >/dev/null
fi

echo "Limine ready."
