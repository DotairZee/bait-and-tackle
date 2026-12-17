#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Moves a Linux build's debug line tables out of the program, into
# <program>.debug beside it, for reading a crash report's stack later
# (docs/building.md, "A build for other machines"):
#
#   packaging/linux/split-symbols.sh <program>
#
# The program keeps its symbol names, which the crash report prints, and
# names its .debug file, so gdb and llvm-symbolizer find it beside the
# program.
set -euo pipefail

if [ $# -ne 1 ]; then
    echo "usage: $0 <program>" >&2
    exit 2
fi

program=$1
debug="$program.debug"
objcopy --only-keep-debug "$program" "$debug"
objcopy --strip-debug --add-gnu-debuglink="$debug" "$program"
if ! readelf --sections "$debug" 2> /dev/null | grep -q '\.debug_line'; then
    echo "$debug holds no line tables: was the build made with WH_RELEASE_SYMBOLS=ON?" >&2
    exit 1
fi
