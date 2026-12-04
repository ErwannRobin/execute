#!/usr/bin/env bash
# Use unkernel's Linux build prerequisites (see vendor/unkernel/setup.sh --check).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p guest/bin
project=$PWD
cd vendor/unkernel
export KW_SMP=0
kernel/build.sh kernel
linux=vendor/src/linux-wasm-kernel
patchfile="$project/guest/kernel-framebuffer-order.patch"
if ! git -C "$linux" apply --reverse --check "$patchfile" 2>/dev/null; then
  git -C "$linux" apply "$patchfile"
  kernel/build.sh kernel
fi
KW_RELEASE=1 guest/build.sh base
cp vendor/build/kernel/vmlinux32.wasm "$project/guest/bin/kernel.wasm"
gzip -nc vendor/build/initramfs/base.cpio > "$project/guest/bin/base.cpio.gz"
kernel/build.sh datadisk
cp vendor/build/disk/kwdata.kwsparse.gz "$project/guest/bin/blank.kwsparse.gz"
