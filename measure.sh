#!/bin/bash
export LC_ALL=C
echo "=== BOOT ==="
LC_ALL=C systemd-analyze time
systemd-analyze critical-chain audiometer-display.service --no-pager | head -18
systemd-analyze blame --no-pager |head -18
systemctl show audiometer-display -p NRestarts -p ActiveEnterTimestampMonotonic
echo '=== SCREEN ==='
LC_ALL=C journalctl -b -u audiometer-display.service -o short-monotonic --no-pager | grep -E 'FIRST_FRAME|DISPLAY |DRAW |UART ready|Meter:|DRM |TOUCH |Started ' | awk 'NR<=24{print} {a[NR%6]=$0} END{for(i=NR-5;i<=NR;i++)if(i>24)print a[i%6]}'
echo '=== CHECKS ==='
command -v vcgencmd >/dev/null && vcgencmd get_throttled
pkg-config --modversion libdrm || :
if command -v cloud-init >/dev/null;then cloud-init status;fi
ls /dev/dri
cat /sys/class/drm/card*-HDMI-*/modes |head -5
