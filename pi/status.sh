#!/bin/bash
echo "=== Boot and display ==="
systemd-analyze time || true
systemd-analyze critical-chain audiometer-display.service --no-pager | head -16 || true
sudo journalctl -b -u audiometer-display.service --no-pager -o short-monotonic | grep -E 'FIRST_FRAME|DISPLAY|UART ready|TOUCH|TAP |DRAW |Meter:' | tail -20
for p in /sys/class/drm/*HDMI*/status; do
  [ -f "$p" ] && echo "$p: $(cat "$p") $(head -4 "${p%/*}/modes" | xargs)"
done
echo '=== USB / touch ==='
command -v lsusb >/dev/null && lsusb || true
for node in /dev/input/event*; do
  [ -c "$node" ] || continue
  if udevadm info -q property -n "$node" | grep -q '^ID_INPUT_TOUCHSCREEN=1'; then
    echo "$node: $(cat "/sys/class/input/${node##*/}/device/name")"
  fi
done
command -v vcgencmd >/dev/null && vcgencmd get_throttled || true
exit 0
