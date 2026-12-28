#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Coral37 contributors
# Every test on the computer, the independent ones at the same time: the FM-1's own (as .github/workflows/check.yml) and
# the SMK-37's. About a minute. Needs a finished SMK-37 build (sh build.sh smk37) for the package tests.
#   PYTHON=~/smk37/venv/bin/python sh tests/smk_run.sh
set -u
cd "$(dirname "$0")/.." || exit 2
PY=${PYTHON:-python3}
H=build/host
L=build/test-logs
rm -rf "$L"
mkdir -p "$H" "$L"
[ -f build/coral37.fwsc ] && [ -f build/gen/felucca_tables.h ] || { echo "build first: sh build.sh smk37"; exit 2; }
t() {                                           # t NAME COMMAND: one job, its log and its exit code
    n=$1
    shift
    ( sh -ec "$*" > "$L/$n.log" 2>&1; echo $? > "$L/$n.rc" ) &
}
E="cc -std=gnu11 -O1 -w -Itools/emu/web/compat -Ibuild/gen -Ifirmware/src -DEMU_WEB"
S="cc -std=gnu11 -O1 -w -g -fsanitize=address,undefined -fno-sanitize-recover=all -Ifirmware/hal -Ifirmware/src -Ibuild/gen"
B=-DBOARD_SMK37=1
# Hybrid-3's own
t fm1_flash_id "cc -std=c99 -Wall -Wextra -Werror -Ifirmware/hal -o $H/fm1_flash_id_test tests/fm1_flash_id_test.c; $H/fm1_flash_id_test"
t cf_backup "cc -std=gnu11 -O1 -w -Itools/emu/web/compat -Ibuild/gen -Ifirmware/src -Itests -o $H/cf_backup_test tests/cf_backup_test.c -lm; $H/cf_backup_test"
t cf_ui_gestures "$E -o $H/cf_ui_gestures_test tests/cf_ui_gestures_test.c
    for s in copy-other copy-same copy-empty copy-cancel-play copy-cancel-rec sel-bars sel-position sel-drum; do $H/cf_ui_gestures_test \$s; done"
t cr_sense "cc -std=gnu11 -O2 -w -o $H/cr_sense_test tests/cr_sense_test.c -lm; $H/cr_sense_test"
# (tests/cr_va_test.c does not compile in Hybrid-3 either: va_store.c wants up_src. It is not in check.yml)
for x in cf_remote cf_remote_usb; do t $x "$E -o $H/${x}_test tests/${x}_test.c -lm; $H/${x}_test"; done
for x in cf_expression cf_voicing cf_arp_patterns; do t $x "$E -o $H/${x}_test tests/${x}_test.c; $H/${x}_test"; done
t cf_theory "cc -std=c99 -w -Ifirmware/src -o $H/cf_theory_test tests/cf_theory_test.c firmware/src/cf_theory.c; $H/cf_theory_test"
t cf_chord "cc -std=c99 -Wall -Wextra -Ifirmware/src -o $H/cf_chord_test tests/cf_chord_test.c firmware/src/cf_chord.c firmware/src/cf_theory.c; $H/cf_chord_test"
t st_log "cc -std=gnu11 -O2 -w -Ifirmware/src -o $H/st_log_test tests/st_log_test.c; $H/st_log_test"
t fm1_emulator "printf 'wait 1500\nkey 7 down\nwait 400\nkey 7 up\nwait 300\nbtn SEQ\nwait 300\nbtn SEQ\nwait 300\ndump\n' > build/smoke.txt
    PYTHON=$PY sh tools/emu/cf_headless.sh build/smoke.txt build/smoke
    $PY tests/fm1_coral_test.py"

# the SMK-37's
t smk_flash "$S $B -o $H/smk_flash_test tests/smk_flash_test.c; $H/smk_flash_test"
t smk_wheels "$S -o $H/smk_wheels_test tests/smk_wheels_test.c; $H/smk_wheels_test"
t boot_stub "$S $B -o $H/cr_stub_test tests/cr_stub_test.c; $H/cr_stub_test"
t flash_wait "$S -o $H/flash_wait_test tests/flash_wait_test.c; $H/flash_wait_test"
t flash_late "$S -o $H/flash_late_test tests/flash_late_test.c; $H/flash_late_test"
t update_entry "cc -std=gnu11 -O1 -w $B -DOWN_PKG=1 -Ifirmware/hal -o $H/ota_test tests/ota_test.c; $H/ota_test build/coral37.fwsc"
t update_loader "for m in no-stub other-body no-stub-other old-stub; do $PY tools/make_stub_test_pkg.py \$m --board smk37 -o $H/smk-\$m.fwsc; done
    cc -std=gnu11 -O2 -w $B -Ifirmware/hal -o $H/ldr_test tests/ldr_test.c
    $H/ldr_test $H/smk-no-stub.fwsc build/coral37.fwsc $H/smk-other-body.fwsc $H/smk-no-stub-other.fwsc $H/smk-old-stub.fwsc
    $H/ldr_test build/coral37.fwsc $H/smk-no-stub.fwsc"
t smk_panel "printf 'wait 10\n' > build/smk-smoke.txt; PYTHON=$PY BOARD=smk37 sh tools/emu/cf_headless.sh build/smk-smoke.txt build/smk-smoke
    $PY tests/smk_usb_test.py > build/test-logs/smk_usb.txt || { cat build/test-logs/smk_usb.txt; exit 1; }
    $PY tests/smk_panel_test.py"
wait
bad=0
for f in "$L"/*.rc; do
    n=$(basename "$f" .rc)
    if [ "$(cat "$f")" = 0 ]; then echo "ok    $n"; else echo "FAIL  $n   ($L/$n.log)"; bad=1; fi
done
[ $bad = 0 ] && echo "all tests passed" || echo "TESTS FAILED"
exit $bad
