/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 CoralFlower contributors; Coral37 contributors */
/* Coral37's main screen: the chord in large letters, what is on, and the 37 keys with the notes that sound. And the
 * key drawing the other pages show under their picture. Included by cf_screens.c.
 *
 *   y   0..15   the sound, the battery
 *   y  20..97   the chord's name
 *   y 102..145  the control moved last, its name and value, for a second; else what is on
 *   y 152..231  the 37 keys, C3 .. C6 */

#define SMK_KX 10                                /* 22 white keys, 10 px each */
#define SMK_KW 10
static int smk_key_x(int k)                      /* a white key's left edge, a black key's centre */
{
    static const uint8_t W[12] = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6};
    return SMK_KX + (k / 12 * 7 + W[k % 12]) * SMK_KW;
}
/* which of the 37 keys note n is: in the octave the keys play now; a note beyond them on the nearest key of its name */
static int smk_key_of(int n)
{
    n -= 48 + 12 * cs.chord.octave;
    while (n < 0)
        n += 12;
    while (n > 36)
        n -= 12;
    return n;
}
static void smk_draw_keys(int y, int h)
{
    static const uint16_t BLACK = 0x54A;
    uint64_t lit = 0, down = fm1_in.keys;
    int k, i, root = -1, pass, arp = -1;
    if (cu_name_live) {
        const uint8_t *nt = cf_sn.out.sounding && cf_sn.out.n ? cf_sn.out.note : cf_sn.sq_dnote;
        int n = cf_sn.out.sounding && cf_sn.out.n ? cf_sn.out.n : cf_sn.sq_dn;
        for (i = 0; i < n; i++)
            lit |= 1ull << smk_key_of(nt[i]);
        root = cu_name_single ? -1 : cu_name_root;
        if (cf_sn.arp_on && cf_sn.arp_n && cf_sn.out.sounding)
            arp = smk_key_of(cf_sn.arp_note);
    }
    for (pass = 0; pass < 2; pass++)
        for (k = 0; k < 37; k++) {
            int black = (BLACK >> (k % 12)) & 1, on = (int)((lit >> k) & 1u), x = smk_key_x(k), kh = black ? h * 5 / 8 : h;
            uint8_t c;
            if (black != pass)
                continue;
            c = !on ? (black ? FL_BG1 : FL_INK3) : k % 12 == root ? C_ACC(0) : FL_INK;
            if (on && arp == k)
                c = FL_C(FL_R_FIRE, 0);          /* (the arpeggio's note now) */
            if (black) {
                fb_rect(x - 4, y, 7, kh + 1, FL_BG);
                fb_rect(x - 3, y, 5, kh, c);
            } else {
                fb_rect(x, y, SMK_KW - 1, kh, c);
            }
            if ((down >> k) & 1u) {              /* a finger on it */
                int cx = black ? x - 1 : x + 4;
                fb_rect(cx - 1, y + kh - 6, 3, 3, on ? FL_BG : FL_INK);
            }
        }
}

