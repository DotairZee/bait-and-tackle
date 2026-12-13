#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Makes one universal Bait & Tackle for macOS, for Apple Silicon and Intel,
# from the two packed by scripts/package_release.py on each kind of Mac and
# unpacked:
#
#   packaging/macos/make-universal.sh <arm64 folder> <x86_64 folder> <output folder>
#
# Each folder holds "Bait & Tackle.app" with the notices beside it. The
# output is the arm64 folder with each program and library in the bundle
# joined with its x86_64 twin by lipo. Both bundles must hold the same
# libraries and the same resources. LSMinimumSystemVersion is the newer of
# the two. The bundle is signed ad hoc again, each library first, and checked
# (check-app.sh).
set -euo pipefail

if [ $# -ne 3 ]; then
    echo "usage: $0 <arm64 folder> <x86_64 folder> <output folder>" >&2
    exit 2
fi
arm=$1
intel=$2
out=$3
here=$(cd "$(dirname "$0")" && pwd)
name="Bait & Tackle.app"

# The libraries in each bundle, one name a line.
libraries() {
    if [ -d "$1/$name/Contents/Frameworks" ]; then
        (cd "$1/$name/Contents/Frameworks" && ls)
    fi
}
if [ "$(libraries "$arm")" != "$(libraries "$intel")" ]; then
    echo "The two bundles hold different libraries:" >&2
    diff <(libraries "$arm") <(libraries "$intel") >&2 || true
    exit 1
fi
diff -r --exclude=_CodeSignature --exclude=MacOS --exclude=Frameworks --exclude=Info.plist \
    "$arm/$name" "$intel/$name"

rm -rf "$out"
ditto "$arm" "$out"
app="$out/$name"
rm -rf "$app/Contents/_CodeSignature"

join() {
    lipo -create "$arm/$name/$1" "$intel/$name/$1" -output "$app/$1"
}
join Contents/MacOS/bait-and-tackle
while IFS= read -r library; do
    join "Contents/Frameworks/$library"
done < <(libraries "$arm")

info="$app/Contents/Info.plist"
read_minimum() {
    /usr/libexec/PlistBuddy -c "Print :LSMinimumSystemVersion" "$1/$name/Contents/Info.plist"
}
minimum=$(printf '%s\n%s\n' "$(read_minimum "$arm")" "$(read_minimum "$intel")" | sort -V | tail -1)
/usr/libexec/PlistBuddy -c "Set :LSMinimumSystemVersion $minimum" "$info"

if [ -d "$app/Contents/Frameworks" ]; then
    for library in "$app"/Contents/Frameworks/*; do
        codesign --force --sign - "$library"
    done
fi
codesign --force --deep --sign - "$app"

"$here/check-app.sh" "$app" arm64 x86_64
echo "Made $out"
