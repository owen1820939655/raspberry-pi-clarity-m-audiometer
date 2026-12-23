#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
host=${PI_HOST:?Set PI_HOST to the SSH destination, e.g. pi@audiometer.local}
[[ "$host" =~ ^[a-zA-Z0-9_][a-zA-Z0-9_.-]*@[a-zA-Z0-9][a-zA-Z0-9.-]*$ ]] || { echo "Expected user@hostname"; exit 2; }
temp=$(mktemp -d /tmp/pimeter.XXXXXXXX)
sshargs=(-4 -S "$temp/socket" -o ConnectTimeout=10)
finish(){
    ssh "${sshargs[@]}" -O exit "$host" 2>/dev/null || true
    rm -f "$temp/screen.bmp"
    rmdir "$temp" 2>/dev/null || true
}
trap finish EXIT
login(){ ssh "${sshargs[@]}" -M -fN "$host"; remote 'test -c /dev/serial0 && test -d /run/systemd/system'; }
remote(){ ssh "${sshargs[@]}" "$host" "$@"; }
measure(){
    local name=$1
    remote 'bash -s' <measure.sh | tee "$name-$(date +%s).txt"
}
