#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Checks a packed "Bait & Tackle.app" before it is handed out:
#
#   packaging/macos/check-app.sh <Bait & Tackle.app> <architecture>...
#
# Every program and library in it holds exactly the architectures named
# (arm64, x86_64), links nothing outside the bundle and macOS, and states in
# LSMinimumSystemVersion a macOS no older than the newest any of them was
# built for. The signature is sound, and the program prints its version on
# each named architecture this Mac can run (an Apple Silicon Mac runs
# x86_64 through Rosetta when it is installed). It prints that version.
set -euo pipefail

if [ $# -lt 2 ]; then
    echo "usage: $0 <app> <architecture>..." >&2
    exit 2
fi
app=$1
shift
wanted=$(printf '%s\n' "$@" | sort | paste -sd' ' -)
program="$app/Contents/MacOS/bait-and-tackle"

binaries=("$program")
if [ -d "$app/Contents/Frameworks" ]; then
    for library in "$app"/Contents/Frameworks/*; do
        binaries+=("$library")
    done
fi

failed=0
newest=0
for binary in "${binaries[@]}"; do
    archs=$(lipo -archs "$binary" | tr ' ' '\n' | sort | paste -sd' ' -)
    if [ "$archs" != "$wanted" ]; then
        echo "$binary holds $archs, not $wanted" >&2
        failed=1
    fi
    # Only macOS's own libraries, by path, and the bundle's, by @rpath. The
    # libraries are otool's indented lines: a universal file has a heading
    # line for each architecture, which names the file, spaces and all.
    outside=$(otool -L "$binary" | awk '/^\t/ {print $1}' |
        grep -vE '^(/usr/lib/|/System/|@rpath/|@executable_path/|@loader_path/)' || true)
    if [ -n "$outside" ]; then
        echo "$binary links a library outside the bundle and macOS: $outside" >&2
        failed=1
    fi
    minimum=$(otool -arch all -l "$binary" | awk '$1 == "minos" {print $2}' | sort -V | tail -1)
    if [ -z "$minimum" ]; then
        echo "$binary names no minimum macOS (LC_BUILD_VERSION)" >&2
        exit 1
    fi
    echo "$(basename "$binary"): $archs, built for macOS $minimum or newer"
    newest=$(printf '%s\n%s\n' "$newest" "$minimum" | sort -V | tail -1)
done

stated=$(/usr/libexec/PlistBuddy -c "Print :LSMinimumSystemVersion" "$app/Contents/Info.plist")
echo "LSMinimumSystemVersion: $stated; the newest macOS a part was built for: $newest"
if [ "$(printf '%s\n%s\n' "$stated" "$newest" | sort -V | tail -1)" != "$stated" ]; then
    echo "The bundle says it runs on macOS $stated, but a part of it needs $newest" >&2
    failed=1
fi

codesign --verify --deep --strict --verbose=2 "$app"

for arch in "$@"; do
    if arch "-$arch" /usr/bin/true 2> /dev/null; then
        printf '%s: ' "$arch"
        arch "-$arch" "$program" --version
    else
        echo "$arch: this Mac cannot run it, so its --version is not tried"
    fi
done

exit "$failed"
