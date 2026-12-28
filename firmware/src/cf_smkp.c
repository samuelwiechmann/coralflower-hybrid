/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors */
/* The panel over USB MIDI (MIDI.md has every number). Included by cf_smk.c, main loop only; smk_tx.c sends.
 *
 *   Playing          the player's own notes go out on the channels of GLOBE (cf_play.c: chords 1, bass 2, layer 3,
 *                    drums 10). Beside them this sends what the hands do: the keys, buttons, knobs, faders, wheels
 *                    and the pedal on channel 14, the pads on 13. GLOBE's MIDI OUT switches both.
 *   Controller (BT)  the same controls with the same numbers on channel 1, the pads on 10, and nothing else.
 *
 * A control held while the mode changes ends on the channel it began on, and does nothing more until it is let go. */
enum { PNL_KEYS = 13, PNL_PADS = 12, CTL_KEYS = 0, CTL_PADS = 9,
       PNL_CC_MODE = 3, PNL_CC_KNOB = 20, PNL_CC_FADER = 28, PNL_CC_BTN = 102, PNL_PAD_NOTE = 36 };
#define PNL_LV 9u
static struct {
    uint8_t key[FM1_NKEY];                       /* the note each key began (+ 1) */
    uint8_t press[SMK_NPAD];                     /* the pressure sent last */
    uint16_t pads;                               /* the pads whose note is on */
    uint32_t btn, mute;                          /* the buttons said to be down; the ones that wait to be let go */
    struct { uint8_t ch; uint16_t v; } lv[PNL_LV];   /* the wheels and the pedal, as sent last (pnl_levels) */
    uint32_t lv_ms, press_ms;
    int8_t oct;                                  /* the controller: OCTAVE */
    uint8_t knob[FM1_NENC];                      /* .. each knob's value */
    uint32_t knob_ms[FM1_NENC];
    struct { const char *what; uint8_t n, cc, ch, num, val; } last;   /* .. sent last (cf_smkv.c smk_ctl_draw) */
    uint8_t mode_due;
} pnl;

