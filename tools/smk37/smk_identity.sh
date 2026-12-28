#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Coral37: this branch brings Coral37's sounds to the FM-1; its SMK-37 build must be byte for byte that of 0.9.3, the
# commit merged into it last. Builds both from clean exports, at the same moment (the image holds the build's date),
# and compares them.
#   sh tools/smk37/smk_identity.sh [BASE_COMMIT]      (committed files only; default base: the commit below)
set -e
cd "$(dirname "$0")/../.."
BASE="${1:-759042a4042e3bda940a79d68c304e1a11366a3c}"
W="$(mktemp -d)"
trap 'rm -rf "$W"' EXIT
export TZ=UTC
for t in base head; do
    mkdir "$W/$t"
    [ $t = base ] && c="$BASE" || c=HEAD
    git archive "$c" | tar -x -C "$W/$t"
    (cd "$W/$t" && env -u BOARD -u MODEL sh build.sh smk37 > "$W/$t.log" 2>&1 || { tail -20 "$W/$t.log"; exit 1; }) &
done
wait
rc=0
for f in coralflower.bin coral37.fwsc loader/ota.bin stub/stub.bin; do
    [ -f "$W/base/build/$f" ] && [ -f "$W/head/build/$f" ] || { echo "MISSING  $f"; rc=1; continue; }
    a=$(sha256sum < "$W/base/build/$f"); b=$(sha256sum < "$W/head/build/$f")
    if [ "$a" = "$b" ]; then echo "same  $f  ${a%% *}"; else echo "DIFFERENT  $f"; rc=1; fi
done
[ $rc = 0 ] && echo "smk_identity: ok"
exit $rc
