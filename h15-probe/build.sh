#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
P="$(mktemp -d)"
trap 'rm -rf "$P"' EXIT
D="$P/var/jb/Library/MobileSubstrate/DynamicLibraries"
B="$P/var/jb/usr/local/bin"
mkdir -p "$D" "$B" "$P/DEBIAN"
SDK="$(xcrun --sdk iphoneos --show-sdk-path)"
xcrun --sdk iphoneos clang -arch arm64 -isysroot "$SDK" -miphoneos-version-min=15.0 -O2 -Wall -Wextra -DPROBE -dynamiclib probe.c -framework AudioToolbox -framework CoreFoundation -o "$D/H15ProbeV2.dylib"
xcrun --sdk iphoneos clang -arch arm64 -isysroot "$SDK" -miphoneos-version-min=15.0 -O2 -Wall -Wextra probe.c -o "$B/h15probe"
codesign -f -s - "$D/H15ProbeV2.dylib"
codesign -f -s - "$B/h15probe"
cat > "$D/H15ProbeV2.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>Filter</key><dict><key>Executables</key><array><string>mediaserverd</string></array></dict></dict></plist>
PLIST
cat > "$P/DEBIAN/control" <<'CONTROL'
Package: com.h15.uplinkprobe
Name: H15 Uplink Probe (experimental)
Version: 0.2.0
Architecture: iphoneos-arm64
Description: Opt-in synthetic tone test; no network or recording.
Maintainer: H15 experimental build
Section: Tweaks
Depends: firmware (>= 15.0), firmware (<< 16.0)
CONTROL
chmod 755 "$B/h15probe" "$D/H15ProbeV2.dylib"
dpkg-deb --root-owner-group -Zgzip --build "$P" out/H15-UplinkProbe_0.2.0_iphoneos-arm64.deb
