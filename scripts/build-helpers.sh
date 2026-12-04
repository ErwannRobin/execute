#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../guest"
mkdir -p bin
# Run on arm64 Linux, or point CC at an arm64 Linux cross toolchain.
"${CC:-gcc}" -O2 -static composer.c -o bin/composer \
  -lXrandr -lXcomposite -lXfixes -lXrender -lXext -lX11 -lxcb -lXau -lXdmcp -lm -pthread
i686-w64-mingw32-gcc -O2 -s -municode -mwindows launcher.c \
  -o bin/preview-desktop.exe -lshell32 -lgdi32

fonts=https://raw.githubusercontent.com/notofonts/noto-cjk/523d033d6cb47f4a80c58a35753646f5c3608a78
cd bin
curl -fsSL --retry 3 "$fonts/Sans/OTF/Korean/NotoSansCJKkr-Regular.otf" -o NotoSansCJKkr-Regular.otf
curl -fsSL --retry 3 "$fonts/LICENSE" -o NotoSansCJK-LICENSE
sha256sum -c <<'SUMS'
6bcb2a0703aa137e874fc2dffa85f6c21ba9a67fa329e81b8c801663af7e992a  NotoSansCJKkr-Regular.otf
6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2  NotoSansCJK-LICENSE
SUMS

locale_root=$(mktemp -d)
trap 'rm -rf "$locale_root"' EXIT
mkdir -p "$locale_root/usr/lib/locale"
for locale in ko_KR ja_JP zh_CN zh_TW; do
  localedef --prefix="$locale_root" -i "$locale" -f UTF-8 "$locale.UTF-8"
done
cp "$locale_root/usr/lib/locale/locale-archive" locale-archive
