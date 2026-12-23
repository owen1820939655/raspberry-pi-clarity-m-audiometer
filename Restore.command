#!/bin/bash
source "$(dirname "$0")/connect.sh"
login
ssh "${sshargs[@]}" -t "$host" 'set -e; cd ~/audiometer-v61; p=$(cat last-backup.txt); [[ "$p" =~ ^/var/backups/audiometer\.[a-zA-Z0-9]+$ ]]; sudo -v; sudo install -m755 "$p/audiometer-display" /usr/local/bin/audiometer-display.restore; sudo mv /usr/local/bin/audiometer-display.restore /usr/local/bin/audiometer-display; sudo install -m644 "$p/audiometer-display.service" /etc/systemd/system/; sudo systemctl daemon-reload; sudo systemctl restart audiometer-display'
