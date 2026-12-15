#!/usr/bin/env bash
# Run LayeredWindowAlpha and layered_flush on several images, one after another, with the same test binaries.
# Each VM run needs approval.
#
# usage: run-compare.sh <run folder>:<image>:<name> ...
#   <run folder>/bin-<name>/ must hold user32_apitest.exe and dwmstack_apitest.exe.
#   Results land in <run folder>/res-<name>/; an older result folder is renamed, not deleted.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
TESTS=(user32_apitest.exe:LayeredWindowAlpha dwmstack_apitest.exe:layered_flush)

for spec in "$@"; do
    IFS=: read -r R img name <<< "$spec"
    [ -d "$R/res-$name" ] && mv "$R/res-$name" "$R/res-$name-prev-$(date +%H%M%S)"
    echo "===== $name: $img"
    (cd "$R" && CITEST="$R/work" bash "$HERE/vmrun.sh" "$R" "$img" "$name" "${TESTS[@]}") 2>&1 \
        | grep -v '^qemu-system-x86_64: terminating'
    for t in LayeredWindowAlpha layered_flush; do
        f="$R/res-$name/$t.log"
        echo "-- $t: $(tr -d '\r' < "$f" 2>/dev/null | grep -a -E 'tests executed|Fatal' | tail -1)"
    done
    s="$R/res-$name/serial.log"
    echo "storage on the kept boot: $(grep -a -c 'fdo.c:2273' "$s") timeouts, $(grep -a -ci 'Failed to .*MFT' "$s") MFT errors"
    grep -a 'Process initialization failure' "$s" | cut -c1-140
done
