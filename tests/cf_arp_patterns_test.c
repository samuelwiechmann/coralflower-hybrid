/* SPDX-License-Identifier: GPL-3.0-only */
#include "../tools/emu/web/emu_web.c"
#include <assert.h>

static void check_pedal(void)
{
    const uint8_t notes[] = {60, 64, 67, 71};
    const uint8_t line[] = {60, 64, 60, 67, 60, 71, 60, 67};
    for (unsigned i = 0; i < sizeof line; i++)
        assert(notes[cfa_pedal_k(i, sizeof notes)] == line[i]);
}

/* Exercise physical-key and audio event queues together, including held Side changes. */
static void check_motif(void)
{
    web_boot();
    web_step(1900);
    cs.arp_keep = cu.arp_on = 1;
    cs.arp.mode = CF_ARP_MOTIF;
    cs.arp.rate = 0;
    cs.chord.algo = CF_ALG_SIDE;
    cs.chord.quantize = CF_Q_OFF;
    cf_send_config();
    web_step(80);
    unsigned chord = (1u << 7) | (1u << 1);
    web_keys(chord);
    web_step(150);
    assert(cfa.n >= 3 && cfa.idx == 1);
    uint8_t phrase[8];
    memcpy(phrase, cfa.motif, sizeof phrase);
    uint8_t third = cfa.note[1];
    web_keys(chord | (1u << 3));
    web_step(100);
    assert(cfa.idx == 1 && cfa.note[1] == third - 1);
    assert(!memcmp(phrase, cfa.motif, sizeof phrase));
    uint8_t strike = 0;
    unsigned rests = 0;
    for (unsigned i = 0; i < 8; i++) {
        int note = cfa_pick(i, &strike);
        assert(note == cfa_pick(i + 8, &strike));
        rests += note < 0;
    }
    assert(rests && rests < 8);
    web_keys(0);
    web_step(100);
    web_keys(chord);
    web_step(150);
    assert(cfa.idx == 1 && memcmp(phrase, cfa.motif, sizeof phrase));
    web_keys(0);
    web_step(100);
}

/* Use the public MIDI output to check simultaneous attacks and releases. */
static void check_stabs(void)
{
    cs.arp.mode = CF_ARP_STABS;
    cs.arp.oct = 1;
    cf_send_config();
    web_step(80);
    web_keys((1u << 7) | (1u << 1));
    web_step(150);
    assert(cfa.n >= 3);
    while (web_midi_out_take()) {}
    for (unsigned step = 1; step <= 8; step++) {
        cfa_step();
        unsigned ons = 0, offs = 0, packet;
        while ((packet = web_midi_out_take())) {
            unsigned status = (packet >> 12) & 15;
            ons += status == 9;
            offs += status == 8;
        }
        assert(ons == ((step == 3 || step == 6 || step == 8) ? cfa.n : 0));
        assert(offs == ((step == 1 || step == 4 || step == 7) ? cfa.n : 0));
    }
    web_keys(0);
    web_step(150);
    assert(!cfa.n);
}

int main(void)
{
    check_pedal();
    check_motif();
    check_stabs();
    puts("Pedal contour, Motif repetition, rests, release and held reharmonization passed");
}
