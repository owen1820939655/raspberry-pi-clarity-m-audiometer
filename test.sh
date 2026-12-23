#!/bin/bash
set -e
cd "$(dirname "$0")/pi"
if [[ $(uname) == Darwin ]]; then
export METER_FONT="${METER_FONT:-$(find "$HOME/Library/Python" -name DejaVuSans.ttf -print -quit 2>/dev/null)}"
if [[ ! -r "$METER_FONT" ]]; then export METER_FONT="/System/Library/Fonts/Supplemental/Arial.ttf"; fi
else
  export METER_FONT="${METER_FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
fi
sh build.sh
METER_CHECK=1 ./meter tone.bin
for i in 0 1 2 3 4 5 6;do ./meter tone.bin "$i"; if command -v sips >/dev/null; then sips -s format png frame.bmp --out "ui$i.png" >/dev/null; fi;done
for i in 0 1 2;do BENCH=500 VERIFY=1 ./meter tone.bin "$i";done
TEN=1 BENCH=500 VERIFY=1 ./meter tone.bin 1
WIDE=1 BENCH=500 VERIFY=1 ./meter tone.bin 0
STRESS=1 ./meter tone.bin
for t in EMPTY MAX FULL LIB;do env "$t=1" ./meter tone.bin;done