/* the chord's name: the root as large as fits, the rest beside it; the bass under a slash */
static void smk_draw_name(void)
{
    char b[20], r[4], s[20];
    int n, x, w, sc, k, slash = -1;
    uint8_t ink = cu_name_live ? FL_INK : FL_INK3;
    if (!cu_name[0]) {                           /* nothing played yet: what the pads are, as they lie */
        static const char *const P[16] = {"DIM", "MIN", "MAJ", "SUS", "KICK", "SNR", "CLAP", "HAT",
                                          "6", "m7", "M7", "9", "OPEN", "TOM", "RIM", "BELL"};
        const char *const *pet = smk_pet() ? SMK_PET[trk[CF_PART_CHORD].p[P_E0] & 1] : 0;
        fb_text_c(&CF_FONT_UI, 62, 26, "Chord pads", FL_INK3, 1);
        fb_text_c(&CF_FONT_UI, 178, 26, pet ? "Animals" : "Drum pads", FL_INK3, 1);
        for (k = 0; k < 16; k++) {
            x = 5 + (k & 7) * 29 - ((k & 7) > 3 ? 0 : 3);
            w = 46 + (k >> 3) * 22;
            n = pet && (k & 7) > 3 ? (k >> 3) * 4 + (k & 3) + 1 : 0;
            sc = k == 15 && smk_piano() ? smk_sus : n && trk[CF_PART_CHORD].p[P_E0 + 1] == n;   /* (the call that the keys play) */
            fb_rbox(x, w, 27, 19, 2, sc ? C_ACC(1) : cf_panel(2));
            fb_text_c(&CF_FONT_UI, x + 13, w + 3, n ? pet[n - 1] : k == 15 && smk_piano() ? "HOLD" : P[k], sc ? FL_BG : (k & 7) > 3 ? C_ACC(0) : FL_INK, 1);
        }
        return;
    }
    if (cu_name_single) {
        fb_signs(cu_name, b, sizeof b);
        for (sc = 5; sc > 2 && fb_text_w(&CF_FONT_UI, b, sc) > 228; sc--)
            ;
        fb_text_c(&CF_FONT_UI, 120, 60 - 7 * sc, b, ink, sc);
        return;
    }
    n = 1 + (cu_name[1] == '#' || cu_name[1] == 'b');
    str_cpy(r, cu_name, (uint32_t)n + 1u);
    fb_signs(r, b, sizeof b);
    str_cpy(s, cu_name + n, sizeof s);
    for (k = 0; s[k]; k++)
        if (s[k] == '/')
            slash = k;
    if (slash >= 0)
        s[slash] = 0;
    {
        char t[20], u[20];
        fb_signs(s, t, sizeof t);
        for (sc = 3; sc > 1 && fb_text_w(&CF_FONT_UI, b, 6) + 4 + fb_text_w(&CF_FONT_UI, t, sc) > 232; sc--)
            ;
        w = fb_text_w(&CF_FONT_UI, b, 6) + (s[0] ? 4 + fb_text_w(&CF_FONT_UI, t, sc) : 0);
        if (slash >= 0) {
            str_cpy(u, "/", 2);
            fb_signs(s + slash + 1, u + 1, sizeof u - 1u);
            k = fb_text_w(&CF_FONT_UI, b, 6) + 4 + fb_text_w(&CF_FONT_UI, u, 2);
            w = k > w ? k : w;
        }
        x = 120 - w / 2;
        x += fb_text(&CF_FONT_UI, x, 18, b, ink, 6) + 4;
        if (s[0])
            fb_text(&CF_FONT_UI, x, 22, t, ink, sc);
        if (slash >= 0)
            fb_text(&CF_FONT_UI, x, 60, u, FL_INK2, 2);
    }
    if (cu_name_live) {                          /* its notes, low to high */
        const uint8_t *nt = cf_sn.out.sounding && cf_sn.out.n ? cf_sn.out.note : cf_sn.sq_dnote;
        int cnt = cf_sn.out.sounding && cf_sn.out.n ? cf_sn.out.n : cf_sn.sq_dn, i, j, last = -1;
        char t[40], a[4];
        t[0] = 0;
        for (i = 0; i < cnt; i++) {
            int nx = 128;
            for (j = 0; j < cnt; j++)
                if (nt[j] > last && nt[j] < nx)
                    nx = nt[j];
            if (nx > 127 || str_len(t) > 32u)
                break;
            last = nx;
            cf_pc_name(nx % 12, &cu_spell, a);
            fb_signs(a, s, sizeof s);
            if (t[0])
                str_cpy(t + str_len(t), "  ", 3);
            str_cpy(t + str_len(t), s, 4);
        }
        fb_text_c(&CF_FONT_UI, 120, 86, t, FL_INK2, 1);
    }
}

