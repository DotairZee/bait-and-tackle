#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Checks a Linux build of bait-and-tackle before it is handed out
# (docs/building.md, "A build for other machines"):
#
#   packaging/linux/check-build.sh <build folder> <program>
#
# SDL was built with every backend a player's system may need, since SDL
# leaves out without a word one whose development files it didn't find;
# libc++ is linked in, not loaded; the program needs no glibc newer than
# 2.35 (Ubuntu 22.04's); and its --version names this checkout.
set -euo pipefail

if [ $# -ne 2 ]; then
    echo "usage: $0 <build folder> <program>" >&2
    exit 2
fi
build=$1
program=$2
here=$(cd "$(dirname "$0")" && pwd)
config="$build/_deps/sdl3-build/include-config-release/build_config/SDL_build_config.h"
newest_glibc=2.35

failed=0
for name in SDL_VIDEO_DRIVER_X11 SDL_VIDEO_DRIVER_WAYLAND SDL_AUDIO_DRIVER_ALSA SDL_AUDIO_DRIVER_PULSEAUDIO \
    SDL_AUDIO_DRIVER_PIPEWIRE HAVE_LIBUDEV_H; do
    if grep -qE "^#define $name 1\$" "$config"; then
        echo "SDL: $name"
    else
        echo "SDL was built without $name ($config)" >&2
        failed=1
    fi
done

ldd "$program"
if ldd "$program" | grep -E 'libc\+\+'; then
    echo "$program loads libc++ instead of having it linked in" >&2
    failed=1
fi

needed=$(objdump -T "$program" | grep -oE 'GLIBC_[0-9]+(\.[0-9]+)+' | sed 's/GLIBC_//' | sort -uV | tail -n 1)
echo "The newest glibc it needs: $needed"
if [ "$(printf '%s\n%s\n' "$needed" "$newest_glibc" | sort -V | tail -n 1)" != "$newest_glibc" ]; then
    echo "$program needs glibc $needed, newer than $newest_glibc" >&2
    failed=1
fi

"$here/../check-version.sh" "$program"
exit "$failed"
