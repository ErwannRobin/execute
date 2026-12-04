#!/bin/sh
set -eu
mkdir -p /r
mount --bind /data/execute /r
mount --bind /dev /r/dev
mount -t proc proc /r/proc
mount -t sysfs sysfs /r/sys
mount -t tmpfs tmpfs /r/tmp
chmod 1777 /r/tmp
case "${3:-ko_KR}" in
 ko_KR|ja_JP|zh_CN|zh_TW) locale=${3:-ko_KR} ;;
 *) echo "Unsupported Wine locale: $3" >&2; exit 1 ;;
esac
archive=/r/usr/lib/locale/locale-archive
mkdir -p /r/usr/lib/locale
touch "$archive"
mount --bind /locale-archive "$archive"
export HOME=/root PATH=/usr/sbin:/usr/bin:/sbin:/bin DISPLAY=:0 LANG="$locale.UTF-8" LC_ALL="$locale.UTF-8"
export WINEPREFIX=/root/.wine WINEDLLOVERRIDES='mscoree,mshtml,winemenubuilder.exe='
cp /preview-desktop.exe /r/preview-desktop.exe
cp /alpha-xorg.conf /r/etc/X11/xorg.conf
cp /composer /r/tmp/composer
chroot /r /usr/lib/xorg/Xorg :0 -noreset -ac -nolisten tcp -logfile /tmp/X.log > /r/tmp/xorg.log 2>&1 &
xp=$!
trap 'result=$?; if [ "$result" -ne 0 ]; then tail -45 /r/tmp/X.log /r/tmp/wine.log 2>/dev/null || true; fi' EXIT
for i in $(seq 1 100); do
 [ -S /r/tmp/.X11-unix/X0 ] && chroot /r /usr/bin/xdotool getdisplaygeometry >/dev/null 2>&1 && break
 kill -0 "$xp" 2>/dev/null || { cat /r/tmp/xorg.log /r/tmp/X.log; exit 1; }
 sleep .3
done
# Load the evdev keycodes into the running X server before Wine reads them.
# Its fallback keymap treats evdev's Left arrow (X keycode 113) as Alt_R.
chroot /r /usr/bin/setxkbmap -rules evdev -model pc105 -layout us -print > /r/tmp/evdev-keymap.xkb
chroot /r /usr/bin/xkbcomp -w 0 /tmp/evdev-keymap.xkb :0
drive="/r$WINEPREFIX/drive_c"
mkdir -p "$drive/windows/Fonts"
font=NotoSansCJKkr-Regular.otf
if [ ! -s "$drive/windows/Fonts/$font" ]; then
 cp "/$font" "$drive/windows/Fonts/$font.tmp"
 mv "$drive/windows/Fonts/$font.tmp" "$drive/windows/Fonts/$font"
fi
rm -f "$drive/preview-selected" "$drive/preview-clear" "$drive/preview-selected.tmp"
: > "$drive/preview-index.txt"
: > /r/tmp/preview-deletions
echo "$1 $2" > /r/tmp/preview-size
chroot /r /tmp/composer --resize "$1" "$2"
echo EXECUTE_WINE_STARTING
chroot /r /wine/bin/wine explorer "/desktop=ExecuteDesktop,${1}x${2}" /preview-desktop.exe >/r/tmp/wine.log 2>&1 &
wp=$!
desktop=
for i in $(seq 1 600); do
 if [ -z "$desktop" ]; then
  desktop=$(chroot /r /usr/bin/xdotool search --onlyvisible --name ExecuteDesktop 2>/dev/null | head -1)
  if [ -n "$desktop" ]; then
   echo EXECUTE_DESKTOP_VISIBLE
  fi
 fi
 if [ -n "$desktop" ] && chroot /r /usr/bin/xdotool search --onlyvisible --name '^Preview Desktop Icons$' >/dev/null 2>&1; then
  echo "$desktop" > /r/tmp/preview-desktop-id
  chroot /r /usr/bin/xdotool windowfocus "$desktop"
  chroot /r /tmp/composer "$desktop" &
  compositor=$!
  trap 'kill "$compositor" 2>/dev/null || true' EXIT
  echo EXECUTE_DESKTOP_READY
  wait "$wp"
  exit
 fi
 kill -0 "$wp" 2>/dev/null || break
 sleep .5
done
cat /r/tmp/wine.log /r/tmp/X.log
exit 1
