#!/usr/bin/env bash
# Run as root on Debian/Ubuntu Linux. The image contains no user applications.
set -euo pipefail
project=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-"$project/public/runtime/wine.ext4"}
mkdir -p "$(dirname "$out")"
tmp=$(mktemp -d)
image=$(mktemp "$(dirname "$out")/wine.ext4.XXXXXX")
trap 'rm -rf "$tmp"; rm -f "$image"' EXIT
root=$tmp/root
mkdir -p "$root"/{dev,proc,sys,root,tmp,run,etc,usr/bin,usr/sbin,usr/lib,usr/lib64} "$tmp/lists/partial" "$tmp/archives/partial" "$tmp/empty"
for name in bin sbin lib lib64; do ln -s "usr/$name" "$root/$name"; done
key=/usr/share/keyrings/debian-archive-keyring.gpg
test -r "$key"
echo "deb [arch=amd64 signed-by=$key] https://deb.debian.org/debian trixie main" > "$tmp/sources.list"
touch "$tmp/status"
apt=(apt-get -o APT::Architecture=amd64 -o APT::Architectures=amd64
  -o Dir::Etc::sourcelist="$tmp/sources.list" -o Dir::Etc::sourceparts="$tmp/empty"
  -o Dir::State::lists="$tmp/lists" -o Dir::State::status="$tmp/status"
  -o Dir::Cache::archives="$tmp/archives" -o APT::Sandbox::User=root -o Acquire::Languages=none)
"${apt[@]}" update
"${apt[@]}" -y --download-only --no-install-recommends install \
  base-files base-passwd bash coreutils libc-bin libasound2t64 libgnutls30t64 \
  libxcomposite1 libxcursor1 libxi6 libxinerama1 libxrandr2 libxrender1 libxxf86vm1 \
  libgl1 libgl1-mesa-dri libvulkan1 libfreetype6 fontconfig fonts-liberation \
  xserver-xorg-core xserver-xorg-video-dummy xserver-xorg-input-evdev x11-xkb-utils \
  x11-utils xdotool xfonts-base xkb-data
for deb in "$tmp"/archives/*.deb; do dpkg-deb -x "$deb" "$root"; done
ln -sf bash "$root/usr/bin/sh"
cp "$root"/usr/share/base-passwd/passwd.master "$root/etc/passwd"
cp "$root"/usr/share/base-passwd/group.master "$root/etc/group"
echo '127.0.0.1 localhost execute' > "$root/etc/hosts"
chmod 1777 "$root/tmp"
mkdir -p "$root/usr/lib/locale" "$root/etc/X11/xorg.conf.d"
cp "$project"/vendor/unkernel/guest/base/rootfs/etc/X11/xorg.conf.d/*.conf "$root/etc/X11/xorg.conf.d/"
archive=${WINE_ARCHIVE:-"$tmp/wine.tar.xz"}
if [[ ! -f "$archive" ]]; then
  curl -fL --retry 3 https://github.com/Kron4ek/Wine-Builds/releases/download/11.23/wine-11.23-amd64-wow64.tar.xz -o "$archive"
fi
echo "9f5cda8a0f5f8ca0e08337fd133952ae49f0eddf9f63a6879ccec47cdfcc294d  $archive" | sha256sum -c -
mkdir "$root/wine"
tar -xJf "$archive" --strip-components=1 -C "$root/wine"
ldconfig -r "$root"
truncate -s 4G "$image"
mkfs.ext4 -q -F -m 0 -L execute -d "$root" "$image"
chmod 644 "$image"
mv -f "$image" "$out"