static uint32_t pnl_ch(int pads) { return pnl_ctl ? (pads ? CTL_PADS : CTL_KEYS) : pads ? PNL_PADS : PNL_KEYS; }
static int pnl_room(void) { return usb.config && !tx_stall && tx_room() > TX_KEEP + 16u; }
static void pnl_tx(uint32_t st, uint32_t ch, uint32_t d1, uint32_t d2)
{
    if (!pnl_ctl && !cs.midi_out && st != 0x80u)
        return;
    fm1_irq_off();
    midi_out_event((st >> 4) | (st | ch) << 8 | (d1 & 0x7Fu) << 16 | (d2 & 0x7Fu) << 24);
    fm1_irq_on();
}
static void pnl_said(const char *what, uint32_t n, int cc, int pads, uint32_t num, uint32_t val)
{
    pnl.last.what = what;
    pnl.last.n = (uint8_t)n;
    pnl.last.cc = (uint8_t)cc;
    pnl.last.ch = (uint8_t)pnl_ch(pads);
    pnl.last.num = (uint8_t)num;
    pnl.last.val = (uint8_t)val;
}
static void pnl_key(uint32_t k, uint32_t vel)    /* key 0..36 down (vel) or up (0) */
{
    if (k >= FM1_NKEY)
        return;
    if (pnl.key[k]) {
        pnl_tx(0x80u, pnl_ch(0), pnl.key[k] - 1u, 0);
        pnl.key[k] = 0;
    }
    if (vel) {
        uint32_t n = (uint32_t)clampi(48 + (int)k + (pnl_ctl ? 12 * pnl.oct : 0), 0, 127);
        pnl.key[k] = (uint8_t)(n + 1u);
        pnl_tx(0x90u, pnl_ch(0), n, vel > 127u ? 127u : vel);
        pnl_said("Key", 0, 0, 0, n, vel);
    }
}
static uint32_t pnl_pad_note(uint32_t p) { return PNL_PAD_NOTE + (p < 8u ? p + 8u : p - 8u); }   /* 36 lower left */
static void pnl_pad(uint32_t p, uint32_t vel)
{
    if ((pnl.pads >> p) & 1u)
        pnl_tx(0x80u, pnl_ch(1), pnl_pad_note(p), 0);
    pnl.pads &= (uint16_t)~(1u << p);
    if (vel) {
        pnl.pads |= (uint16_t)(1u << p);
        pnl.press[p] = 0;
        pnl_tx(0x90u, pnl_ch(1), pnl_pad_note(p), vel);
        pnl_said("Pad", p + 1u, 0, 1, pnl_pad_note(p), vel);
    }
}
static void pnl_knob(uint32_t e, int d)          /* knob K(e + 1) turned d clicks: playing, the turn; else a value */
{
    int s = 1;
    if (!pnl_ctl) {
        pnl_tx(0xB0u, PNL_KEYS, PNL_CC_KNOB + e, (uint32_t)clampi(64 + d, 1, 127));
        return;
    }
    if (cu.now - pnl.knob_ms[e] < 40u)           /* (turned fast: larger steps) */
        s = 3;
    pnl.knob_ms[e] = cu.now;
    pnl.knob[e] = (uint8_t)clampi(pnl.knob[e] + d * s, 0, 127);
    pnl_tx(0xB0u, CTL_KEYS, PNL_CC_KNOB + e, pnl.knob[e]);
    pnl_said("K", e + 1u, 1, 0, PNL_CC_KNOB + e, pnl.knob[e]);
}
static int32_t smk_enc_take(uint32_t e)          /* fm1_enc_take, and it goes out */
{
    int32_t d = fm1_enc_take(e);
    if (d)
        pnl_knob(e, d);
    return d;
}
static void pnl_fader(uint32_t i, uint32_t v)
{
    pnl_tx(0xB0u, pnl_ch(0), PNL_CC_FADER + i, v);
    pnl_said("Fader", i + 1u, 1, 0, PNL_CC_FADER + i, v);
}
static void pnl_buttons(uint32_t pressed)        /* pressed: since the last look (a tap shorter than that counts) */
{
    uint32_t now = fm1_in.buttons, i, ch;
    pnl.mute &= now;
    now = (now | (pressed & ~pnl.btn)) & ~pnl.mute;
    if (pnl_ctl)
        now &= ~(1u << SMK_BTN_BT | 1u << SMK_BTN_PATCH);   /* (they leave the mode) */
    if (now == pnl.btn || !pnl_room())
        return;
    ch = pnl_ch(0);
    for (i = 0; i < FM1_NBTN; i++)
        if (((now ^ pnl.btn) >> i) & 1u) {
            uint32_t on = (now >> i) & 1u;
            pnl_tx(0xB0u, ch, PNL_CC_BTN + i, on ? 127u : 0u);
            if (on)
                pnl_said(SMK_BTN_NAME[i], 0, 1, 0, PNL_CC_BTN + i, 127);
        }
    pnl.btn = now;
}
static void pnl_pressure(void)                   /* the pads held: 50 times a second at most, changes only */
{
    uint32_t p;
    if (!pnl.pads || cu.now - pnl.press_ms < 20u || !pnl_room())
        return;
    pnl.press_ms = cu.now;
    for (p = 0; p < SMK_NPAD; p++)
        if ((pnl.pads >> p) & 1u) {
            int v = fm1_in.pad_press[p], d = v - pnl.press[p];
            if (fm1_in.pad_st[p] < 0x80u || (d < 3 && d > -3))
                continue;
            pnl.press[p] = (uint8_t)v;
            pnl_tx(0xA0u, pnl_ch(1), pnl_pad_note(p), (uint32_t)v);
        }
}
/* the wheels and the pedal, as levels: what the host has is made what it should be. A mode that is left goes back to
 * rest on its channel; a change that found no room goes out later */
