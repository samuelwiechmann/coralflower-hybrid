/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors */
/* The SMK-37's wheels (firmware/src/smk_wheels.h) on simulated readings: no effect at rest, wherever the modulation
 * wheel stands at power-on; full travel reaches the ends; noise and drift change nothing. */
#include <stdio.h>
#include <string.h>
#include "../firmware/src/smk_wheels.h"
static int bad;
static void check(const char *what, int ok) { printf("smk wheels: %-74s %s\n", what, ok ? "ok" : "FAIL"); bad += !ok; }
static uint32_t rs = 7;
static int noise(void) { rs = rs * 1664525u + 1013904223u; return (int)((rs >> 24) % 5u) - 2; }
static int moved;
static void hold(smk_wheels_t *w, int p, int m, int n)
{
    for (moved = 0; n--;) {
        smk_wheels_step(w, p + noise(), m + noise());
        moved |= w->bend != 0 || w->mod != 0;
    }
}
static void sweep(smk_wheels_t *w, int p0, int p1, int m0, int m1, int n)
{
    int i;
    for (i = 0; i <= n; i++)
        smk_wheels_step(w, p0 + (p1 - p0) * i / n, m0 + (m1 - m0) * i / n);
}
int main(void)
{
    smk_wheels_t w;
    int m, ok, last, i;
    memset(&w, 0, sizeof w);
    hold(&w, 535, 627, 40000);
    check("both at rest for a minute, noise of 2 counts: never a bend, never an effect", !moved);
    sweep(&w, 535, 640, 627, 627, 200);
    check("pitch wheel fully up: fully bent up", w.bend == 8191);
    sweep(&w, 640, 445, 627, 627, 200);
    check("fully down: fully bent down", w.bend == -8192);
    sweep(&w, 445, 537, 627, 627, 200);
    hold(&w, 537, 627, 100);
    check("let go, 2 counts off: no bend", !moved);
    sweep(&w, 535, 535, 627, 476, 300);
    check("modulation wheel fully up: 127", w.mod == 127);
    for (i = 0, ok = 1, last = 127; i <= 150; i++) {
        smk_wheels_step(&w, 535, 476 + i);
        ok &= w.mod <= last && last - w.mod < 4;
        last = w.mod;
    }
    check("down again: falls evenly, 0 before the end", ok && w.mod == 0);
    for (m = 474, ok = 1; m <= 629; m++) {
        memset(&w, 0, sizeof w);
        hold(&w, 535, m, 3000);
        ok &= !moved;
    }
    check("the modulation wheel anywhere at power-on (474 to 629): no effect until it moves", ok);
    memset(&w, 0, sizeof w);
    hold(&w, 535, 476, 100);
    sweep(&w, 535, 535, 476, 627, 200);
    ok = w.mod == 0;
    sweep(&w, 535, 535, 627, 476, 200);
    check("up at power-on, then down and up: 0, then 127", ok && w.mod == 127);
    memset(&w, 0, sizeof w);
    hold(&w, 640, 627, 500);
    ok = !moved;
    sweep(&w, 640, 535, 627, 627, 100);
    hold(&w, 535, 627, 300);
    hold(&w, 535, 627, 300);
    check("pitch wheel held at power-on for under 3 s: its rest found when let go", ok && !moved && w.mid > 530 && w.mid < 540);
    for (i = 0; i < 20; i++)
        hold(&w, 535 + i, 627, 1500);
    check("the rest drifts 20 counts over 48 s: no bend", !moved);
    printf("%s\n", bad ? "SMK WHEELS TEST FAILED" : "smk wheels test passed");
    return bad != 0;
}
