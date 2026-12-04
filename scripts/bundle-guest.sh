#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp guest/bin/{composer,preview-desktop.exe,NotoSansCJKkr-Regular.otf,NotoSansCJK-LICENSE,locale-archive} guest/{alpha-xorg.conf,desktop.sh} "$tmp/"
(cd "$tmp" && printf '%s\n' desktop.sh composer preview-desktop.exe alpha-xorg.conf NotoSansCJKkr-Regular.otf NotoSansCJK-LICENSE locale-archive | cpio -o -H newc) > "$tmp/desktop.cpio"
(gzip -dc guest/bin/base.cpio.gz; cat "$tmp/desktop.cpio") | gzip -1 > "$tmp/initrd.gz"
mkdir -p public/runtime
node vendor/unkernel/kernel/tools/bundle.mjs guest/bin/kernel.wasm "$tmp/initrd.gz" \
  -o public/runtime/kernel.wasm --cmdline 'console=hvc0 rdinit=/init kwfb.alpha=1'
