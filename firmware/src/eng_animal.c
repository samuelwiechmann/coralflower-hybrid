/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors; the ADPCM decoder after Felucca's eng_sample.c (Leo Kuroshita) */
/* PET: cats and dogs. Recorded calls (tools/smk37/gen_animals.py), IMA ADPCM. A key plays a call at the
 * key's pitch, an octave up, where the calls lie; notes from 112 up are the eight drum pads (the FM-1: eight black keys, cf_pet.c), each its own call as it
 * was recorded. A call sounds to its end, however short the key. P_E0: 0 CAT, 1 DOG; the next: 0 the keys' own calls, 1..8 the call of that pad, the one hit last (cf_smk.c). In the slot of SAMPLE (4).
 * P_E0 2: the recorded grand piano, below. */
#include "smk_animals.h"
#include "smk_piano.h"
#define AN_PAD0 112u
#if BOARD_SMK37
#define AN_UP 12
#else
#define AN_UP 24                                 /* (the FM-1's keys sound an octave under their print: cf_chord.h CF_OCT_BASE) */
#endif
enum { AN_MEOW, AN_TINY = 6, AN_TINY_HI, AN_TRILL1, AN_TRILL2, AN_TRILL3, AN_TRILL4, AN_OLD3, AN_OLD4, AN_OLD6, AN_PURR,
       AN_LARGE, AN_SINGLE, AN_SMALL, AN_HOWL, AN_GROWL, AN_COLLIE };
/* the call of a key (the note AN_UP higher, where the calls lie): always the same one. The cat: one short meow, made for
 * every sixth note, so that no key plays it much faster or slower. The dogs: from the large one to the tiny one */
static uint32_t an_key(uint32_t dog, uint32_t n)
{
    if (!dog)
        return AN_MEOW + (n < 65u ? 0u : n > 88u ? 5u : (n - 59u) / 6u);
    return n < 69u ? AN_LARGE : n < 73u ? AN_SINGLE : n < 78u ? AN_SMALL : n < 87u ? AN_TINY : AN_TINY_HI;
}
static const uint8_t AN_PAD[2][8] = {
    {AN_TRILL1, AN_TRILL2, AN_TRILL3, AN_TRILL4, AN_OLD3, AN_OLD6, AN_OLD4, AN_PURR},
    {AN_LARGE, AN_SINGLE, AN_COLLIE, AN_SMALL, AN_HOWL, AN_GROWL, AN_TRILL1, AN_MEOW + 3}};
static const int16_t AN_STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
    4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767};
static const int8_t AN_IDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

/* a voice: ph[0] the place (samples), ph[1] its fraction Q16; s[0] predictor, s[1] step index, s[2], s[3] the last two
 * samples, s[4] the call, s[5] its shift in 1/16 semitones, s[6] 1 = over, s[7] the velocity's gain Q15 */
static void pn_note_on(voice_t *v);
static void an_note_on(track_t *t, voice_t *v)
{
    if (t->p[P_E0] == 2) {
        pn_note_on(v);
        return;
    }
    uint32_t dog = (uint32_t)t->p[P_E0] & 1u, k;
    if (v->note >= AN_PAD0) {
        k = AN_PAD[dog][(v->note - AN_PAD0) & 7u];
        v->s[5] = 0;
    } else {
        uint32_t pad = (uint32_t)t->p[P_E0 + 1];
        k = pad ? AN_PAD[dog][(pad - 1u) & 7u] : an_key(dog, v->note + (uint32_t)AN_UP);
        v->s[5] = (v->note + AN_UP) * 16 - AN_SMP[k].root16;
    }
    v->s[4] = (int32_t)k;
    v->ph[0] = v->ph[1] = 0;
    v->s[0] = v->s[1] = v->s[2] = v->s[3] = v->s[6] = 0;
    v->s[7] = 6000 + v->vel * 210;               /* (soft touch: a third) */
}
static uint32_t an_ratio(int32_t d16)            /* 2^(d16/192), Q16; d16 -768 .. 576 */
{
    uint32_t u = (uint32_t)(d16 + 1920), oct = u / 192u;
    uint32_t r = pitch_inc(1600 + u % 192u) / (pitch_inc(1600) >> 16);
    return oct >= 10u ? r << (oct - 10u) : r >> (10u - oct);
}
static int32_t an_next(const an_smp_t *z, voice_t *v)
{
    uint32_t pos = v->ph[0]++, b = AN_DATA[z->off + (pos >> 1)], code = (pos & 1u) ? b >> 4 : b & 15u;
    int32_t step = AN_STEP[v->s[1]], d = step >> 3;
    if (code & 4u)
        d += step;
    if (code & 2u)
        d += step >> 1;
    if (code & 1u)
        d += step >> 2;
    v->s[0] = clamp(v->s[0] + ((code & 8u) ? -d : d), -32768, 32767);
    v->s[1] = clamp(v->s[1] + AN_IDX[code & 7u], 0, 88);
    return v->s[0];
}
/* ---- the piano: the start of the nearest of seven notes as recorded, then two tables of its overtones (the lowest, and
 * the rest, which run a little sharp as a real string's do), each between the two nearest of four moments. ph[0] the
 * place, ph[1] its fraction Q16, ph[2] table 1's phase; s[0] the predictor and (<< 16) the sample before, s[1] the step
 * index, s[2] samples since the tables began, s[3] table 2's phase, s[4] the note, s[5] the low-pass, s[6] 1 = over,
 * s[7] the velocity's gain Q15 and (<< 16) the damper's Q15 */
