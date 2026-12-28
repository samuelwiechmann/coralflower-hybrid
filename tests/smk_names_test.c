/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors */
/* The chord names (firmware/src/cf_smkn.c). Every set of notes: the name read back by itself gives the notes again;
 * then chords written by hand. "all": prints every set over every bass, for a comparison with the teaching page. */
#include <stdio.h>
#include <string.h>
#include "cf_theory.h"
#include "cf_smkn.c"
static int bad;
static void full(const smk_ch_t *c, char *o) { sprintf(o, "%s%s%s%s%s", c->r, c->q, c->t, c->b[0] ? "/" : "", c->b); }
/* a name without its root and bass, read back: *must the half steps it says, *let those it lets be there or not */
static int readback(const char *s, unsigned *must, unsigned *let)
{
    static const struct { const char *w; unsigned on, off, may; } W[] = {   /* the longest first */
        {"dim(maj13)", 0x849, 0, 0x224}, {"dim(maj11)", 0x869, 0, 4}, {"dim(maj9)", 0x84D, 0, 0}, {"dim(maj7)", 0x849, 0, 0},
        {"dim7", 0x249, 0, 0}, {"dim", 0x49, 0, 0},
        {"m(maj13)", 0xA09, 0, 0xA4}, {"m(maj11)", 0x82D, 0, 0x80}, {"m(maj9)", 0x80D, 0, 0x80}, {"m(maj7)", 0x809, 0, 0x80},
        {"m13", 0x609, 0, 0xA4}, {"m11", 0x42D, 0, 0x80}, {"m9", 0x40D, 0, 0x80}, {"m7", 0x409, 0, 0x80}, {"m6/9", 0x20D, 0, 0x80}, {"m6", 0x209, 0, 0x80},
        {"maj13", 0xA11, 0, 0xA4}, {"maj11", 0x835, 0, 0x80}, {"maj9", 0x815, 0, 0x80}, {"maj7", 0x811, 0, 0x80}, {"m", 9, 0, 0x80},
        {"13", 0x611, 0, 0xA4}, {"11", 0x435, 0, 0x80}, {"9", 0x415, 0, 0x80}, {"7", 0x411, 0, 0x80}, {"6/9", 0x215, 0, 0x80}, {"6", 0x211, 0, 0x80},
        {"aug", 0x111, 0, 0}, {"5", 0x81, 0, 0}, {"", 0x11, 0, 0x80}};
    static const struct { const char *w; unsigned on, off, may; } T[] = {
        {"sus4", 0x20, 0x10, 0}, {"sus2", 4, 0x10, 0}, {"no3", 0, 0x18, 0}, {"(b5)", 0x40, 0, 0}, {"(#5)", 0x100, 0, 0}, {"b5", 0x40, 0, 0}, {"#5", 0x100, 0, 0},
        {"addb9", 2, 0, 0}, {"add#9", 8, 0, 0}, {"add9", 4, 0, 0}, {"add11", 0x20, 0, 0}, {"add#11", 0x40, 0, 0}, {"addb13", 0x100, 0, 0},
        {"b9", 2, 0, 0}, {"#9", 8, 0, 0}, {"#11", 0x40, 0, 0}, {"b13", 0x100, 0, 0}, {"maj7", 0x800, 0, 0}};
    unsigned i, on, may;
    for (i = 0; i < sizeof W / sizeof W[0] && strncmp(s, W[i].w, strlen(W[i].w)); i++)
        ;
    on = W[i].on, may = W[i].may, s += strlen(W[i].w);
    while (*s) {
        for (i = 0; i < sizeof T / sizeof T[0] && strncmp(s, T[i].w, strlen(T[i].w)); i++)
            ;
        if (i == sizeof T / sizeof T[0])
            return 0;
        on = (on & ~T[i].off) | T[i].on, s += strlen(T[i].w);
    }
    *must = on, *let = may;
    return 1;
}
static void set(const char *what, const char *notes, const char *want)   /* the notes low to high, "C E G" */
{
    static const int L[7] = {9, 11, 0, 2, 4, 5, 7};
    unsigned pcs = 0; int low = -1; char o[64] = "-"; smk_ch_t c;
    for (; *notes; notes++)
        if (*notes >= 'A' && *notes <= 'G') {
            int p = (L[*notes - 'A'] + (notes[1] == '#') - (notes[1] == 'b') + 12) % 12;
            pcs |= 1u << p; if (low < 0) low = p;
        }
    if (smk_ch_find(pcs, (unsigned)low, 0, &c)) full(&c, o);
    if (strcmp(o, want)) bad++, printf("FAIL %s: %s, not %s\n", what, o, want);
}
int main(int argc, char **argv __attribute__((unused)))
{
    unsigned m, r, b, n = 0, must, may, named = 0, four = 0; char o[64]; smk_ch_t c;
    if (argc > 1) {
        for (m = 1; m < 4096; m++) for (b = 0; b < 12; b++) if (m >> b & 1) {
            if (smk_ch_find(m, b, 0, &c)) { unsigned i; char x[4]; full(&c, o); printf("%u %u %s %u ", m, b, o, c.field); for (i = 0; i < 12; i++) if (c.m >> i & 1) smk_ch_note(&c, 0, c.root + i, x), printf("%s%s", i ? "," : "", x); puts(""); }
            else printf("%u %u - 0 -\n", m, b); }
        return 0;
    }
    for (m = 1; m < 4096; m += 2) for (r = 0; r < 12; r++) {      /* the pads' chords: every set over every root */
        smk_ch_known(r, m, (int)((r + 7) % 12), 0, &c);
        strcpy(o, c.q), strcat(o, c.t);
        if (m != 1 && (!readback(o, &must, &may) || (must & ~m) || (m & ~(must | may)))) if (bad++ < 20) printf("FAIL %03x is not %s\n", m, o);
        if (strlen(c.q) > 10 || strlen(c.t) > 31 || !c.b[0]) if (bad++ < 20) printf("FAIL %03x too long: %s|%s\n", m, c.q, c.t);
    }
    for (m = 1; m < 4096; m++) for (b = 0; b < 12; b++) if (m >> b & 1) {   /* a hand's: every set over every bass */
        int k = __builtin_popcount(m), have; unsigned long long mm;
        four += k > 3 && k < 7; if (!smk_ch_find(m, b, 0, &c)) continue;
        named += k > 3 && k < 7; n++;
        have = __builtin_popcount(c.m); mm = ((unsigned long long)c.m << c.root); mm = (mm | mm >> 12) & 4095; if (c.bass >= 0) mm |= 1u << c.bass;
        strcpy(o, c.q), strcat(o, c.t);
        if (mm != m || have < k - 1 || !readback(o, &must, &may) || (must & ~c.m) || (c.m & ~(must | may)) || (c.bass < 0) != (c.root == b)) if (bad++ < 20) printf("FAIL set %03x over %u: %s%s\n", m, b, c.r, o);
    }
    set("major", "C E G", "C"); set("inversion", "E G C", "C/E"); set("minor", "C Eb G", "Cm"); set("signs", "Eb G Bb", "Eb"); set("signs", "F# A# C#", "F#");
    set("dim", "B D F", "Bdim"); set("dim7", "B D F Ab", "Bdim7"); set("half dim", "B D F A", "Bm7b5"); set("aug", "C E G#", "Caug"); set("sus", "G C D", "Gsus4"); set("sus2", "C D G", "Csus2");
    set("6", "C E G A", "C6"); set("m7", "A C E G", "Am7"); set("m6", "C Eb G A", "Cm6"); set("mmaj7", "C Eb G B", "Cm(maj7)"); set("7sus", "G C D F", "G7sus4"); set("9sus", "G C D F A", "G9sus4");
    set("6/9", "C E G A D", "C6/9"); set("9", "C E G Bb D", "C9"); set("maj9", "C E G B D", "Cmaj9"); set("m9", "D F A C E", "Dm9"); set("add9", "C E G D", "Cadd9"); set("7b9", "G B D F Ab", "G7b9");
    set("7#9", "E G# B D G", "E7#9"); set("7#5", "C E G# Bb", "C7#5"); set("maj7#11", "C E G B F#", "Cmaj7#11"); set("maj9#11", "C E G B D F#", "Cmaj9#11"); set("7#11", "C E G Bb F#", "C7#11");
    set("11", "C Eb G Bb D F", "Cm11"); set("13", "C E Bb D A", "C13"); set("13", "C E G Bb D A", "C13"); set("m13", "D F A C E B", "Dm13"); set("maj13", "C E G B D A", "Cmaj13"); set("7b5", "C E Gb Bb", "C7b5");
    set("13b9", "G B F Ab E", "G13b9"); set("7#5#9", "C E G# Bb D#", "C7#5#9"); set("7b9b13", "G B D F Ab Eb", "G7b9b13"); set("shell", "C E B", "Cmaj7"); set("shell", "D C F", "Dm7"); set("slash", "F# C E G", "C/F#");
    set("slash", "C G B D", "G/C"); set("slash", "D C E G", "Cadd9/D"); set("7 over its seventh", "Bb C E G", "C7/Bb"); set("cluster", "C C# D", "-"); set("cluster", "C C# D D# E", "-"); set("cluster", "C C# D E G", "-"); set("all seven", "C D E F G A B", "Cmaj13"); set("two", "C G", "-"); set("add11", "C Eb G F", "Cm" "add11");
    set("m9 in an inversion", "F A C E G", "Fmaj9"); set("lydian over the third", "E G B C F#", "Cmaj7#11/E");
    printf("%u names; of the sets of 4 to 6 notes %u of %u have one\n%s\n", n, named, four, bad ? "SMK NAMES TEST FAILED" : "smk names test passed");
    return bad != 0;
}
