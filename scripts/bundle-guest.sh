#!/usr/bin/env bash
set -euo pipefail
if [[ -n "${VITE_RUNTIME_BASE_URL:-}" ]]; then exit 0; fi
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp guest/bin/{composer,preview-desktop.exe,NotoSansCJKkr-Regular.otf,NotoSansCJK-LICENSE,locale-archive} guest/{alpha-xorg.conf,desktop.sh} "$tmp/"
(cd "$tmp" && printf '%s\n' desktop.sh composer preview-desktop.exe alpha-xorg.conf NotoSansCJKkr-Regular.otf NotoSansCJK-LICENSE locale-archive | cpio -o -H newc) > "$tmp/desktop.cpio"
(gzip -dc guest/bin/base.cpio.gz; cat "$tmp/desktop.cpio") | gzip -1 > "$tmp/initrd.gz"
mkdir -p public/runtime
node vendor/unkernel/kernel/tools/bundle.mjs guest/bin/kernel.wasm "$tmp/initrd.gz" \
  -o public/runtime/kernel.wasm --datadisk guest/bin/blank.kwsparse.gz --cmdline 'console=hvc0 rdinit=/init kwfb.alpha=1'
