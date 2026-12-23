#!/bin/bash
source "$(dirname "$0")/connect.sh"
login
dest="Screen-$(date +%s)"
remote 'cat /var/lib/audiometer/screen.bmp' > "$temp/screen.bmp"
sips -s format png "$temp/screen.bmp" --out "$dest.png"
rm "$temp/screen.bmp"
