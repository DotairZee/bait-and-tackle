#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Makes Bait & Tackle's AppImage, one file a player makes executable and
# starts, from a Linux archive scripts/package_release.py packed and that was
# unpacked:
#
#   packaging/linux/make-appimage.sh <unpacked archive folder> <x86_64|i686> <output .AppImage>
#
# The AppDir keeps the archive's folder whole in usr/lib/bait-and-tackle, so
# the app finds its fonts/ and pages/ beside its executable, and the notices
# and third-party licences travel with it. appimagetool and the AppImage
# runtime are pinned releases, downloaded and checked against their SHA-256
# unless APPIMAGETOOL and RUNTIME_FILE name copies already here. The runtime
# is the static one, so a player needs no libfuse2.
set -euo pipefail

if [ $# -ne 3 ]; then
    echo "usage: $0 <unpacked archive folder> <x86_64|i686> <output .AppImage>" >&2
    exit 2
fi
package=$(cd "$1" && pwd)
arch=$2
out=$3
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
id=io.github.dotairzee.bait-and-tackle

# appimagetool 1.9.1 and the type2 runtime of 2025-11-08, from the AppImage
# project's releases, with the SHA-256 GitHub lists for each.
tool_url=https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
tool_sha256=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
runtime_url=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-$arch
case $arch in
    x86_64) runtime_sha256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d ;;
    i686) runtime_sha256=e72ea0b140a0a16e680713238a6f30aad278b62c4ca17919c554864124515498 ;;
    *) echo "no AppImage runtime for $arch" >&2; exit 2 ;;
esac

if [ ! -x "$package/bait-and-tackle" ] || [ ! -d "$package/fonts" ] || [ ! -d "$package/pages" ]; then
    echo "$package has no bait-and-tackle with fonts/ and pages/ beside it" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

fetch() {
    curl -fsSL --retry 5 -o "$1" "$2"
    echo "$3  $1" | sha256sum -c - >&2
}

appdir="$work/BaitAndTackle.AppDir"
mkdir -p "$appdir/usr/lib" "$appdir/usr/share/applications" "$appdir/usr/share/icons/hicolor/256x256/apps"
cp -a "$package" "$appdir/usr/lib/bait-and-tackle"

cat > "$appdir/AppRun" <<'APPRUN'
#!/bin/sh
here="$(dirname "$(readlink -f "$0")")"
exec "$here/usr/lib/bait-and-tackle/bait-and-tackle" "$@"
APPRUN
chmod +x "$appdir/AppRun"

cp "$here/$id.desktop" "$appdir/$id.desktop"
cp "$here/$id.desktop" "$appdir/usr/share/applications/$id.desktop"
cp "$repo/branding/bait-and-tackle/icon-256.png" "$appdir/$id.png"
cp "$repo/branding/bait-and-tackle/icon-256.png" "$appdir/usr/share/icons/hicolor/256x256/apps/$id.png"
ln -s "$id.png" "$appdir/.DirIcon"

tool=${APPIMAGETOOL:-}
if [ -z "$tool" ]; then
    tool="$work/appimagetool"
    fetch "$tool" "$tool_url" "$tool_sha256"
    chmod +x "$tool"
fi
runtime=${RUNTIME_FILE:-}
if [ -z "$runtime" ]; then
    runtime="$work/runtime-$arch"
    fetch "$runtime" "$runtime_url" "$runtime_sha256"
fi

rm -f "$out"
ARCH=$arch APPIMAGE_EXTRACT_AND_RUN=1 "$tool" --no-appstream --runtime-file "$runtime" "$appdir" "$out"
echo "Made $out"
