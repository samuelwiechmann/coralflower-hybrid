/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors */
/* What a chord is called (from Coral37), as the teaching page says it: from the chord pads, whose root is known, or found in
 * the notes a hand plays. The usual chords are in a table with a cost, so the likely name wins where two are possible;
 * all others are named by rule. Every note of the chord is in its name (tests/smk_names_test.c: all 4095 sets), and a
 * set that no name fits well stays a list of its notes. Pure logic, no state. Included by cf_screens.c. */
enum { SMF_NONE, SMF_MAJ, SMF_MIN, SMF_SUS, SMF_DIM, SMF_DOM, SMF_SOFT, SMF_MIN7, SMF_SIX, SMF_DEEP, SMF_NINE, SMF_N };
typedef struct {
    uint16_t m;                                  /* its half steps over the root, a bit each */
    uint8_t root, field;                         /* pitch class; how it feels: SMF_* */
    int8_t bass;                                 /* another note under it, -1 none */
    char r[4], q[12], t[32], b[4];               /* "Eb", "maj7", "#11", "G": the root, the kind, what is added, the bass */
} smk_ch_t;
/* half steps; cost; field; 1: also without its fifth (2: then only over its own bass) */
static const struct { uint16_t m; uint8_t cost, field, open; } SMK_CH[] = {
    {145u, 0, 1, 0},   /* maj */
    {137u, 0, 2, 0},   /* min */
    {73u, 5, 4, 0},   /* dim */
    {273u, 10, 4, 0},   /* aug */
    {161u, 10, 3, 0},   /* sus4 */
    {133u, 12, 3, 0},   /* sus2 */
    {657u, 15, 8, 0},   /* 6 */
    {649u, 15, 9, 0},   /* m6 */
    {1169u, 10, 5, 1},   /* 7 */
    {2193u, 10, 6, 1},   /* maj7 */
    {1161u, 10, 7, 1},   /* m7 */
    {2185u, 14, 9, 0},   /* mmaj7 */
    {1097u, 12, 4, 0},   /* m7b5 */
    {585u, 10, 4, 0},   /* dim7 */
    {2121u, 30, 4, 0},   /* dimmaj7 */
    {1185u, 15, 3, 0},   /* 7sus4 */
    {149u, 10, 10, 0},   /* add9 */
    {141u, 12, 7, 0},   /* madd9 */
    {77u, 30, 4, 0},   /* dimadd9 */
    {165u, 32, 3, 0},   /* sus4add9 */
    {673u, 45, 3, 0},   /* 6sus4 */
    {661u, 20, 8, 0},   /* 69 */
    {1173u, 10, 5, 3},   /* 9 */
    {2197u, 10, 6, 3},   /* maj9 */
    {1165u, 10, 7, 3},   /* m9 */
    {1171u, 20, 5, 0},   /* 7b9 */
    {1297u, 20, 5, 0},   /* aug7 */
    {1189u, 22, 3, 0},   /* 9sus4 */
};
#define CHB(i) ((m >> (i)) & 1u)

