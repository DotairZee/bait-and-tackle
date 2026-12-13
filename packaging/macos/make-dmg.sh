#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Makes Bait & Tackle's disk image: the app beside a link to Applications,
# into which the player drags it, and a Licences folder with the notices and
# the third-party licences. From a folder scripts/package_release.py or
# make-universal.sh made:
#
#   packaging/macos/make-dmg.sh <folder> <output .dmg>
#
# The app is signed ad hoc only, without an Apple Developer ID, so macOS
# refuses it the first time until the player allows it in System Settings,
# Privacy & Security, "Open Anyway".
set -euo pipefail

if [ $# -ne 2 ]; then
    echo "usage: $0 <folder> <output .dmg>" >&2
    exit 2
fi
package=$1
dmg=$2
name="Bait & Tackle.app"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
stage="$work/Bait & Tackle"
mkdir -p "$stage/Licences"
ditto "$package/$name" "$stage/$name"
ln -s /Applications "$stage/Applications"
for notice in LICENSE NOTICE.md TRADEMARK.md third-party; do
    ditto "$package/$notice" "$stage/Licences/$notice"
done

# hdiutil now and then finds the image's device busy on a fresh runner, and
# succeeds when tried again.
rm -f "$dmg"
for attempt in 1 2 3; do
    if hdiutil create -volname "Bait & Tackle" -srcfolder "$stage" -fs HFS+ -format UDZO -ov "$dmg"; then
        echo "Made $dmg"
        exit 0
    fi
    echo "hdiutil failed (attempt $attempt)" >&2
    sleep 10
done
exit 1
