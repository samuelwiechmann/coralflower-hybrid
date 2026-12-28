/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors */
/* MIDI out over USB that never leaves a note hanging and never makes the player wait (the SMK-37's; usb.c includes it
 * after its rings, the FM-1 keeps its own midi_out_event).
 *
 *   A note's on is remembered per channel (tx_on). Its off always gets through: with no room in the ring, or with a
 *   host that does not read, it is remembered (tx_due) and sent as soon as there is room. An off with no on before it
 *   is not sent.
 *   A host that has taken nothing for TX_STALL_MS (no program has the port open): what waits is thrown away, so a
 *   program that opens the port later gets no old notes. Then nothing but one probe waits, until the host takes it.
 *   tx_fresh says so once: the panel tells the program where everything is (cf_smkp.c).
 *   What went out in the last TX_ECHO_MS is known (tx_echo): music software that sends it straight back plays nothing.
 *
 * midi_out_event, tx_all_off: from the audio ISR, or with the interrupts off. tx_poll: the main loop. */
#define TX_STALL_MS 500u
#define TX_ECHO_MS 120u
#define TX_NECHO 64u                             /* a power of two */
#define TX_KEEP 32u                              /* room in the ring kept for offs */
#if FELUCCA_OTA
#define TX_SX() so_r                             /* (a SysEx on its way goes first: the notes wait, the host reads) */
#else
#define TX_SX() 0u
#endif
#define TX_PROBE 0x0003BD0Bu                     /* channel 14, CC 3: the mode (cf_smkp.c), its value by tx_mode */
static uint32_t tx_on[16][4] __attribute__((section(".pool")));
static uint32_t tx_due[16][4] __attribute__((section(".pool")));
static struct { uint32_t pkt, ms; } tx_eq[TX_NECHO] __attribute__((section(".pool")));
static uint32_t tx_eq_w;
static volatile uint8_t tx_any, tx_stall, tx_fresh;
static uint8_t tx_mode;
static uint32_t tx_lost;                         /* (diagnostics: events not sent) */

static uint32_t tx_room(void) { return MIDI_OUT_QUEUE_SIZE - (mo_w - mo_r); }
static void tx_put(uint32_t pkt)
{
    midi_out_q[mo_w % MIDI_OUT_QUEUE_SIZE] = pkt;
    RING_PUBLISH();
    mo_w++;
}
static void midi_out_event(uint32_t pkt)
{
    uint32_t st = (pkt >> 12) & 15u, ch = (pkt >> 8) & 15u, n = (pkt >> 16) & 127u, bit = 1u << (n & 31u);
    uint32_t *on = &tx_on[ch][n >> 5], *due = &tx_due[ch][n >> 5];
    if (!usb.config)
        return;
    if (st == 8u || (st == 9u && !(pkt >> 24))) {
        if (!(*on & bit))
            return;
        *on &= ~bit;
        if (tx_stall || !tx_room()) {
            *due |= bit;
            tx_any = 1;
            return;
        }
        tx_put(pkt);
        return;
    }
    if (tx_stall || tx_room() <= TX_KEEP) {
        tx_lost++;
        return;
    }
    if (st == 9u) {
        if (*due & bit) {                        /* (its last off first) */
            *due &= ~bit;
            tx_put(0x08u | (0x80u | ch) << 8 | n << 16);
        }
        *on |= bit;
    }
    tx_put(pkt);
    if (st != 15u) {
        tx_eq[tx_eq_w % TX_NECHO].pkt = pkt;
        tx_eq[tx_eq_w++ % TX_NECHO].ms = fm1_ms;
    }
}
/* 1: this is what we sent a moment ago, come back. A note by its number (its velocity may have been changed) */
static int tx_echo(uint32_t pkt, uint32_t ms)
{
    uint32_t i, m = ((pkt >> 12) & 15u) == 9u ? 0x007FFF00u : 0x7F7FFF00u;
    if (((pkt >> 12) & 15u) == 8u)
        return 0;                                /* (an off with no on does nothing) */
    for (i = 0; i < TX_NECHO; i++)
        if (tx_eq[i].pkt && !((tx_eq[i].pkt ^ pkt) & m) && ms - tx_eq[i].ms <= TX_ECHO_MS) {
            tx_eq[i].pkt = 0;
            return 1;
        }
    return 0;
}
static void tx_flush(void)                       /* the offs that waited */
{
    uint32_t ch, w;
    if (!tx_any || tx_stall)
        return;
    for (ch = 0; ch < 16u; ch++)
        for (w = 0; w < 4u; w++)
            while (tx_due[ch][w]) {
                uint32_t b = (uint32_t)__builtin_ctz(tx_due[ch][w]);
                if (!tx_room())
                    return;
                tx_due[ch][w] &= tx_due[ch][w] - 1u;
                tx_put(0x08u | (0x80u | ch) << 8 | (w * 32u + b) << 16);
            }
    tx_any = 0;
}
static void tx_all_off(uint32_t channels)        /* bit c: every note on channel c ends for the host */
{
    uint32_t ch, w;
    for (ch = 0; ch < 16u; ch++)
        if ((channels >> ch) & 1u)
            for (w = 0; w < 4u; w++)
                if (tx_on[ch][w]) {
                    tx_due[ch][w] |= tx_on[ch][w];
                    tx_on[ch][w] = 0;
                    tx_any = 1;
                }
    tx_flush();
}
static void tx_discard(void)                     /* what waits in the ring is not sent; its notes get an off later */
{
    for (; mo_r != mo_w; mo_r++) {
        uint32_t p = midi_out_q[mo_r % MIDI_OUT_QUEUE_SIZE], st = (p >> 12) & 15u, n = (p >> 16) & 127u;
        if (st == 8u || st == 9u) {
            tx_due[(p >> 8) & 15u][n >> 5] |= 1u << (n & 31u);
            tx_any = 1;
        }
        tx_lost++;
    }
}
static void tx_poll(uint32_t now)                /* every frame, the interrupts off */
{
    static uint32_t r, so, t, resets;
    if (!usb.config || usb.resets != resets) {   /* no host, or another: it knows of no note */
        resets = usb.resets;
        memset(tx_on, 0, sizeof tx_on);
        memset(tx_due, 0, sizeof tx_due);
        mo_r = mo_w;
        tx_any = tx_stall = 0;
        tx_fresh = 1;
        t = now;
        return;
    }
    if (mo_r != r || TX_SX() != so || mo_r == mo_w) {
        if (tx_stall && mo_r == mo_w) {          /* (the probe was taken) */
            tx_stall = 0;
            tx_fresh = 1;
        }
        r = mo_r;
        so = TX_SX();
        t = now;
    } else if (!tx_stall && now - t >= TX_STALL_MS) {
        tx_discard();
        tx_stall = 1;
        tx_put(TX_PROBE | (uint32_t)tx_mode << 24);
        r = mo_r;
    }
    tx_flush();
}
