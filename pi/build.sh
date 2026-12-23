#!/bin/sh
set -eu
cd "$(dirname "$0")"
deps="sdl2 freetype2"
flags=""
if [ "$(uname)" = Linux ] && pkg-config --exists libdrm; then
  deps="$deps libdrm"
  flags="-DUSE_DRM"
fi
c++ -D_FILE_OFFSET_BITS=64 -std=c++17 -O3 -Wall $flags $(pkg-config --cflags $deps) meter.cpp -o meter $(pkg-config --libs $deps)
