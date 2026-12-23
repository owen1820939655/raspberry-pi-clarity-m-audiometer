#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
compile() {
 swiftc -O -swift-version 5 -target arm64-apple-macos14.2 -module-cache-path "$PWD/build/cache" -import-objc-header Serial.h DSP.swift Stream.swift Service.swift "$@"
}
if [[ ${1:-} == test ]]; then
  compile Test.swift -o build/test
  exec python3 test.py
fi
app="build/Audiometer.app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
compile Menu.swift -o "$app/Contents/MacOS/Audiometer"
cp Info.plist "$app/Contents/"
swift -module-cache-path "$PWD/build/cache" Icon.swift
codesign --force --sign - --identifier com.owen.audiometer.sender "$app"
codesign --verify --deep --strict --verbose=2 "$app"
