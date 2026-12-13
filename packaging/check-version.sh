#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Checks that a built bait-and-tackle is this checkout's: its --version must
# print the version in BAIT_AND_TACKLE_VERSION and the commit checked out,
# with no "-modified" after it.
#
#   packaging/check-version.sh <program> [<argument>...]
#
# The arguments go before --version, as an AppImage's
# --appimage-extract-and-run does.
set -euo pipefail

if [ $# -lt 1 ]; then
    echo "usage: $0 <program> [<argument>...]" >&2
    exit 2
fi
program=$1
shift
repo=$(cd "$(dirname "$0")/.." && pwd)
version=$(head -n 1 "$repo/BAIT_AND_TACKLE_VERSION" | tr -d '\r')
commit=$(git -C "$repo" rev-parse HEAD | cut -c1-12)
expected="bait-and-tackle $version ($commit)"
printed=$("$program" "$@" --version | tr -d '\r')
if [ "$printed" != "$expected" ]; then
    echo "$program --version printed \"$printed\", not \"$expected\"" >&2
    exit 1
fi
echo "$printed"
