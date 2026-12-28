/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors
 * Modelled on ChoralRoot's tests/smk_flash_test.c and smk_owner_test.c (Copyright (C) 2026 ChoralRoot FM-1
 * contributors; SMK-37 port: Copyright (C) 2026 M. Geisler) */
/* The SMK-37's flash protection. The flash is a 1 MiB array; the real storage.c and storage_hw.c write to it through
 * the driver's own guard (FL_GUARD, hal/fm1_flash_map.h). Every erase and every program is recorded. Checked:
 *   1. the guards of the app and of the update loader, over every sector and page, and ranges that straddle or wrap;
 *   2. every stored object, both copies, saved for real, over every kind of flash (stock marker there or gone);
 *   3. the first start over another firmware's data, and the second start over our own;
 *   4. the boot stub and the update record.
 * Protected: 0x00000-0x03FFF, 0xC0000-0xC1FFF, 0xEA000-0xEAFFF, 0xF4000-0xFDFFF, 0xFF000-0xFFFFF. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fm1_cc.h"
#if !BOARD_SMK37
#error "build with -DBOARD_SMK37=1"
#endif
#include "fm1_flash_map.h"
#define CF_LOOP_STORE 1
#define FELUCCA_CZ 0
#define FELUCCA_QUAD 0
#define ST_LOG_OBJ (OBJ_PROJECT0 + 3u)

static uint8_t nor[0x100000], before[0x100000];
static uint32_t n_erase, n_prog, touched_protected, refused, touched[0x100];
static int bad;
static void check(const char *what, int ok) { printf("smk flash: %-86s %s\n", what, ok ? "ok" : "FAIL"); bad += !ok; }

/* written out here on purpose, apart from the header's own list */
static int protected_byte(uint32_t a)
{
    return a < 0x4000u || (a >= 0xC0000u && a < 0xC2000u) || (a >= 0xEA000u && a < 0xEB000u) ||
           (a >= 0xF4000u && a < 0xFE000u) || a >= 0xFF000u;
}

/* ---- the driver (hal/fm1_flash.h), its guard kept, the SPI commands on the array ---- */
static int fl_erase4k_ram(uint32_t off, uint32_t *took)
{
    *took = 0;
    if ((off & 0xFFFu) || !FL_GUARD(off, 0x1000u)) { refused++; return -1; }
    touched_protected += (uint32_t)(protected_byte(off) || protected_byte(off + 0xFFFu));
    touched[(off >> 12) & 0xFFu]++;
    memset(nor + (off & 0xFFFFFu), 0xFF, 0x1000u);
    n_erase++;
    return 0;
}
static int fl_write(uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    uint32_t i;
    if (!FL_GUARD(off, n)) { refused++; return -1; }
    for (i = 0; i < n; i++) {
        touched_protected += (uint32_t)protected_byte(off + i);
        nor[(off + i) & 0xFFFFFu] &= s[i];
    }
    touched[(off >> 12) & 0xFFu]++;
    n_prog++;
    return 0;
}
static int fl_read_ram(uint32_t off, uint8_t *d, uint32_t n) { memcpy(d, nor + off, n); return 0; }
#define FL_FAR(f) f
#define irq_save() 0u
#define irq_restore(f) ((void)(f))
#define fm1_wdt_feed() ((void)0)
static int32_t abuf[4];
static uint32_t st_holes, audio_halves, fm1_ms;
static int audio_loud(void) { return 0; }
#include "../firmware/src/storage_hw.c"
#undef ST_PROG_SYNC
#define ST_PROG_SYNC() ((void)0)
#include "../firmware/src/storage.c"
#include "../firmware/stub/stub_core.h"