static int smk_chip(int x, const char *s, uint8_t fill, uint8_t ink)
{
    int w = fb_text_w(&CF_FONT_UI, s, 1) + 8;
    if (x + w > 236)
        return x;
    fb_rbox(x, 126, w, 14, 2, fill);
    fb_text(&CF_FONT_UI, x + 4, 127, s, ink, 1);
    return x + w + 4;
}
/* what is on, in words, when no control moves: nothing at the start */
static void smk_draw_state(void)
{
    char b[28];
    int x = 6;
    if (sqk.on) {
        str_cpy(b, cf_sn.sq_cin || !sqk.seen ? "Count in" : "Record bar ", sizeof b);
        if (!cf_sn.sq_cin && sqk.seen)
            kint(b + str_len(b), cf_sn.sq_n + 1, " of 8");
        x = smk_chip(x, b, FL_C(FL_R_FIRE, 2), FL_INK);
    } else if (cf_sn.sq_on) {
        x = smk_chip(x, "Loop", C_ACC(1), FL_BG);
    } else if (cf_sn.dm_on) {
        str_cpy(b, DM_RHY[cf_sn.dm_r % DM_N].name, sizeof b);
        if (cf_sn.dm_next < DM_N && cf_sn.dm_next != cf_sn.dm_r) {
            str_cpy(b + str_len(b), " > ", 4);
            str_cpy(b + str_len(b), DM_RHY[cf_sn.dm_next].name, (uint32_t)(sizeof b - str_len(b)));
        }
        x = smk_chip(x, b, C_ACC(1), FL_BG);
    }
    if (cs.chord.algo == CF_ALG_TOP_LOCK && cf_sn.out.buttons) {
        str_cpy(b, smk_type_name(), sizeof b);
        str_cpy(b + str_len(b), " chords", 8);
        x = smk_chip(x, b, cf_panel(2), FL_INK);
    }
    if (cu.arp_on)
        x = smk_chip(x, CF_ARP_NAME[cs.arp.mode % CF_ARP_NMODES], cf_panel(2), FL_INK);
    if (cs.chord.quantize != CF_Q_OFF) {
        kpc(b, cs.chord.tonic);
        str_cpy(b + str_len(b), " ", 2);
        str_cpy(b + str_len(b), CF_SCALES[cs.chord.scale].shrt, 8);
        x = smk_chip(x, b, cf_panel(2), FL_INK);
    }
    if (cs.chord.octave) {
        str_cpy(b, cs.chord.octave > 0 ? "Oct +" : "Oct ", 8);
        kint(b + str_len(b), cs.chord.octave, 0);
        smk_chip(x, b, cf_panel(2), FL_INK);
    }
}
static void smk_draw_pop(int y)                  /* the control moved last: 44 px high */
{
    char v[24];
    int w;
    fb_signs(smk_pop.val, v, sizeof v);
    fb_rbox(6, y, 228, 44, 3, cf_panel(2));
    fb_text(&CF_FONT_UI, 14, y + 3, smk_pop.name, C_ACC(0), 1);
    w = fb_text_w(&CF_FONT_UI, v, 2);            /* (045 TAPE STRINGS just fits, from the edge) */
    fb_text(&CF_FONT_UI, w <= 212 ? 14 : w <= 226 ? 120 - w / 2 : 14, y + (w <= 226 ? 14 : 18), v, FL_INK, w <= 226 ? 2 : 1);
    if (smk_pop.bar >= 0) {
        fb_rect(120, y + 9, 106, 3, FL_BG3);
        fb_rect(120, y + 9, 106 * smk_pop.bar / 255, 3, C_ACC(1));
    }
}
/* what the knobs or the faders do (cf_smk.c smk_sheet), as they lie on the panel */
static void smk_draw_sheet(void)
{
    static const char *const K[2][8][2] = {
        {{"Volume", ""}, {"Scale", ""}, {"Bass", "sound"}, {"Sound", ""},
         {"Voicing", ""}, {"Glide", ""}, {"Key", ""}, {"Tempo", ""}},
        {{"Volume", ""}, {"Arp", "pattern"}, {"Arp", "speed"}, {"Arp", "octaves"},
         {"Arp", "length"}, {"Attack", ""}, {"Release", ""}, {"Drum", "kit"}}};
    static const char *const F[2][4][2] = {
        {{"Filter", ""}, {"Chorus", ""}, {"Delay", ""}, {"Reverb", ""}},
        {{"Chords", "volume"}, {"Bass", "volume"}, {"Drums", "volume"}, {"Phaser", ""}}};
    uint32_t i, kn = smk_sheet.kind == 1u, n = kn ? 8u : 4u;
    char t[3] = {kn ? 'K' : 'F', 0, 0};
    for (i = 0; i < n; i++) {
        int x = 4 + (int)(i & 3u) * 59, y = 22 + (int)(i >> 2) * 39, h = kn ? 37 : 75, on = smk_sheet.hi == i + 1u;
        uint8_t ink = on ? FL_BG : FL_INK;
        fb_rbox(x, y, 55, h, 3, on ? C_ACC(1) : cf_panel(2));
        t[1] = (char)('1' + i);
        const char *const *w = kn ? K[smk_kbank & 1u][i] : F[smk_fbank & 1u][i];
        fb_text_c(&CF_FONT_UI, x + 27, y + (kn ? 0 : 12), t, on ? FL_BG : C_ACC(0), 1);
        fb_text_c(&CF_FONT_UI, x + 27, y + (kn ? w[1][0] ? 11 : 16 : 32), w[0], ink, 1);
        fb_text_c(&CF_FONT_UI, x + 27, y + (kn ? 22 : 47), w[1], ink, 1);
    }
}
static void smk_draw_home(void)
{
    char nm[20];
    fb_fill(FL_BG);
    draw_topbar("", 0);
    snd_num(cf_snd_pos(CF_PART_CHORD), nm);      /* (its number, as on the FM-1) */
    str_cpy(nm + 3, " ", 2);
    str_cpy(nm + 4, cf_snd[CF_PART_CHORD].name, sizeof nm - 4u);
    fb_text(&CF_FONT_UI, 6, Y_TOP + 1, nm, FL_INK2, 1);
    if (cf_sn.running) {                         /* the beat */
        int i;
        for (i = 0; i < cs.beats; i++)
            fb_rect(208 - (cs.beats - i) * 7, Y_TOP + 6, 5, 5,
                    i == (cf_sn.beat + cs.beats - 1) % cs.beats ? C_ACC(0) : FL_BG3);
    }
    if (smk_name_new) {
        smk_name_new = 0;
        cu_name[0] = 0;
    }
    name_update();
    if (smk_sheet.kind)
        smk_draw_sheet();
    else
        smk_draw_name();
    if (cu.pop == POP_MSG && (int32_t)(cu.now - cu.pop_until) < 0) {
        char a[64];
        int i;
        str_cpy(a, cu.msg, sizeof a);
        for (i = 0; a[i] && a[i] != '\n'; i++)
            ;
        fb_rbox(6, 102, 228, 44, 3, cf_panel(2));
        if (a[i]) {
            a[i] = 0;
            draw_chip_text_c(108, a, FL_INK);
            draw_chip_text_c(124, a + i + 1, FL_INK);
        } else {
            draw_chip_text_c(116, a, FL_INK);
        }
    } else if (smk_pop.until) {
        smk_draw_pop(102);
    } else {
        smk_draw_state();
    }
    smk_draw_keys(152, 80);
    if (cu.pop == POP_SOUND_CHORD || cu.pop == POP_SOUND_BASS)
        draw_popup();
}
/* the other pages: under the picture the 37 keys small; in the sound editor what the pads pick */
static void smk_draw_strip(void)
{
    fb_rect(0, Y_KEYS, FB_W, Y_KNOBS - Y_KEYS, FL_BG);
    if (cu.scr == SCR_EDIT) {
        uint32_t i;
        for (i = 0; i < 8u; i++) {               /* the left half's pads as they lie */
            int x = 6 + (int)(i & 3u) * 38, y = Y_KEYS + 2 + (int)(i >> 2) * 20, on = i == cu.edit_sec;
            fb_rbox(x, y, 35, 17, 2, on ? C_ACC(1) : cf_panel(2));
            fb_text_c(&CF_FONT_UI, x + 17, y + 2, cfe_key_name(cu.edit_part, i), on ? FL_BG : FL_INK, 1);
        }
        for (i = 0; i < 2u; i++) {               /* .. the kick's and the snare's pads: the sound edited */
            int x = 164 + (int)i * 38, on = cu.edit_part == (i ? CF_PART_BASS : CF_PART_CHORD);
            fb_rbox(x, Y_KEYS + 2, 35, 17, 2, on ? C_ACC(1) : cf_panel(2));
            fb_text_c(&CF_FONT_UI, x + 17, Y_KEYS + 4, i ? "BASS" : "CHRD", on ? FL_BG : FL_INK, 1);
        }
        return;
    }
    name_update();
    smk_draw_keys(Y_KEYS + 2, 38);
}
/* the controller mode: the control moved last, its message and value; the pads and the keys that are down */
static void smk_ctl_draw(void)
{
    char b[32];
    uint32_t i, k;
    int pass;
    fb_fill(FL_BG);
    draw_topbar("", 0);
    fb_text(&CF_FONT_UI, 6, Y_TOP + 1, "Controller", C_ACC(0), 1);
    if (!pnl.last.what) {
        fb_text_c(&CF_FONT_UI, 120, 32, usb.config && !usb.suspended ? "Everything here controls" : "Connect the USB cable", FL_INK, 1);
        fb_text_c(&CF_FONT_UI, 120, 48, usb.config && !usb.suspended ? "the music software" : "to the computer", FL_INK, 1);
        fb_text_c(&CF_FONT_UI, 120, 72, "[BT] or [PATCH]: play again", FL_INK3, 1);
    } else {
        int bar = pnl.last.val;
        str_cpy(b, pnl.last.what, sizeof b);
        if (pnl.last.n) {
            if (b[1])
                str_cpy(b + str_len(b), " ", 2);
            kint(b + str_len(b), pnl.last.n, 0);
        }
        fb_text(&CF_FONT_UI, 14, 24, b, FL_INK, 2);
        str_cpy(b, pnl.last.cc == 2u ? "Pitch bend" : pnl.last.cc ? "CC " : "Note ", sizeof b);
        if (pnl.last.cc != 2u)
            kint(b + str_len(b), pnl.last.num, 0);
        str_cpy(b + str_len(b), "  channel ", 11);
        kint(b + str_len(b), pnl.last.ch + 1, 0);
        fb_text(&CF_FONT_UI, 14, 56, b, FL_INK2, 1);
        if (pnl.last.cc == 2u)
            bar = (int)pnl.last.val - 64;
        kint(b, bar, 0);
        fb_text_r(&CF_FONT_UI, 226, 24, b, C_ACC(0), 2);
        fb_rect(14, 78, 212, 5, FL_BG3);
        fb_rect(14, 78, 212 * pnl.last.val / 127, 5, C_ACC(1));
    }
    for (i = 0; i < SMK_NPAD; i++) {             /* the pads as they lie, filled by pressure */
        int x = 8 + (int)(i % 8u) * 28, y = i < 8u ? 98 : 121, on = (pnl.pads >> i) & 1u, h = on ? 3 + pnl.press[i] * 15 / 127 : 0;
        fb_rframe(x, y, 26, 20, on ? C_ACC(0) : FL_INK3);
        if (h)
            fb_rect(x + 1, y + 19 - h, 24, h, C_ACC(1));
    }
    for (pass = 0; pass < 2; pass++)
        for (k = 0; k < FM1_NKEY; k++) {
            int black = (0x54Au >> (k % 12u)) & 1u, x = smk_key_x((int)k), on = pnl.key[k] != 0;
            if (black != pass)
                continue;
            if (black) {
                fb_rect(x - 4, 152, 7, 51, FL_BG);
                fb_rect(x - 3, 152, 5, 50, on ? C_ACC(0) : FL_BG1);
            } else {
                fb_rect(x, 152, SMK_KW - 1, 80, on ? C_ACC(0) : FL_INK3);
            }
        }
    if (pnl.oct) {
        str_cpy(b, "Octave ", sizeof b);
        kint(b + 7, pnl.oct, 0);
        fb_text_r(&CF_FONT_UI, 200, Y_TOP + 1, b, FL_INK2, 1);
    }
}
