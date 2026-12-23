#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
account=$(id -un)
[[ $EUID != 0 && $account =~ ^[a-z_][a-z0-9_-]*$ ]] || { echo "Use a normal Pi account with sudo"; exit 1; }
[[ -r /proc/device-tree/model ]] && grep -aq 'Raspberry Pi' /proc/device-tree/model || { echo "Expected a Raspberry Pi"; exit 1; }
[[ -c /dev/serial0 ]] || { echo "Missing /dev/serial0"; exit 1; }
sha256sum --check SHA256SUMS
sudo -v
bash status.sh | tee "boot-before-$(date +%s).txt"
if ! command -v pkg-config >/dev/null || ! command -v g++ >/dev/null || ! pkg-config --exists sdl2 freetype2 libdrm || ! test -r /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf; then
    sudo apt-get update
    sudo apt-get install -y --no-install-recommends g++ pkg-config libdrm-dev libsdl2-dev libfreetype-dev fonts-dejavu-extra fonts-dejavu-core libgl1-mesa-dri libegl1 libgles2
fi
echo "Compiling on Pi. The running version stays active until compilation succeeds."
pkg-config --exists libdrm || exit 1
sh build.sh
SDL_VIDEODRIVER=dummy METER_CHECK=1 ./meter tone.bin
unit=audiometer-display.service
bin=/usr/local/bin/audiometer-display
cfg=/etc/systemd/system/$unit
rendered=$(mktemp)
trap 'rm -f "$rendered"' EXIT
sed "s/^User=@METER_USER@$/User=$account/" "$unit" > "$rendered"
grep -Fxq "User=$account" "$rendered"
backup=""
if [[ -e "$bin" || -e "$cfg" ]]; then
    [[ -f "$bin" && -f "$cfg" ]] || { echo "Incomplete previous installation. Check the service and executable."; exit 1; }
    backup=$(sudo mktemp -d /var/backups/audiometer.XXXXXXXX)
    sudo cp -p "$bin" "$cfg" "$backup/"
    echo "$backup" > last-backup.txt
    echo "Previous version: $backup"
else
    echo "First install"
    rm -f last-backup.txt
fi
restore(){
    trap - ERR HUP INT TERM
    if [[ -n $backup ]]; then
        echo "Restoring previous display"
        sudo cp -p "$backup/audiometer-display" "$bin.rollback"
        sudo mv "$bin.rollback" "$bin"
        sudo cp -p "$backup/$unit" "$cfg"
        sudo systemctl daemon-reload
        sudo systemctl reset-failed "$unit" || true
        sudo systemctl restart "$unit"
    else
        echo "Removing failed first installation"
        sudo systemctl disable --now "$unit" || true
        sudo rm -f "$bin" "$cfg" "$bin.new"
        sudo systemctl daemon-reload
    fi
    exit 1
}
trap restore ERR HUP INT TERM
sudo install -m 755 meter "$bin.new"
sudo mv "$bin.new" "$bin"
sudo install -m 644 "$rendered" "$cfg"
sudo systemctl daemon-reload
sudo systemctl restart "$unit"
ok=0
for i in {1..25}; do
    sleep 1
    pid=$(systemctl show -p MainPID --value "$unit")
    if [[ "$pid" != 0 && $(cat /run/audiometer/ready 2>/dev/null || true) == "$pid" ]]; then
      sleep 2
      if [[ $(systemctl show -p MainPID --value "$unit") == "$pid" ]];then ok=1; break; fi
    fi
done
if [[ "$ok" != 1 ]]; then
    sudo journalctl -u "$unit" -n 20 --no-pager || true
    restore
fi
sudo systemctl enable "$unit"

echo "Display v6.1 started, PID $pid"
echo "Benchmarking live playback for 12 seconds..."
sleep 12
if ! systemctl is-active --quiet "$unit" || [[ $(systemctl show -p MainPID --value "$unit") != "$pid" ]]; then
    restore
fi
trap - ERR HUP INT TERM
bash status.sh
echo "Display v6.1 installed. Backup: ${backup:-none (first install)}"
