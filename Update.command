#!/bin/bash
source "$(dirname "$0")/connect.sh"
(cd pi && shasum -a 256 -c SHA256SUMS)
login
measure backup
COPYFILE_DISABLE=1 tar -C pi --no-xattrs -czf - meter.cpp touch.hpp kms.hpp panel.hpp build.sh install.sh status.sh audiometer-display.service tone.bin SHA256SUMS | remote 'set -e; mkdir -p ~/audiometer-v61; tar xzf - -C ~/audiometer-v61'
ssh "${sshargs[@]}" -t "$host" 'bash ~/audiometer-v61/install.sh'
measure live