static void fill(int stock)                      /* another firmware's flash: a pattern everywhere */
{
    static const uint8_t M[8] = {'u', 's', 'r', 'd', 'a', 't', 'a', 0};
    uint32_t i, x = 12345u;
    for (i = 0; i < sizeof nor; i++) {
        x = x * 1664525u + 1013904223u;
        nor[i] = (uint8_t)(x >> 24);
    }
    if (stock)
        memcpy(nor + 0xEAFF8u, M, 8);
    memcpy(nor + 0xAF000u, "SMK37DATACHORAL\0", 16);
    memcpy(before, nor, sizeof nor);
    n_erase = n_prog = touched_protected = refused = 0;
    memset(touched, 0, sizeof touched);
}
static int kept(uint32_t lo, uint32_t hi) { return !memcmp(nor + lo, before + lo, hi - lo); }
static int all_protected_kept(void)
{
    return kept(0, 0x4000u) && kept(0xC0000u, 0xC2000u) && kept(0xEA000u, 0xEB000u) && kept(0xF4000u, 0xFE000u) &&
           kept(0xFF000u, 0x100000u);
}

int main(void)
{
    uint32_t s, n, o, c, k, leak = 0, leak_ldr = 0, net = 0, ok;
    static uint8_t owner[0x100];
    /* 1. the guards: every page and every length that matters */
    for (s = 0; s < 0x100000u; s += 0x100u)
        for (k = 0; k < 6u; k++) {
            static const uint32_t LEN[6] = {1u, 256u, 0x1000u, 0x2000u, 0x10000u, 0x80000u};
            uint32_t a, hit = 0;
            n = LEN[k];
            for (a = s; a < s + n && !hit; a += 0x100u)
                hit = (uint32_t)(a >= 0x100000u || protected_byte(a));
            hit |= (uint32_t)(s + n > 0x100000u || protected_byte(s + n - 1u));
            if (!hit)
                continue;
            leak += FL_GUARD(s, n) || FL_STORE_OK(s, n) || FL_RANGE_OK(s, n);
            leak_ldr += FL_LDR_RANGE_OK(s, n);
            net += !FL_PROTECTED(s, n);
        }
    check("no protected byte passes the app's guard, any page, 1 byte to 512 KiB", leak == 0);
    check("no protected byte passes the update loader's guard", leak_ldr == 0);
    check("the driver's second net (FL_PROTECTED) covers every protected byte by itself", net == 0);
    for (s = 0, ok = 1; s < 0x1000u; s++) {      /* past the part's end: it would wrap to address 0 */
        uint32_t hi = 0x100000u + s * 0x100000u - (s == 0xFFFu ? 0x1000u : 0u);
        ok &= !FL_GUARD(hi, 256u) && !FL_LDR_RANGE_OK(hi, 256u) && !FL_GUARD(0xBB000u, 0u - 0x1000u - s) &&
              !FL_LDR_RANGE_OK(0x9D000u, 0u - 0x100u - s) && FL_PROTECTED(0xBB000u, 0u - 0x1000u - s);
    }
    check("offsets past 1 MiB and lengths that wrap: refused", ok);
    check("the app cannot write its own program area 0x4000-0x9CFFF; the update loader can, and to 0xBFFFF only",
          !FL_GUARD(0x4000u, 256u) && !FL_GUARD(0x9C000u, 0x1000u) && FL_LDR_RANGE_OK(0x4000u, 0x99000u) &&
          FL_LDR_RANGE_OK(0x9D000u, 0x23000u) && !FL_LDR_RANGE_OK(0xC2000u, 256u) && !FL_LDR_RANGE_OK(0xEB000u, 256u));

    /* the objects' places */
    for (o = 0, ok = 1; o < OBJ_COUNT; o++)
        for (c = 0; c < 2u; c++) {
            s = st_sector(o, c);
            ok &= !(s & 0xFFFu) && FL_STORE_OK(s, 0x1000u) && FL_GUARD(s, 0x1000u) && !owner[s >> 12] && s != ST_OWNER_OFF &&
                  !FL_IN(s, 0x1000u, FL_OTA_LO, FL_OTA_HI);
            owner[s >> 12] = 1;
        }
    check("27 objects, 54 sectors: allowed, no two the same, none on the owner tag or the update area", ok && OBJ_COUNT == 27u);
    for (k = 0, ok = 1, n = 0; k < sizeof ST_SMK_REGIONS / sizeof ST_SMK_REGIONS[0]; k++)
        for (s = ST_SMK_REGIONS[k][0]; s < ST_SMK_REGIONS[k][0] + ST_SMK_REGIONS[k][1] * ST_SECTOR; s += 0x1000u, n++)
            ok &= owner[s >> 12] == 1u;
    check("the first start clears exactly those 54 sectors", ok && n == 54u);

    /* 2. real saves */
    flash_ok = 1;
    for (k = 0; k < 2u; k++) {
        static uint8_t d[ST_PAYLOAD_MAX];
        uint32_t saved = 0, tweak = 0, rounds;
        fill(k == 0);
        st_owner_check();
        for (rounds = 0; rounds < 40u; rounds++)
            for (o = 0; o < OBJ_COUNT; o++) {
                uint32_t len = ST_LOGGED(o) ? ST_LMAX(o) : ST_PAYLOAD_MAX;
                memset(d, (int)(o * 7u + rounds), len);
                if (st_save(o, d, len) == 0)
                    saved++;
                else
                    tweak += o >= OBJ_CFTWK0 && o <= OBJ_CFTWK7;
            }
        check(k ? "marker gone: 40 saves of all 27 objects, none lost" :
                  "marker there: 40 saves of 19 objects, the 8 in USRFLASH refused",
              k ? saved == 40u * 27u : saved == 40u * 19u && tweak == 40u * 8u);
        check("  .. nothing protected erased or programmed, every protected byte as before", !touched_protected &&
              !refused && all_protected_kept());
        check("  .. program area, update area and 0xFE000 as before", kept(0x4000u, 0x9D000u) && kept(0xBB000u, 0xC0000u) &&
              kept(0xFE000u, 0xFF000u));
        check(k ? "  .. of USRFLASH only 0xCE000-0xDDFFF" : "  .. all of USRFLASH as before", k ?
              kept(0xC2000u, 0xCE000u) && kept(0xDE000u, 0xEB000u) : kept(0xC2000u, 0xEB000u));
    }

    /* 3. the owner tag */
    fill(1);
    st_owner_cleared = 0;
    st_owner_check();
    check("first start over ChoralRoot's data: 38 of our sectors and the tag erased, the tag written", st_owner_cleared &&
          n_erase == 39u && n_prog == 1u && !memcmp(nor + 0xAF000u, "SMK37DATACORAL37", 16) && !refused && all_protected_kept());
    n_erase = n_prog = 0;
    st_owner_cleared = 0;
    st_owner_check();
    check("second start: ours, nothing written", !st_owner_cleared && !n_erase && !n_prog);
    fill(0);
    flash_ok = 0;
    st_owner_check();
    check("an unknown flash chip: nothing written", !n_erase && !n_prog && kept(0, 0x100000u));
    flash_ok = 1;
    for (s = 0; s < 0x100000u; s += 0x1000u) {   /* every sector asked for directly */
        (void)st_erase(s);
        (void)st_prog(s, "x", 1);
        (void)st_prog(s + 0xFFFu, "xy", 2);
    }
    check("st_erase and st_prog asked for every sector: nothing protected touched", !touched_protected && all_protected_kept());

    /* 4. the update */
    {
        uint8_t parm[STUB_PARM_LEN];
        stub_record(parm);
        check("the boot stub's record: this keyboard's loader, read from 0xBB000", !memcmp(parm + 8, "ota-SMK-37 Pro_016", 19) &&
              stub_rd32(parm + 72) == FL_OTA_LO && STUB_LDR_OFF == FL_OTA_LO && STUB_LDR_OFF + STUB_LDR_LEN == FL_OTA_HI);
    }
    printf("%s\n", bad ? "SMK FLASH TEST FAILED" : "smk flash test passed");
    return bad != 0;
}
