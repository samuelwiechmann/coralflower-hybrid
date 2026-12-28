/* SPDX-License-Identifier: GPL-3.0-only */
#include "../tools/emu/web/emu_web.c"
#include <assert.h>

int main(void)
{
    web_boot();
    web_step(1900);
    cu.scr = SCR_GLO;
    cu.page[SCR_GLO] = 6;
    ui_knob_turn(0, 1);
    ui_knob_turn(1, 1);
    cs.arp.mode = CF_ARP_PEDAL;
    cs.arp.rate = 0; /* A whole-note step leaves time to adjust voicing. */
    cs.arp_keep = cu.arp_on = 1;
    cs.chord.quantize = CF_Q_BASIC;
    cf_send_config();
    web_step(80);
    cu.scr = SCR_HOME;
    web_keys((1u << 20) | (1u << 7));
    web_step(80);
    assert(cfa.n >= 3 && cfa.idx == 1);
    assert(cfc.centered && (cf_voicing_flags & CF_VOICE_SLIDE));
    uint8_t first = cfa.note[0], steps = cfa.steps;
    ui_knob_turn(3, 1);
    web_step(30);
    assert(cfa.note[0] != first && cfa.idx == 1 && cfa.steps == steps);
    ui_knob_turn(3, -1);
    web_step(100);
    assert(cfa.note[0] == first && cfa.steps == steps);
    int scale = cs.chord.scale;
    ui_knob_turn(2, scale ? -1 : 1);
    assert(cs.chord.scale != scale && !cf_voicing_steps);
    web_keys(0);
    web_step(100);
    assert(!cfa.n);
    cf_chord_t model;
    cf_chord_init(&model, &cs.chord);
    model.centered = 1;
    cf_chord_key(&model, 20, 1);
    cf_chord_key(&model, CF_KEY_EXT + 48, 1);
    cf_chord_out_t low = model.out;
    cf_chord_key(&model, CF_KEY_EXT + 48, 0);
    cf_chord_key(&model, CF_KEY_EXT + 84, 1);
    assert(low.n >= 3 && model.out.n == low.n && !memcmp(low.note, model.out.note, low.n));
    /* Hold C well beyond the input gather window. Change C major to C minor
     * and back, with RETRIG Wait and the patch's glide knob at zero. */
    cs.chord.algo = CF_ALG_SIDE;
    cs.chord.quantize = CF_Q_OFF;
    cs.seq_hint = CF_VOICE_SLIDE;
    cs.retrig = CF_RT_WAIT;
    cs.arp_keep = cu.arp_on = 0;
    cf_send_config();
    web_step(100);
    unsigned major = (1u << 1) | (1u << 7);
    web_keys(major);
    web_step(200);
    unsigned major_third = cf_sn.out.root_note + 4;
    voice_t *third = trk_voice_of(&trk[0], major_third);
    assert(third);
    web_keys(major | (1u << 3));
    web_step(35);
    assert(cf_sn.out.note[1] == major_third - 1 && trk_voice_of(&trk[0], major_third - 1) == third);
    web_keys(major);
    web_step(150);
    assert(cf_sn.out.note[1] == major_third && trk_voice_of(&trk[0], major_third) == third);
    web_keys(0);
    web_step(150);
    assert(!cfp.n && !cf_sn.out.sounding);
    puts("Centered register, live scale and held arp voicing and Side chord glide passed");
}