#if CORAL_FM1                                    /* a voice knows by itself what it is, for the sound can change under it: s[4] < 0 a piano's */
#define PN_VOICE(t, v) ((v)->s[4] < 0)
#define PN_OF(x) (~(x))
#else
#define PN_VOICE(t, v) ((t)->p[P_E0] == 2)
#define PN_OF(x) (x)
#endif
static void pn_note_on(voice_t *v)
{
    int32_t k = ((int32_t)v->note - 45) / 6;
    v->s[4] = PN_OF(v->note < 51 ? 0 : k > 6 ? 6 : k);
    v->ph[0] = v->ph[1] = v->ph[2] = 0;
    v->s[0] = v->s[1] = v->s[2] = v->s[3] = v->s[5] = v->s[6] = 0;
    v->s[7] = (32767 << 16) | (2500 + ((v->vel * v->vel * 15) >> 3));   /* (soft touch: 18 dB down) */
}
static int32_t pn_pow2(uint32_t e)               /* 2^-e, e Q12, as Q15 */
{
    uint32_t f = e & 4095u, g = (f * f) >> 12;
    int32_t r = 32767 - (int32_t)((f * 22713u) >> 12) + (int32_t)((g * 7871u) >> 12) - (int32_t)((((g * f) >> 12) * 1537u) >> 12);
    return (e >>= 12) > 15u ? 0 : r >> e;
}
static uint32_t pn_seg(uint32_t t) { return t < PN_AT[1] ? 0 : t < PN_AT[2] ? 1u : 2u; }
static int32_t pn_level(const pn_note_t *z, uint32_t h, uint32_t t)   /* table h's level t samples after the start, Q15 */
{
    uint32_t j = pn_seg(t), d = PN_AT[j + 1] - PN_AT[j];
    return pn_pow2(z->lev[j][h] + (uint32_t)(((uint64_t)(t - PN_AT[j]) * (uint32_t)(z->lev[j + 1][h] - z->lev[j][h])) / d));
}
static inline int32_t pn_tab(const int8_t *a, const int8_t *b, uint32_t ph, uint32_t lg, int32_t mix)
{
    uint32_t i = ph >> (32u - lg), k = (i + 1u) & ((1u << lg) - 1u);
    int32_t f = (int32_t)((ph << lg) >> 24), x = a[i] * (256 - f) + a[k] * f, y = b[i] * (256 - f) + b[k] * f;
    return x + (((y - x) * mix) >> 15);
}
static void pn_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const pn_note_t *z = &PN_NOTE[PN_OF(v->s[4])];
    uint32_t i, inc = (uint32_t)(((uint64_t)m->inc * z->k) >> 24), inc2 = m->inc + (uint32_t)(((uint64_t)m->inc * z->stretch) >> 16);
    uint32_t frac = v->ph[1], pos = v->ph[0], end = z->n - 1u, x0 = z->n - PN_FADE, lg = z->log2;
    int32_t pred = (int16_t)v->s[0], old = v->s[0] >> 16, idx = v->s[1], lp = v->s[5], vel = v->s[7] & 0xFFFF, damp = v->s[7] >> 16, d1 = damp;
    int32_t cut = 3500 + ((v->vel * v->vel * 29) >> 4), la = 0, lb = 0, ha = 0, hb = 0, mix = 0;   /* (soft touch: darker) */
    const int8_t *T = PN_TAB + z->tab, *U = T;
    if (v->s[6])
        return;
    if (!v->gate) {                              /* the damper: Release, from about 60 ms */
        int32_t ms = 24 + ((t->p[P_REL] * t->p[P_REL]) >> 3);
        d1 = damp - (damp * (int32_t)(n * 1000u / 441u)) / (ms * 100) - 1;
        d1 = d1 < 0 ? 0 : d1;
    }
    if (pos >= x0) {
        uint32_t s = (uint32_t)v->s[2], j = pn_seg(s);
        T += j * (128u + (1u << lg));
        U = T + 128u + (1u << lg);
        mix = s >= PN_AT[3] ? 32767 : (int32_t)(((uint64_t)(s - PN_AT[j]) << 15) / (PN_AT[j + 1] - PN_AT[j]));
        la = pn_level(z, 0, s);
        lb = pn_level(z, 0, s + n);
        if (v->note < 98u) {                     /* (above, table 2 would fold back) */
            ha = pn_level(z, 1, s);
            hb = pn_level(z, 1, s + n);
        }
        v->s[2] = (int32_t)(s + n);
    }
    for (i = 0; i < n; i++) {
        int32_t y = 0, w = pos < x0 ? 0 : pos >= end ? 32768 : (int32_t)((pos - x0) * (32768u / PN_FADE));
        if (pos < end) {
            for (frac += inc; frac >= 65536u && pos < end; frac -= 65536u, pos++) {
                uint32_t b = PN_START[z->off + (pos >> 1)], code = (pos & 1u) ? b >> 4 : b & 15u;
                int32_t step = AN_STEP[idx], d = step >> 3;
                d += (code & 4u ? step : 0) + (code & 2u ? step >> 1 : 0) + (code & 1u ? step >> 2 : 0);
                old = pred;
                pred = clamp(pred + ((code & 8u) ? -d : d), -32768, 32767);
                idx = clamp(idx + AN_IDX[code & 7u], 0, 88);
            }
            frac &= 65535u;
            y = old + (((pred - old) * (int32_t)(frac >> 1)) >> 15);
            y = (int32_t)(((int64_t)y * (32768 - w)) >> 15);
        }
        if (w && la) {
            int32_t a = la + ((lb - la) * (int32_t)i) / (int32_t)n, h = ha + ((hb - ha) * (int32_t)i) / (int32_t)n, q;
            q = (pn_tab(T, U, v->ph[2], 7, mix) * a + pn_tab(T + 128, U + 128, (uint32_t)v->s[3], lg, mix) * h) >> 15;
            y += (int32_t)(((int64_t)q * w) >> 15);
        }
        if (w || pos >= x0) {
            v->ph[2] += m->inc;
            v->s[3] = (int32_t)((uint32_t)v->s[3] + inc2);
        }
        lp += (int32_t)(((int64_t)(y - lp) * cut) >> 15);
        y = mulq15(clamp((lp * (int32_t)z->gain) >> 12, -65535, 65535) >> 1, mulq15(vel, damp + ((d1 - damp) * (int32_t)i) / (int32_t)n));
        out[i] += voice_amp(y, m, i) * 7;        /* (as loud as the RHODES) */
    }
    v->ph[0] = pos;
    v->ph[1] = frac;
    v->s[0] = (int32_t)((uint32_t)old << 16) | (pred & 0xFFFF);
    v->s[1] = idx;
    v->s[5] = lp;
    v->s[7] = (d1 << 16) | vel;
    if (d1 < 24 || (pos >= end && !lb))
        v->s[6] = 1;
}
static void an_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    if (PN_VOICE(t, v)) {
        pn_render(t, v, out, n, m);
        return;
    }
    {
    const an_smp_t *z = &AN_SMP[v->s[4]];
    uint32_t i, frac = v->ph[1];
    uint32_t inc = (an_ratio(clamp(m->pitch16 - v->pitch16 + v->s[5], -768, 480)) >> 8) * (z->rate >> 8);
    (void)t;
    if (v->s[6])
        return;
    for (i = 0; i < n; i++) {
        for (frac += inc; frac >= 65536u; frac -= 65536u) {
            v->s[2] = v->s[3];
            if (v->ph[0] >= z->n) {
                v->s[6] = 1;                     /* (done(): the voice ends at the next block; the files end in silence) */
                v->ph[1] = 0;
                return;
            }
            v->s[3] = an_next(z, v);
        }
        {
            int32_t s = v->s[2] + (((v->s[3] - v->s[2]) * (int32_t)(frac >> 1)) >> 15);
            out[i] += (voice_amp(mulq15(s, v->s[7]), m, i) * 45) >> 5;   /* (+3 dB: as loud as the other sounds) */
        }
    }
    v->ph[1] = frac;
    }
}
static int an_done(track_t *t, voice_t *v) { (void)t; return v->s[6] != 0; }
static int an_endless(const track_t *t, const voice_t *v) { (void)t; (void)v; return !PN_VOICE(t, v); }   /* (PATCH ends a call) */
static const char *const AN_NAMES[] = {"CAT", "DOG", "PIANO", 0};
#define AN_NONE {"-", F_INT, 0, 0, 0, 0, 0}
static const preset_t AN_PRESETS[] = {
    {"GRAND PIANO", {2}, {0, 0, 127, 16}, 0, 0, FX(0, 0, 0, 35), 0},
    {"CAT", {0}, {0, 0, 127, 0}, 0, 0, FX(0, 0, 0, 25), 0},
    {"DOG", {1}, {0, 0, 127, 0}, 0, 0, FX(0, 0, 0, 25), 0},
};
static const engine_t ENG_ANIMAL = {
    .name = "PET",
    .page_title = {"PET", "-"},
    .edit = {{"PET", F_ENUM, 0, 2, 0, AN_NAMES, 0}, {"PAD", F_INT, 0, 8, 0, 0, 0}, AN_NONE, AN_NONE, AN_NONE, AN_NONE, AN_NONE, AN_NONE},
    .presets = AN_PRESETS,
    .npresets = NELEM(AN_PRESETS),
    .note_on = an_note_on,
    .render = an_render,
    .knob = {P_E0, P_ATK, P_REL, P_REL},
    .sampled = 1,
    .ownenv = 1,
    .done = an_done,
    .endless = an_endless,
};