static void pnl_levels(int all)
{
    uint32_t i, bend = (uint32_t)((int32_t)smk_wh.bend + 8192), ped = smk_pedal_on ? 127u : 0u;
    int play = !pnl_ctl && cs.midi_out;
    if (!all && cu.now - pnl.lv_ms < 6u)
        return;
    pnl.lv_ms = cu.now;
    for (i = 0; i < PNL_LV; i++) {
        /* playing: the chords' and the bass's bend, the chords' brightness; the wheels and the pedal themselves;
         * the controller: the wheels and the pedal */
        static const uint8_t CC[PNL_LV] = {0xFF, 0xFF, 74, 0xFF, 1, 64, 0xFF, 1, 64};
        uint32_t rest = CC[i] == 0xFFu ? 8192u : CC[i] == 74u ? 64u : 0u;
        uint32_t ch = i == 1u ? cs.ch_bass : i < 3u ? cs.ch_chord : i < 6u ? PNL_KEYS : CTL_KEYS;
        int on = i < 6u ? play : pnl_ctl;
        uint32_t v = !on ? rest : CC[i] == 0xFFu ? bend : CC[i] == 74u ? 64u + smk_wh.mod / 2u :
                     CC[i] == 1u ? smk_wh.mod : ped, was = pnl.lv[i].v, to = pnl.lv[i].ch, k;
        for (k = 0; k < 2u; k++) {               /* (its channel changed on GLOBE: the old one to rest first) */
            uint32_t x = k ? v : rest;
            if (!k && (to == ch || was == rest))
                continue;
            if (k && was == v && !(all && on))
                continue;
            if (!pnl_room())
                return;
            fm1_irq_off();
            if (CC[i] == 0xFFu)
                midi_out_event(0x0Eu | (0xE0u | (k ? ch : to)) << 8 | (x & 0x7Fu) << 16 | (x >> 7) << 24);
            else
                midi_out_event(0x0Bu | (0xB0u | (k ? ch : to)) << 8 | (uint32_t)CC[i] << 16 | x << 24);
            fm1_irq_on();
            was = x;
            pnl.lv[i].v = (uint16_t)x;
            if (pnl_ctl && k)
                pnl_said(CC[i] == 0xFFu ? "Pitch wheel" : CC[i] == 1u ? "Mod wheel" : "Pedal", 0, CC[i] == 0xFFu ? 2 : 1, 0,
                         CC[i], CC[i] == 0xFFu ? x >> 7 : x);
        }
        pnl.lv[i].ch = (uint8_t)ch;
    }
}
static void pnl_init(void)
{
    uint32_t i;
    static const uint16_t REST[PNL_LV] = {8192, 8192, 64, 8192, 0, 0, 8192, 0, 0};
    for (i = 0; i < PNL_LV; i++)
        pnl.lv[i].v = REST[i];
    for (i = 0; i < FM1_NENC; i++)
        pnl.knob[i] = 64;
    pnl.mode_due = 1;
}
static void pnl_frame(void)                      /* every frame */
{
    static uint8_t ch[4];
    fm1_irq_off();
    tx_poll(fm1_ms);
    if (ch[0] != cs.ch_chord || ch[1] != cs.ch_bass || ch[2] != cs.ch_layer || ch[3] != cs.ch_drums) {
        tx_all_off(0xFFFFu & ~(1u << PNL_KEYS | 1u << PNL_PADS));   /* (another channel: nothing stays on the old one) */
        ch[0] = cs.ch_chord;
        ch[1] = cs.ch_bass;
        ch[2] = cs.ch_layer;
        ch[3] = cs.ch_drums;
    }
    fm1_irq_on();
    if (tx_fresh && pnl_room()) {                /* a program began to listen, or asked: where everything is */
        tx_fresh = 0;
        pnl.mode_due = 1;
        pnl_levels(1);
    }
    if (pnl.mode_due && pnl_room() && (pnl_ctl || cs.midi_out)) {
        pnl.mode_due = 0;
        fm1_irq_off();
        midi_out_event(TX_PROBE | (uint32_t)pnl_ctl << 24);
        fm1_irq_on();
    }
    pnl_pressure();
}
static void pnl_forget(void)                     /* what is held does nothing until it is let go */
{
    memset(pnl.key, 0, sizeof pnl.key);
    pnl.pads = 0;
    pnl.mute = fm1_in.buttons;
}
/* the controls held now end on the channels they began on; then the other mode, 1 the controller. The caller has ended
 * what plays */
static void pnl_switch(int ctl)
{
    uint32_t i, ch = pnl_ch(0);
    for (i = 0; i < FM1_NBTN; i++)
        if ((pnl.btn >> i) & 1u)
            pnl_tx(0xB0u, ch, PNL_CC_BTN + i, 0);
    pnl.btn = 0;
    pnl_forget();
    fm1_irq_off();
    pnl_ctl = (uint8_t)ctl;                      /* (from here the player sends nothing: cf_play.c cfp_midi) */
    tx_mode = (uint8_t)ctl;
    tx_all_off(0xFFFFu);
    fm1_irq_on();
    pnl.oct = 0;
    pnl.mode_due = 1;
    pnl_levels(1);
    pnl.last.what = 0;
}