static void ch_put(char *o, uint32_t cap, const char *s)
{
    uint32_t k = 0;
    while (o[k])
        k++;
    while (*s && k + 1u < cap)
        o[k++] = *s++;
    o[k] = 0;
}
/* the name by rule: kind to q, additions to t; how it feels to *field. Returns how far-fetched it is */
static uint32_t ch_rule(uint32_t m, char q[12], char t[32], uint8_t *field)
{
    uint32_t M3 = CHB(4), m3 = CHB(3) && !M3, p5 = CHB(7), b7 = CHB(10), M7 = CHB(11), sev = b7 | M7;
    uint32_t sus4 = !M3 && !m3 && CHB(5), sus2 = !M3 && !m3 && !sus4 && CHB(2), third = M3 | m3 | sus4 | sus2;
    uint32_t b5 = CHB(6) && !p5, s5 = CHB(8) && !p5 && !b5, dim = m3 && b5;
    uint32_t six = CHB(9), n9 = CHB(2) && !sus2, n11 = CHB(5) && !sus4, b13 = CHB(8) && !s5;
    const char *add = sev ? "" : "add";
    uint32_t c = 0;
    char u[12];
#define ADD(on, s, w) do { if (on) { ch_put(t, 32, add); ch_put(t, 32, s); c += (w) + (sev ? 0u : 8u); } } while (0)
    q[0] = t[0] = u[0] = 0;
    *field = dim ? SMF_DIM : sus4 | sus2 ? SMF_SUS : M7 && !b7 ? (m3 ? SMF_DEEP : SMF_SOFT) : b7 ? (m3 ? SMF_MIN7 : SMF_DOM) :
             six ? (m3 ? SMF_DEEP : SMF_SIX) : n9 ? (m3 ? SMF_MIN7 : SMF_NINE) : s5 && M3 ? SMF_DIM : m3 ? SMF_MIN : M3 ? SMF_MAJ : SMF_NONE;
    if (sev) {
        ch_put(u, 12, six ? "13" : n9 && n11 ? "11" : n9 ? "9" : "7");
        c += (six ? 2u : 0u) + (n9 && n11 && M3 && !six ? 10u : 0u);
        if (six | n9)
            n11 = 0;
        if (six && CHB(5) && !sus4)
            c += M3 ? 10u : 2u;
        n9 = six = 0;
    }
    if (dim && !b7) {                            /* diminished: its seventh is a sixth on the keys */
        ch_put(q, 12, M7 ? "dim(maj" : six ? "dim7" : "dim");
        if (M7) {
            ch_put(q, 12, u);
            ch_put(q, 12, ")");
        }
        six = 0;
        b5 = 0;
        c += M7 ? 12u : 3u;
    } else {
        ch_put(q, 12, m3 ? "m" : "");
        if (sev) {
            ch_put(q, 12, b7 ? "" : m3 ? "(maj" : "maj");
            ch_put(q, 12, u);
            ch_put(q, 12, !b7 && m3 ? ")" : "");
        } else if (six) {
            ch_put(q, 12, n9 ? "6/9" : "6");
            n9 = 0;
        } else if (s5 && M3) {
            ch_put(q, 12, "aug");
            s5 = 0;
        }
        ch_put(q, 12, sus4 ? "sus4" : sus2 ? "sus2" : "");
        c += sus4 ? 6u : sus2 ? (sev ? 38u : 13u) : 0u;
        if (!third) {
            if (m == 0x81u)
                ch_put(q, 12, "5");
            else if (m != 1u)
                ch_put(t, 32, "no3");
            c += 50u;
        }
    }
    c += 25u * ((CHB(1) & CHB(2)) + (CHB(2) & CHB(3) & CHB(4)));   /* (two kinds of ninth: a cluster) */
    c += 20u * (CHB(5) & CHB(6) & CHB(7) & (uint32_t)!M3);
    if (b5)
        ch_put(t, 32, q[0] ? "b5" : "(b5)"), c += 8u;
    if (s5)
        ch_put(t, 32, q[0] ? "#5" : "(#5)"), c += m3 ? 20u : 8u;
    ADD(CHB(1), "b9", M7 ? 15u : 6u);
    ADD(n9, "9", 0u);
    ADD(CHB(3) && M3, "#9", b7 ? 5u : 40u);
    if (n11)
        ch_put(t, 32, "add11"), c += M3 ? 18u : 10u;
    ADD(CHB(6) && p5, "#11", 4u);
    ADD(b13, "b13", m3 ? 25u : 7u);
    if (b7 && M7)
        ch_put(t, 32, "maj7"), c += 40u;
#undef ADD
    return c + (CHB(6) | CHB(7) | CHB(8) ? 0u : 10u);
}
static int ch_table(uint32_t m, int own)         /* its place in SMK_CH, -1; own: over its own bass */
{
    uint32_t i;
    for (i = 0; i < sizeof SMK_CH / sizeof SMK_CH[0]; i++)
        if (SMK_CH[i].m == m || (SMK_CH[i].open && (own || !(SMK_CH[i].open & 2u)) && (SMK_CH[i].m & ~0x80u) == m))
            return (int)i;
    return -1;
}
static uint32_t ch_from(uint32_t pcs, uint32_t root) { return ((pcs | pcs << 12) >> root) & 0xFFFu; }

