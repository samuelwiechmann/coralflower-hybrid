/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors */
/* The FM-1's look since Hybrid 7, after Coral37: the chord's name and the chord buttons in the colour of the chord's kind,
 * and the list of sounds, which moves. Included by cf_screens.c. */

/* a chord button's kind: how its form feels alone (an added 6, 7 or 9 too); 0 none */
static uint8_t ck_button(int key)
{
    int idx;
    uint32_t m;
    uint8_t f;
    char q[12], t[32];
    if (cf_key_role(CU_ALGO, key, &idx) != CF_ROLE_BUTTON || cf_is_off(&cs.chord, idx))
        return 0;
    m = cf_form_mask(cf_button_form(&cs.chord, idx));
    if ((m >> 14 & 1u) && !(m & 0x18u))
        return CK_CH(SMF_NINE);
    m = ((m | m >> 12) & 0xFFFu) | 1u;
    ch_rule(m, q, t, &f);
    return f ? CK_CH(f) : 0;
}

/* the name on the main screen: the root large, the kind beside it, then what is added and the bass; what has no room left
 * of the key's name goes into a second line */
static void ck_draw_name(void)
{
    uint8_t c = cu_ch.field ? CK_CH(cu_ch.field) : FL_INK;
    int x = 6, y = Y_VIEW + 4, x1, w;
    char b[40], s[40];
    fb_signs(cu_ch.r, b, sizeof b);
    x1 = x += 1 + fb_text_halo(&CF_FONT_UI, x, y - 3, b, c, FL_BG, 2);
    fb_signs(cu_ch.q, b, sizeof b);
    x += fb_text_halo(&CF_FONT_UI, x, y, b, c, FL_BG, 1);
    s[0] = 0;
    ch_put(s, sizeof s, cu_ch.t);
    if (cu_ch.b[0]) {
        ch_put(s, sizeof s, "/");
        ch_put(s, sizeof s, cu_ch.b);
    }
    if (s[0]) {
        fb_signs(s, b, sizeof b);
        w = fb_text_w(&CF_FONT_UI, b, 1);
        if (x + w <= 160)
            x += fb_text_halo(&CF_FONT_UI, x, y, b, c, FL_BG, 1);
        else
            fb_text_halo(&CF_FONT_UI, x1, y + 12, b, c, FL_BG, 1);
    }
    if (cu_name_sub[0]) {
        fb_signs(cu_name_sub, b, sizeof b);
        fb_text_halo(&CF_FONT_UI, x + 6, y, b, FL_INK2, FL_BG, 1);
    }
}

/* ------------------------------------------------------- the list of sounds --- */
#define CK_HOME 3u                               /* the list for GLO > Display > HOME SND: the chords' sounds */
static struct { uint8_t part, was[4]; int32_t pos; } ck_lst;   /* where it stands, in 1/256 of a row; part: 1 + the part, 0 shut;
                                                  * was: the sounds before it opened, for its first step */
static const char *const CK_KIND[3] = {"FM", "VA", "REC"};   /* (as the top bar has them) */
#define CK_X 5
#define CK_W 230