/* ------------------------------------------------------------ how it is written --- */
static const uint8_t CH_LET[7] = {0, 2, 4, 5, 7, 9, 11};
static void ch_plain(uint32_t pc, int flat, char o[4])
{
    static const char S[12][3] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static const char B[12][3] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    o[0] = 0;
    ch_put(o, 4, flat ? B[pc % 12u] : S[pc % 12u]);
}
/* half step iv over a root written rn: its letter 0..6, its sign to *acc. A minor third over C is an E flat */
static uint32_t ch_spell(const char *rn, uint32_t m, uint32_t iv, int *acc)
{
    static const uint8_t STEP[12] = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6};
    uint32_t l = (uint32_t)(rn[0] - 'A' + 5) % 7u, st = STEP[iv];
    int d = CH_LET[l] + (rn[1] == '#') - (rn[1] == 'b') + (int)iv;
    if (iv == 8u && !CHB(7) && !CHB(6))          /* a raised fifth, */
        st = 4;
    if (iv == 9u && CHB(3) && !CHB(4) && CHB(6) && !CHB(7) && !CHB(10) && !CHB(11))   /* a diminished seventh, */
        st = 6;
    if (iv == 3u && CHB(4))                      /* a raised ninth, */
        st = 1;
    if (iv == 6u && CHB(7))                      /* and eleventh */
        st = 3;
    l = (l + st) % 7u;
    d = (d - CH_LET[l] + 24) % 12;
    *acc = d > 6 ? d - 12 : d;
    return l;
}
static int ch_hard(uint32_t l, int a) { return (a == 1 && (l == 2u || l == 6u)) || (a == -1 && (l == 0u || l == 3u)); }   /* (E#, Cb) */
static int ch_flat(uint32_t pc, uint32_t m)      /* the root better as a flat: fewer signs in the chord */
{
    char n[4];
    uint32_t c[2] = {0, 0}, f, i;
    if (!CHB(6) && !CHB(8))
        m |= 0x80u;                              /* (a fifth left out counts) */
    for (f = 0; f < 2u; f++) {
        ch_plain(pc, (int)f, n);
        for (i = 0; i < 12u; i++)
            if (CHB(i)) {
                int a;
                uint32_t l = ch_spell(n, m, i, &a);
                c[f] += a > 1 || a < -1 ? 4u : ch_hard(l, a) ? 3u : a != 0;
            }
    }
    return c[0] == c[1] ? pc != 6u && pc != 1u : c[1] < c[0];
}
/* note pc as this chord writes it (sp: a scale is on, its signs instead) */
static void smk_ch_note(const smk_ch_t *c, const cf_spell_t *sp, uint32_t pc, char o[4])
{
    int a;
    uint32_t iv = (pc + 24u - c->root) % 12u, l;
    if (sp) {
        cf_pc_name((int)pc, sp, o);
        return;
    }
    if (!((c->m >> iv) & 1u)) {                  /* (a bass from outside the chord) */
        ch_plain(pc, c->r[1] == 'b', o);
        return;
    }
    l = ch_spell(c->r, c->m, iv, &a);
    if (a > 1 || a < -1 || ch_hard(l, a)) {
        ch_plain(pc, 0, o);
        return;
    }
    o[0] = "CDEFGAB"[l];
    o[1] = a > 0 ? '#' : a < 0 ? 'b' : 0;
    o[2] = 0;
}
static void ch_write(smk_ch_t *c, const cf_spell_t *sp)
{
    uint8_t f;
    int i = ch_table(c->m, 1);
    ch_rule(c->m, c->q, c->t, &f);
    c->field = i >= 0 ? SMK_CH[i].field : f;
    if (sp)
        cf_pc_name(c->root, sp, c->r);
    else
        ch_plain(c->root, ch_flat(c->root, c->m), c->r);
    c->b[0] = 0;
    if (c->bass >= 0)
        smk_ch_note(c, sp, (uint32_t)c->bass, c->b);
}
/* the chord whose root is known */
static void smk_ch_known(uint32_t root, uint32_t m, int bass, const cf_spell_t *sp, smk_ch_t *c)
{
    c->root = (uint8_t)(root % 12u);
    c->m = (uint16_t)((m | m >> 12) & 0xFFFu) | 1u;
    c->bass = (int8_t)(bass >= 0 && (uint32_t)bass % 12u != c->root ? bass % 12 : -1);
    ch_write(c, sp);
}
/* the chord in a set of pitch classes, the lowest one bass; 0: none that says it well */
static int smk_ch_find(uint32_t pcs, uint32_t bass, const cf_spell_t *sp, smk_ch_t *c)
{
    uint32_t best = 0xFFFFu, i, n = 0, pass, w, low = bass;
    char q[12], t[32];
    uint8_t f;
    for (i = 0; i < 12u; i++)
        n += (pcs >> i) & 1u;
    if (n < 3u)
        return 0;
    for (pass = 0; pass < 2u && best == 0xFFFFu; pass++)   /* the usual ones first */
        for (i = 0; i < 24u; i++) {                         /* (12 .. : all but the bass, which is another chord's) */
            uint32_t r = (bass + i) % 12u, under = i > 11u, set = under ? pcs & ~(1u << low) : pcs, m = ch_from(set, r);
            int k;
            if (!(m & 1u) || (under && (!pass || n < 4u)))
                continue;
            if (!pass || under) {
                k = ch_table(m, r == low);
                if (k < 0 || (under && SMK_CH[k].m != m))
                    continue;
                w = SMK_CH[k].cost + (SMK_CH[k].m != m ? 20u : 0u) + (under ? 36u : r != low ? 30u : 0u);
            } else {
                if (n < 4u || (CHB(10) && CHB(11)) || (CHB(3) && CHB(4) && !CHB(10)) || !(m & 0x3Cu) || !(m & 0xDC0u))
                    continue;
                w = ch_rule(m, q, t, &f);
                if (w > 20u)                     /* (too far-fetched) */
                    continue;
                w += r != low ? 30u : 0u;
            }
            if (w < best) {
                best = w;
                c->root = (uint8_t)r;
                c->m = (uint16_t)m;
            }
        }
    if (best == 0xFFFFu)
        return 0;
    c->bass = (int8_t)(c->root != low ? (int)low : -1);
    ch_write(c, sp);
    return 1;
}
#undef CHB