static uint32_t ck_kind(uint32_t part, uint32_t idx, cf_snd_t *m)
{
    uint32_t e, pos;
    cf_snd_at(part, idx, &e, &pos);
    cf_snd_meta(e, pos, m);
    return m->engine == ENGI_FM6 ? 0u : m->engine == ENGI_VA ? 1u : 2u;
}
static uint32_t ck_pos(uint32_t part) { return part == CK_HOME ? home_index() : cf_snd_pos(part); }
/* the list runs to the chosen sound, the shorter way round: fast, then it settles. Never more than three rows behind */
static void ck_list_move(uint32_t part, int32_t n)
{
    int32_t to = (int32_t)ck_pos(part) * 256, d, dt = (int32_t)(cu.frame_dt < 40u ? cu.frame_dt : 40u);
    n *= 256;
    if (ck_lst.part != 1u + part)
        ck_lst.pos = ck_lst.was[part & 3u] * 256 % n;
    ck_lst.part = (uint8_t)(1u + part);
    d = ((ck_lst.pos - to) % n + n + n / 2) % n - n / 2;
    d = clampi(d, -768, 768);
    d -= d * dt / 56 + (d > 0 ? 3 : d < 0 ? -3 : 0);
    if (d > -10 && d < 10)
        d = 0;
    ck_lst.pos = ((to + d) % n + n) % n;
}
static void ck_list_shut(void)
{
    uint32_t p;
    ck_lst.part = 0;
    for (p = 0; p < 4u; p++)
        ck_lst.was[p] = (uint8_t)ck_pos(p);
}
/* the chosen sound's number and name large in the middle, three before it and three after it small. The
 * stripe and the faint band: the kind of sound. Whose sounds they are stands in the top bar (cf_screens.c draw_top_sound) */
static void ck_draw_list(uint32_t part)
{
    uint32_t row = part == CK_HOME ? CF_PART_CHORD : part;
    int32_t n = (int32_t)cf_snd_count(row);
    int f, i, half, y0 = Y_VIEW + 6;
    if (n <= 0)
        return;
    ck_list_move(part, n);
    f = (int)(ck_lst.pos & 255);
    fb_rect(CK_X - 2, y0 - 2, CK_W + 4, 132, FL_BG);
    fb_rframe(CK_X - 2, y0 - 2, CK_W + 4, 132, C_ACC(2));
    fb_clip(CK_X, y0 + 43, CK_X + CK_W, y0 + 85);           /* the window: two large names pass behind it */
    for (i = 0; i < 2; i++) {
        uint32_t idx = (uint32_t)((ck_lst.pos >> 8) + i) % (uint32_t)n, k;
        int y = y0 + 43 + (i * 256 - f) * 44 / 256;
        cf_snd_t m;
        char b[4];
        k = ck_kind(row, idx, &m);
        snd_num(idx, b);
        fb_rect(CK_X, y, CK_W, 42, CK_BAND(k, 2));
        fb_rect(CK_X, y, 4, 42, CK_SND(k));
        if (part == CK_HOME)
            fb_text(&CF_FONT_UI, CK_X + 10, y + 2, "HOME held for a second", FL_INK2, 1);
        fb_text_r(&CF_FONT_UI, CK_X + CK_W - 6, y + 2, CK_KIND[k], CK_SND(k), 1);
        fb_text(&CF_FONT_UI, CK_X + 10, y + 13, b, CK_SND(k), 2);
        fb_text(&CF_FONT_UI, CK_X + 59, y + 13, m.name, FL_INK, 2);
    }
    for (half = 0; half < 2; half++) {           /* above the window, under it */
        fb_clip(CK_X, y0 + (half ? 86 : 0), CK_X + CK_W, y0 + (half ? 128 : 42));
        for (i = half ? 0 : -4; i <= (half ? 5 : 0); i++) {
            int d = i * 256 - f, y = y0 + (half ? 72 : 42) + (d * 14 - (d < 0 ? 255 : 0)) / 256;   /* (d: rows from the middle) */
            uint32_t idx = (uint32_t)((ck_lst.pos >> 8) + i + n * 4) % (uint32_t)n, k;
            cf_snd_t m;
            char b[4];
            if (half ? d <= 0 : d >= 0)
                continue;
            k = ck_kind(row, idx, &m);
            snd_num(idx, b);
            fb_rect(CK_X, y, CK_W, 13, CK_BAND(k, idx & 1u));
            fb_rect(CK_X, y, 4, 13, CK_SND(k));
            fb_text(&CF_FONT_UI, CK_X + 10, y - 1, b, FL_INK2, 1);
            fb_text(&CF_FONT_UI, CK_X + 38, y - 1, m.name, FL_INK, 1);
        }
    }
    fb_clip(0, Y_VIEW, FB_W, Y_VIEW + H_VIEW);
}
