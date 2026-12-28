/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 CoralFlower contributors; Coral37 contributors
 * Ported to the M-Vave SMK-37 by andrii.tsyhanok (ra5ta). */
/* Coral37's own layout of the SMK-37: what its keys, pads, buttons, knobs, faders, wheels and pedal do, the lights,
 * the controller mode (BT) and the hardware check. Included by cf_ui.c, main loop only. The screens: cf_smkv.c.
 *
 * The rules (DESIGN.md): it starts ready to play and PATCH leads back there from anywhere; no common action needs two
 * buttons; the buttons that play (CHORD, ARP, NOTE REPEAT, SCALE, SEQ PLAY, SEQ REC) act at once, those with a page
 * (SEQ, FX, PARA, GLOBE) open it, and close it again; a light is on while its function is on, and only SEQ REC blinks,
 * while it records. */
#include "smk_wheels.h"

static smk_wheels_t smk_wh;
static uint8_t smk_fbank, smk_kbank;             /* FADER BANK, KNOB BANK: the second set */
static struct {
    uint8_t on;                                  /* the check is open */
    uint8_t key, vel, pad, pvel, btn;            /* the last key, pad and button (+ 1; 0: none yet) */
    uint64_t keys;
    int16_t enc[FM1_NENC];                       /* each knob's clicks since the check opened */
} smk_ck;
static struct {                                  /* the name and value of the control moved last (cf_smkv.c) */
    char name[20], val[24];
    int16_t bar;                                 /* 0..255, -1 none */
    uint32_t until;
} smk_pop;
static struct { uint8_t on, arp, mode; } smk_rep;   /* NOTE REPEAT held; the arpeggio it goes back to */
static struct { uint8_t btn, fired; uint32_t t; } smk_long;   /* the button down (+ 1), for a long press */
static uint8_t smk_fx_mask;                      /* the effects FX switches on */
static uint8_t smk_pedal_on;                     /* the sustain pedal is down */
static uint8_t smk_sus;                          /* GRAND PIANO: its sustain pad (the last drum pad) is on */
static uint32_t smk_sus_t;
static uint8_t smk_tempo_set;                    /* the tempo was set by hand (K8): SEQ leaves it */
#ifdef CF_REMOTE_USB
#define SMK_REMOTE() cf_remote_active
#else
#define SMK_REMOTE() 0
#endif
static uint8_t smk_name_new;                     /* PATCH: the chord's name leaves the screen (cf_smkv.c) */
static uint8_t smk_mod_new;                      /* the modulation wheel moved: its name to show */

/* KNOB BANK, FADER BANK: what the knobs (1) or the faders (2) do now, on the main screen for a few seconds, longer
 * while they turn; hi: the one that moved last (1..8). A key or another button closes it */
static struct { uint8_t kind, hi; uint32_t until; } smk_sheet;
static int smk_pet(void) { return cf_snd[CF_PART_CHORD].engine == ENGI_PET && trk[CF_PART_CHORD].p[P_E0] < 2; }   /* CAT, DOG */
static int smk_piano(void) { return cf_snd[CF_PART_CHORD].engine == ENGI_PET && trk[CF_PART_CHORD].p[P_E0] == 2; }
static const char *const SMK_PET[2][8] = {{"PRR", "PRR", "PRR", "PRR", "MEW", "MEW", "MEOW", "PURR"},   /* the pads' calls */
                                          {"WOOF", "ARF", "WUFF", "YIP", "HOWL", "GRR", "PRR", "MEOW"}};
static void smk_sheet_at(uint32_t kind, uint32_t hi)
{
    if (smk_sheet.kind != kind)
        return;
    smk_sheet.hi = (uint8_t)hi;
    smk_sheet.until = cu.now + 5000u;
}
static void smk_show(const char *name, const char *val, int bar)
{
    str_cpy(smk_pop.name, name, sizeof smk_pop.name);
    str_cpy(smk_pop.val, val, sizeof smk_pop.val);
    smk_pop.bar = (int16_t)bar;
    smk_pop.until = cu.now + 1200u;
    if (!smk_pop.until)
        smk_pop.until = 1;
    cu.pop = POP_NONE;
}
static void smk_show_n(const char *name, int v, const char *unit, int bar)
{
    char b[16];
    kint(b, v, unit);
    smk_show(name, b, bar);
}

static const char *const SMK_BTN_NAME[FM1_NBTN] = {
    "KNOB BANK", "FADER BANK", "<", ">", "OCTAVE -", "OCTAVE +", "ARP", "NOTE REPEAT", "SCALE",
    "CHORD", "GLOBE", "BT", "PATCH", "PARA", "FX", "SEQ", "SEQ PLAY", "SEQ REC"};
#include "cf_smkp.c"                             /* the panel over USB */

/* ------------------------------------------------------- keys and pads --- */
static const int8_t SMK_PADS_OWN[SMK_NPAD] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
static const uint8_t SMK_TOP_KEY[CF_TOP_NBTN] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};   /* the FM-1's upper keys */
#define SMK_HOLD_KEY 20                          /* (its HOLD: cf_chord.c) */
static const uint8_t SMK_PAD_LANE[8] = {DM_K, DM_S, DM_C, DM_H, DM_O, DM_MT, DM_R, DM_B};
static uint8_t smk_ctap;                         /* the pad of the chord kept is down, alone (1 + pad): let go, it ends the chords */
static uint32_t smk_ctap_t;
static uint16_t smk_cdown;                       /* the chord pads the player has down */

/* a tap: sustain on, or off; held, it is on as long as the finger stays, as a pedal */
static void smk_sus_set(int on)
{
    smk_sus = (uint8_t)on;
    smk_sus_t = cu.now;
    if (cu.scr == SCR_HOME)
        smk_show("Sustain", on ? "On" : "Off", -1);
}
/* a pad's place: 0..7 a chord pad (its Top button), 8..15 a drum pad (SMK_PAD_LANE + 8) */
static uint32_t smk_pad_role(uint32_t p) { return ((p >> 3) & 1u) * 4u + (p & 3u) + ((p & 4u) ? 8u : 0u); }
/* the SEQUENCER: with the Drums open the 16 pads are the bar's steps, as they lie; on its Drums row, or while it takes
 * the drums, the drum pads play and pick theirs. 1: the pad was the sequencer's */
static int smk_sq_steps(void)                    /* the pads are the steps now */
{
    return cu.scr == SCR_SQED && squ.trk == SQ_DRUMS && !squ_rec_on();
}
static int smk_sq_pad(uint32_t p, uint32_t q, uint32_t vel)
{
    (void)vel;
    if (smk_sq_steps()) {
        int k, i = (int)p;
        for (k = 0; k < CF_NKEYS; k++)           /* (the FM-1's lower key of that step: cf_sequi.c sq_key) */
            if (!cf_key_is_upper(k) && i-- == 0) {
                sq_key(k, 1);
                sq_key(k, 0);
            }
        return 1;
    }
    if (q >= 8u && sq_frame_trk(SQ_DRUMS)) {
        squ.lane = SMK_PAD_LANE[q - 8u];
        sq_hear(sq_cur(), squ.lane);
        return 1;
    }
    return 0;
}
static void smk_pad_down(uint32_t p, uint32_t vel)
{
    uint32_t q = smk_pad_role(p);
    if (cu.scr == SCR_EDIT && !smk_ck.on && q < 10u) {   /* the sound editor: the chord pads pick its section, the
                                                  * first two drum pads the sound (chords, bass) */
        ui_note_key_aged(q < 8u ? SMK_TOP_KEY[q] : q == 8u ? SMK_TOP_KEY[9] : SMK_TOP_KEY[8], 1, 0);
        return;
    }
    if (smk_sq_pad(p, q, vel))
        return;
    if (q < 8u) {
        smk_ctap = (uint8_t)(!smk_cdown && cs.chord.algo == CF_ALG_TOP_LOCK && cf_sn.out.buttons == 1u << q ? q + 1u : 0u);
        smk_ctap_t = cu.now;
        smk_cdown |= (uint16_t)(1u << q);
        cf_post(CFE_KEY, SMK_TOP_KEY[q], 0, 1);
        if (cs.chord.algo == CF_ALG_TOP) {       /* chords were off: on, and the type stays (as the FM-1's Top Lock).
                                                  * After the pad, so its own type is the one kept (cf_chord_config) */
            cs.chord.algo = CF_ALG_TOP_LOCK;
            cf_send_config();
            if (cu.scr == SCR_HOME)
                smk_show("The chord stays", "Same pad ends it", -1);
        }
    } else if (smk_pet()) {
        int16_t *own = &trk[CF_PART_CHORD].p[P_E0 + 1];   /* (the pad hit last is what the keys play) */
        cf_post(CFE_DRUM, 7, (uint8_t)(q - 8u), (int32_t)vel);
        if (*own != (int16_t)(q - 7u)) {
            *own = (int16_t)(q - 7u);
            if (cu.scr == SCR_HOME)
                smk_show("The keys play", SMK_PET[trk[CF_PART_CHORD].p[P_E0] & 1][q - 8u], -1);
        }
    } else if (q == 15u && smk_piano()) {
        smk_sus_set(!smk_sus);
    } else {
        cf_post(CFE_DRUM, 6, SMK_PAD_LANE[q - 8u], (int32_t)(vel | dm_kit(dm_cur()) << 8));
    }
}
static void smk_pad_up(uint32_t p)
{
    uint32_t q = smk_pad_role(p);
    if (q < 8u && (smk_cdown >> q) & 1u) {
        smk_cdown &= (uint16_t)~(1u << q);
        cf_post(CFE_KEY, SMK_TOP_KEY[q], 0, 0);
        if (smk_ctap == q + 1u && cu.now - smk_ctap_t < 600u && cs.chord.algo == CF_ALG_TOP_LOCK) {
            cs.chord.algo = CF_ALG_TOP;          /* (a tap with no key and no other pad: single notes again) */
            cf_send_config();
            smk_show("Chords", "Off", -1);
        }
        smk_ctap = 0;
    }
    if (q == 15u && smk_sus && cu.now - smk_sus_t > 500u)
        smk_sus_set(0);
}
/* what the scan queued since the last look: the pads pressed, the keys, the pads let go. So a chord pad and a key
 * that go down together make the chord, and one let go with its key does not change it */
static void smk_pump(void)
{
    int32_t ev;
    uint32_t up = 0;
    while ((ev = smk_pad_take()) >= 0) {
        uint32_t p = ((uint32_t)ev >> 8) % SMK_NPAD, vel = (uint32_t)ev & 0xFFu;
        pnl_pad(p, vel > 127u ? 127u : vel);
        cu.idle_ms = 0;
        if (pnl_ctl)
            continue;
        if (vel) {
            if ((up >> p) & 1u)
                smk_pad_up(p);
            up &= ~(1u << p);
            smk_pad_down(p, vel > 127u ? 127u : vel);
        } else {
            up |= 1u << p;
        }
    }
    while ((ev = smk_extkey_take()) >= 0) {
        uint32_t ek = (uint32_t)ev >> 8, vel = (uint32_t)ev & 0xFFu;
        uint32_t age;
        pnl_key(ek, vel);
        cu.idle_ms = 0;
        smk_ctap = 0;
        if (smk_sheet.kind)
            smk_sheet.kind = 0, smk_pop.until = 0;
        if (pnl_ctl)
            continue;
        if (sq_screen(cu.scr)) {                 /* (the Drums and the song take the FM-1's keys, F3 to G5: the black
                                                  * ones pick, the white ones are the steps) */
            if (ek >= 5u && ek < 5u + CF_NKEYS && sq_key((int)ek - 5, vel != 0))
                continue;
            if (vel && (sq_frame_trk(SQ_DRUMS) || (cu.scr == SCR_SQ && squ.pat == SQ_SONGPG)))
                continue;
        }
        age = vel ? (fm1_ticks() - fm1_in.ks_t1[ek % FM1_NKEY]) / FM1_TICKS_PER_US / 1000u : 0u;
        cf_post(CFE_ROOT, 48u + ek, age <= 250u ? age : 0u, vel ? 1 | (int)(cf_smk_velocity(vel) << 1) : 0);
    }
    for (; up; up &= up - 1u)
        smk_pad_up((uint32_t)__builtin_ctz(up));
}

/* ------------------------------------------------------------- sounds --- */
/* < and >, K4 (the chords' sound), K3 (the bass's): one step along the part's list; its number, as on the FM-1, and its
 * name in large letters */
static void smk_sound_show(uint32_t part)
{
    char b[20];
    snd_num(cf_snd_pos(part), b);
    str_cpy(b + 3, " ", 2);
    str_cpy(b + 4, cf_snd[part].name, sizeof b - 4u);
    smk_show(part ? "Bass sound" : "Sound", b, -1);
}
static void smk_sound_turn(uint32_t part, int d)
{
    cf_snd_step(part, d);
    ui_snd_heard(part);
    smk_sound_show(part);
}

/* --------------------------------------------------------- start state --- */
static void smk_arp_set(int on)
{
    cu.arp_on = (uint8_t)(on != 0);
    cf_send_config();
}
/* PATCH, and power-on: a steady sound, no arpeggio, no rhythm, no loop, nothing kept, the main screen, C major. The
 * rhythm chosen and K1's volume stay */
static void smk_start(void)
{
    cf_set_t d;
    uint32_t i;
    cs_defaults(&d);
    if (sqk.on)
        sq_home_end(1);
    cf_post(CFE_PANIC, 0, 0, 0);                 /* (every note, the rhythm and the loop) */
    cf_post(CFE_TRANSPORT, 0, 0, 0);
    smk_rep.on = 0;
    smk_long.btn = 0;
    smk_cdown = 0;
    smk_kbank = smk_fbank = 0;
    cs.chord.algo = CF_ALG_TOP;
    cs.chord.quantize = CF_Q_OFF;
    cs.chord.octave = 0;
    cs.chord.tonic = d.chord.tonic;              /* (the scale too: SCALE pressed by chance is C major again) */
    cs.chord.scale = d.chord.scale;
    cf_chord_smk_forms(&cs.chord);
    cs.arp = d.arp;
    cu.arp_on = 0;
    cs.retrig = CF_RT_STRIKE;
    cs.seq_hint = CF_VOICE_CENTER | CF_VOICE_SLIDE;
    cf_voicing_steps = 0;
    cs.glide_always = 0;
    cs.env_link = 0;
    cu.env_tgt = 1;
    cs.bass_on = 1;
    cs.bass_oct = 0;
    cs.octaver = 0;
    /* a little under the FM-1's 104, 96, 104: with hand drums over the rhythm the limiter took up to 9 dB off the
     * chord at each hit; so it stays under 2 dB in normal playing (tests/smk_panel_test.py t_mix) */
    cs.level_chord = 96;
    cs.bass_level = 88;
    cs.level_layer = d.level_layer;
    cs.level_drums = 96;
    cs.fx = d.fx;
    smk_fx_mask = d.fx.on;
    if (cs.notes_in == CF_NI_KEYS)
        cs.notes_in = CF_NI_ROOTS;               /* (an outside keyboard plays as this one's keys do) */
    cs.beats = 4;
    smk_tempo_set = 0;
    dm_view = 0xFF;
    if (!cf_sn.ext_clock)
        cs.bpm = DM_RHY[dm_cur()].bpm;
    cf_snd_find(CF_PART_CHORD, ENGI_VA, "POLY KEYS");   /* (it answers the touch, starts at once and holds its level) */
    ui_snd_heard(CF_PART_CHORD);
    cf_snd_find(CF_PART_BASS, ENGI_VA, "DEEP SUB");
    ui_snd_heard(CF_PART_BASS);
    for (i = 0; i < SCR_N; i++)
        cu.page[i] = 0;
    cu.edit_part = CF_PART_CHORD;
    cu.pop = POP_NONE;
    smk_pop.until = 0;
    cfr.arm = cfr.fin = 0;
    cu.save_hold = 0;
    smk_ck.on = 0;
    ui_open(SCR_HOME);
    cu.scr = SCR_HOME;
    smk_name_new = 1;
    cu_spell_update();
    cf_send_metro();
    cf_send_config();
    ui.force = 1;
}
static void smk_init(void)                       /* power-on, after the settings and the sounds */
{
    smk_pad_map = SMK_PADS_OWN;
    pnl_init();
    smk_start();
}

/* ------------------------------------------------------------- buttons --- */
static void smk_scale_name(char *b, uint32_t n)
{
    kpc(b, cs.chord.tonic);
    str_cpy(b + str_len(b), " ", 2);
    str_cpy(b + str_len(b), CF_SCALES[cs.chord.scale].name, n - str_len(b));
}
static const char *smk_type_name(void)           /* the chord type kept, or held */
{
    static char b[12];
    uint32_t i, m = cf_sn.out.buttons;
    static const char *const NM[8] = {"DIM", "MIN", "MAJ", "SUS", "6", "m7", "M7", "9"};
    b[0] = 0;
    for (i = 0; i < 8u; i++)
        if ((m >> i) & 1u) {
            if (b[0])
                str_cpy(b + str_len(b), " ", 2);
            str_cpy(b + str_len(b), NM[i], (uint32_t)(sizeof b - str_len(b)));
        }
    return b;
}
static void smk_play(void)                       /* SEQ PLAY: the rhythm on; or all that plays off */
{
    if (sqk.on) {                                /* (recording: it ends, and all stops) */
        sq_home_end(0);
        cf_post(CFE_SEQ, 0, 0, 0);
        smk_show("Loop", "Stopped", -1);
        return;
    }
    if (dm_stop_all()) {
        smk_show("Rhythm", "Off", -1);
        return;
    }
    dmr.last = 1;
    dm_sig_for(dm_cur());
    dm_play(dm_cur());
    smk_show("Rhythm", DM_RHY[dm_cur()].name, -1);
}
/* SEQ REC, the looper: it records what the keys play, over the rhythm or after a bar counted in; again: it plays round;
 * once more: it stops */
static void smk_rec(void)
{
    if (sqk.on) {
        sq_home_end(0);
    } else if (cf_sn.sq_on) {
        cf_post(CFE_SEQ, 0, 0, 0);
        smk_show("Loop", "Stopped", -1);
    } else {
        cf_rec_down();
        sq_home_rec_r(cf_sn.dm_on ? cf_sn.dm_r : DM_N, 0);
        smk_show("Loop", cf_sn.dm_on ? "Recording" : "Count in", -1);
    }
}
/* BT: the controller mode on or off. On: what plays ends (the notes in their own release), the rhythm, the loop and a
 * take too; the settings stay, so BT again leads back to the same sound. The panel's side: cf_smkp.c pnl_switch */
static void smk_quiet(void)                      /* all that plays ends, the main screen */
{
    if (sqk.on)
        sq_home_end(1);
    cf_xnotes_up_all();
    if (smk_rep.on) {
        smk_rep.on = 0;
        cs.arp.mode = smk_rep.mode;
        smk_arp_set(smk_rep.arp);
    }
    cf_post(CFE_PANIC, 0, 0, 0);
    cf_post(CFE_TRANSPORT, 0, 0, 0);
    smk_cdown = 0;
    cfp_sus = 0;
    smk_pop.until = 0;
    cu.pop = POP_NONE;
    cfr.arm = cfr.fin = 0;
    cu.save_hold = 0;
    ui_open(SCR_HOME);
    cu.scr = SCR_HOME;
    smk_name_new = 1;
    smk_long.btn = 0;
}
static void smk_ctl_set(int on)
{
    if (on)
        smk_quiet();
    smk_long.btn = 0;
    smk_master_hold = (uint8_t)on;
    pnl_switch(on);
    ui.force = 1;
}
static void smk_ctl_input(uint32_t pressed)      /* the controller's buttons and knobs (pnl_buttons sent them) */
{
    uint32_t i;
    if ((pressed >> SMK_BTN_PATCH) & 1u) {
        smk_ctl_set(0);
        smk_start();
        smk_show("Start", cf_snd[0].name, -1);
        return;
    }
    if ((pressed >> SMK_BTN_BT) & 1u) {
        smk_ctl_set(0);
        smk_show("Controller", "Off", -1);
        return;
    }
    if ((pressed >> SMK_BTN_OCT_DN) & 1u)
        pnl.oct = (int8_t)clampi(pnl.oct - 1, -3, 3);
    if ((pressed >> SMK_BTN_OCT_UP) & 1u)
        pnl.oct = (int8_t)clampi(pnl.oct + 1, -3, 3);
    for (i = 1; i < FM1_NENC; i++)
        if (smk_enc_take(i))
            cu.idle_ms = 0;
    if (pressed)
        cu.idle_ms = 0;
}
static void smk_page_or(uint32_t scr) { ui_open(cu.scr == scr ? SCR_HOME : scr); }

/* the rhythm page and the SEQUENCER: their buttons as on the FM-1 (cf_ui.c ui_button), by this unit's names: PARA is
 * EDIT, SCALE is SEL, GLOBE the help. SEQ goes on from the rhythms to the SEQUENCER, back from a track, then home */
static int smk_sq_button(uint32_t id)            /* 1: taken */
{
    static const struct { uint8_t id, b; } T[] = {
        {SMK_BTN_PARA, B_EDIT}, {SMK_BTN_SCALE, B_SCL}, {SMK_BTN_GLOBE, B_GLO}, {SMK_BTN_PLAY, B_PLAY}, {SMK_BTN_REC, B_REC},
        {SMK_BTN_OCT_DN, B_OCTDN}, {SMK_BTN_OCT_UP, B_OCTUP}, {SMK_BTN_ARP, B_ARP}, {SMK_BTN_FX, B_FX}};
    uint32_t i;
    if (cu.scr != SCR_DRUM && !sq_screen(cu.scr))
        return 0;
    if (id == SMK_BTN_SEQ) {
        ui_open(cu.scr == SCR_SQ ? SCR_HOME : SCR_SQ);
        return 1;
    }
    for (i = 0; i < NELEM(T); i++)
        if (T[i].id == id) {
            ui_button(T[i].b);
            return 1;
        }
    return id == SMK_BTN_REPEAT;
}
static void smk_button(uint32_t id)
{
    char b[24];
    int d = id == SMK_BTN_RIGHT || id == SMK_BTN_OCT_UP ? 1 : -1;
    if (cfr.go)                                  /* (erasing: no button any more) */
        return;
    if (cf_reset_page() && id == SMK_BTN_PARA) {
        cf_reset_save();
        return;
    }
    if (cfr.fin) {                               /* (the last question: any other button says no) */
        cfr.fin = cfr.arm = 0;
        cf_message("Reset cancelled");
        return;
    }
    smk_pop.until = 0;                           /* (the message of the control before) */
    smk_sheet.kind = 0;
    if (smk_sq_button(id))
        return;
    smk_long.btn = (uint8_t)(id + 1u);
    smk_long.fired = 0;
    smk_long.t = cu.now;
    switch (id) {
    case SMK_BTN_KNOB_BANK:
        smk_kbank ^= 1u;
        smk_show("Knobs", smk_kbank ? "Second set" : "First set", -1);
        smk_sheet.kind = 1;
        smk_sheet_at(1, 0);
        smk_pop.until = smk_sheet.until;
        break;
    case SMK_BTN_FADER_BANK:
        smk_fbank ^= 1u;
        smk_show("Faders", smk_fbank ? "Second set" : "First set", -1);
        smk_sheet.kind = 2;
        smk_sheet_at(2, 0);
        smk_pop.until = smk_sheet.until;
        break;
    case SMK_BTN_LEFT:
    case SMK_BTN_RIGHT:
        if (cu.scr == SCR_HOME)
            smk_sound_turn(CF_PART_CHORD, d);
        else
            ui_select(d);
        break;
    case SMK_BTN_OCT_DN:
    case SMK_BTN_OCT_UP:
        cs.chord.octave = (int8_t)clampi(cs.chord.octave + d, -3, 3);
        cf_send_config();
        smk_show_n("Octave", cs.chord.octave, 0, -1);
        break;
    case SMK_BTN_ARP:
        if (cu.scr == SCR_ARP) {
            ui_open(SCR_HOME);
            smk_long.btn = 0;
        } else if (!smk_rep.on) {
            smk_arp_set(!cu.arp_on);
            smk_show("Arpeggio", cu.arp_on ? CF_ARP_NAME[cs.arp.mode % CF_ARP_NMODES] : "Off", -1);
        }
        break;
    case SMK_BTN_REPEAT:                         /* held: the arpeggio in full, pulsing chords (smk_poll lets go) */
        smk_rep.on = 1;
        smk_rep.arp = cu.arp_on;
        smk_rep.mode = cs.arp.mode;
        cs.arp.mode = CF_ARP_STABS;
        smk_arp_set(1);
        smk_show("Note repeat", "Stabs", -1);
        break;
    case SMK_BTN_SCALE:
        cs.chord.quantize = cs.chord.quantize == CF_Q_OFF ? CF_Q_BASIC : CF_Q_OFF;
        cu_spell_update();
        cf_send_config();
        smk_scale_name(b, sizeof b);
        smk_show("Scale", cs.chord.quantize == CF_Q_OFF ? "Off" : b, -1);
        break;
    case SMK_BTN_CHORD:
        cs.chord.algo = cs.chord.algo == CF_ALG_TOP ? CF_ALG_TOP_LOCK : CF_ALG_TOP;
        cf_send_config();
        smk_show("Chords", cs.chord.algo == CF_ALG_TOP ? "Off" : "On", -1);
        break;
    case SMK_BTN_GLOBE: ui_open(SCR_GLO); break;
    case SMK_BTN_BT: smk_ctl_set(1); break;
    case SMK_BTN_PATCH:                          /* (held: the cats and dogs, smk_long_press) */
        smk_start();
        smk_show("Start", cf_snd[0].name, -1);
        smk_long.btn = SMK_BTN_PATCH + 1u;
        smk_long.fired = 0;
        smk_long.t = cu.now;
        break;
    case SMK_BTN_PARA:
        if (cu.scr == SCR_SAVE) {                /* (held 1 s it saves, a tap goes back: cf_save_poll) */
            cu.save_hold = cu.now ? cu.now : 1u;
            smk_long.btn = 0;
        } else if (cu.scr == SCR_GLO && cu.page[SCR_GLO] == SMK_GLO_CHECK) {
            memset(&smk_ck, 0, sizeof smk_ck);
            smk_ck.on = 1;
            smk_long.btn = 0;
            ui.force = 1;
        } else if (cf_snd[CF_PART_CHORD].engine == ENGI_PET && cu.scr != SCR_EDIT) {
            smk_show("No editor", "for this sound", -1);
        } else {
            smk_page_or(SCR_EDIT);
        }
        break;
    case SMK_BTN_FX: smk_page_or(SCR_FX); break;
    case SMK_BTN_SEQ: ui_open(SCR_DRUM); break;
    case SMK_BTN_PLAY: smk_play(); break;
    case SMK_BTN_REC: smk_rec(); break;
    default: break;
    }
}
/* a button held 0.6 s: what its press did is taken back and its page opens */
static void smk_long_press(uint32_t id)
{
    if (id == SMK_BTN_ARP && !smk_rep.on) {
        smk_arp_set(!cu.arp_on);
        ui_open(SCR_ARP);
    } else if (id == SMK_BTN_FX) {               /* (every effect off, or on again) */
        if (cs.fx.on)
            smk_fx_mask = cs.fx.on;
        cs.fx.on = cs.fx.on ? 0u : smk_fx_mask ? smk_fx_mask : CFX_DEFAULT.on;
        cf_fx_apply(&cs.fx);
        ui_open(SCR_HOME);
        cu.scr = SCR_HOME;
        smk_show("All effects", cs.fx.on ? "On" : "Off", -1);
        return;
    } else if (id == SMK_BTN_PATCH) {
        cf_snd_find(CF_PART_CHORD, ENGI_PET, "CAT");
        ui_snd_heard(CF_PART_CHORD);
        smk_sound_show(CF_PART_CHORD);
        return;
    } else if (id == SMK_BTN_PARA && (cu.scr == SCR_EDIT || cu.scr == SCR_HOME)) {
        cf_save_open();
    } else {
        return;
    }
    smk_pop.until = 0;
}
static void smk_poll(void)                       /* every frame: the buttons that are held */
{
    if (smk_rep.on && !((fm1_in.buttons >> SMK_BTN_REPEAT) & 1u)) {
        smk_rep.on = 0;
        cs.arp.mode = smk_rep.mode;
        smk_arp_set(smk_rep.arp);
    }
    if (smk_long.btn) {
        if (!((fm1_in.buttons >> (smk_long.btn - 1u)) & 1u)) {
            smk_long.btn = 0;
        } else if (!smk_long.fired && cu.now - smk_long.t >= 600u) {
            smk_long.fired = 1;
            smk_long_press(smk_long.btn - 1u);
        }
    }
    if (smk_pop.until && (int32_t)(cu.now - smk_pop.until) >= 0)
        smk_pop.until = 0;
    if (smk_sheet.kind && ((int32_t)(cu.now - smk_sheet.until) >= 0 || cu.scr != SCR_HOME))
        smk_sheet.kind = 0;
}

/* --------------------------------------------------------------- knobs --- */
static void smk_env_turn(int k, const char *name, int d)
{
    char b[14];
    cf_env_step(CF_PART_CHORD, k, d);
    cf_edited(CF_PART_CHORD);
    cf_env_fmt(b, k, cf_env_get(CF_PART_CHORD, k));
    smk_show(name, b, -1);
}
static void smk_glide_turn(int d)
{
    static const uint8_t GS[] = {0, 22, 28, 34, 42, 51, 62, 75, 92, 113, 127};   /* (from 45 ms: each click is heard) */
    int g = trk[CF_PART_CHORD].p[P_GLIDE], i = 0;
    while (i + 1 < (int)NELEM(GS) && GS[i + 1] <= g)
        i++;
    if (d < 0 && GS[i] < g)
        i++;
    g = GS[clampi(i + d, 0, (int)NELEM(GS) - 1)];
    fm1_irq_off();
    trk[CF_PART_CHORD].p[P_GLIDE] = (int16_t)g;
    fm1_irq_on();
    cf_edited(CF_PART_CHORD);
    cs.glide_always = g != 0;                    /* (a chord played after a pause glides too: K6 is always heard) */
    cf_send_config();
    if (g)
        smk_show_n("Glide", (int)cfp_glide_ms(), " ms", g * 2);
    else
        smk_show("Glide", "Off", 0);
}
static void smk_knob(uint32_t kn, int d)         /* K2..K8 (kn 2..8) turned d clicks */
{
    char b[24];
    smk_sheet_at(1, kn);
    if (cu.scr != SCR_HOME && kn >= 5u) {        /* (a page: its four knobs) */
        ui_knob_turn((int)kn - 5, d);
        return;
    }
    if (cu.scr == SCR_SAVE)
        return;
    if (sq_screen(cu.scr)) {                     /* (K2 the track, or the song's place; K4 the track's sound) */
        if (kn == 2u && cu.scr == SCR_SQ)
            ui_algo(d);
        else if (kn == 4u)
            ui_presets(d);
        return;
    }
    if (cu.scr != SCR_HOME || !smk_kbank)
        switch (kn) {
        case 2:
            cs.chord.scale = (uint8_t)clampi(cs.chord.scale + d, 0, CF_NSCALES - 1);
            cu_spell_update();
            cf_send_config();
            smk_scale_name(b, sizeof b);
            smk_show(cs.chord.quantize == CF_Q_OFF ? "Scale (off)" : "Scale", b, -1);
            return;
        case 3: smk_sound_turn(CF_PART_BASS, d); return;
        case 4: smk_sound_turn(CF_PART_CHORD, d); return;
        case 5:
            cf_voicing_steps = (int8_t)clampi(cf_voicing_steps + d, -12, 12);
            cf_send_config();
            smk_show_n("Voicing", cf_voicing_steps, 0, (cf_voicing_steps + 12) * 255 / 24);
            return;
        case 6: smk_glide_turn(d); return;
        case 7:
            cs.chord.tonic = (uint8_t)wrapi(cs.chord.tonic + d, 12);
            cu_spell_update();
            cf_send_config();
            smk_scale_name(b, sizeof b);
            smk_show(cs.chord.quantize == CF_Q_OFF ? "Key (SCALE is off)" : "Key", b, -1);
            return;
        case 8:
            if (cf_sn.ext_clock)
                return;
            cs.bpm = (uint16_t)clampi(cs.bpm + d, 30, 300);
            smk_tempo_set = 1;
            cf_send_metro();
            cf_send_config();
            smk_show_n("Tempo", cs.bpm, " BPM", -1);
            return;
        default: return;
        }
    switch (kn) {
    case 2:
        if (smk_rep.on)
            return;
        cs.arp.mode = (uint8_t)wrapi(cs.arp.mode + d, CF_ARP_NMODES);
        cf_send_config();
        smk_show(cu.arp_on ? "Arpeggio" : "Arpeggio (off)", CF_ARP_NAME[cs.arp.mode], -1);
        break;
    case 3:
        cs.arp.rate = (uint8_t)clampi(cs.arp.rate + d, 0, (int)CF_ARP_NRATES - 1);
        cf_send_config();
        smk_show("Arpeggio speed", CF_ARP_RATE[cs.arp.rate], -1);
        break;
    case 4:
        cs.arp.oct = (uint8_t)clampi(cs.arp.oct + d, 1, 4);
        cf_send_config();
        smk_show_n("Arpeggio range", cs.arp.oct, cs.arp.oct > 1u ? " octaves" : " octave", -1);
        break;
    case 5:
        cs.arp.gate = (uint8_t)clampi(cs.arp.gate + d * 5, 20, 100);
        cf_send_config();
        smk_show_n("Note length", cs.arp.gate, "%", (cs.arp.gate - 20) * 255 / 80);
        break;
    case 6: smk_env_turn(0, "Attack", d); break;
    case 7: smk_env_turn(3, "Release", d); break;
    case 8:
        dm_knob_turn(0, d);
        smk_show("Drum kit", SQ_KITS[dm_kit(dm_cur()) % SQ_NKIT].name, -1);
        break;
    default: break;
    }
}

/* every frame's input: the buttons by their place, the knobs by theirs (no calibration of them on this unit) */
static void smk_input(uint32_t pressed)
{
    uint32_t i;
    int32_t d;
    for (i = 0; i < FM1_NBTN; i++)
        if ((pressed >> i) & 1u) {
            smk_button(i);
            cu.idle_ms = 0;
        }
    smk_poll();
    for (i = 1; i < FM1_NENC; i++)
        if ((d = smk_enc_take(i)) != 0) {
            smk_knob(i + 1u, d);
            cu.idle_ms = 0;
        }
}

/* -------------------------------------------- wheels, pedal and faders --- */
/* the wheels: the pitch wheel bends the three parts (and goes out as pitch bend), the modulation wheel makes the mix
 * brighter (cf_fx.c cf_bright) and goes out as CC 74, brightness, from its middle up: never as CC 1 on the chords'
 * channel, which most sounds answer with a vibrato. Called more often than the scan runs: one step a scan frame */
static void cr_smk_wheels(void)
{
    static uint32_t seen;
    int16_t was = smk_wh.bend;
    uint8_t mod = smk_wh.mod;
    uint32_t fr = fm1_in.frames, u;
    if (fr < 300u || fr == seen)                 /* (the first readings settle) */
        return;
    seen = fr;
    smk_wheels_step(&smk_wh, fm1_in.wheel[0], fm1_in.wheel[1]);
    if (smk_wh.bend != was) {
        u = (uint32_t)((int32_t)smk_wh.bend + 8192);
        fm1_irq_off();
        midi_event(0xE0u, 0, u & 0x7Fu, (u >> 7) & 0x7Fu);
        midi_event(0xE0u, 1, u & 0x7Fu, (u >> 7) & 0x7Fu);
        midi_bend_target[2] = midi_bend_target[0];
        trk[2].bend_raw = smk_wh.bend;
        fm1_irq_on();
        cu.idle_ms = 0;
    }
    if (smk_wh.mod != mod) {
        cf_bright = smk_wh.mod;
        smk_mod_new = 1;
        cu.idle_ms = 0;
    }
    if (!SMK_REMOTE())
        pnl_levels(0);                           /* (and out over USB) */
}

/* the pedal: a switch of either kind. Its rest is learnt once the readings settle after power-on (an empty jack
 * rests too); down is far from it. It keeps the notes sounding (cf_play.c cfp_sus); with the arpeggio on it keeps the
 * chord instead, so the arpeggio plays on (cf_chord.c's HOLD). After ChoralRoot's cr_ui.c cr_smk_pedal */
static void smk_pedal(void)
{
    enum { DOWN = 400, UP = 250, DEB = 8 };
    static uint32_t seen, t_flip;
    static int32_t acc, rest;
    static uint8_t ready, on;
    uint32_t fr = fm1_in.frames;
    int32_t r, d;
    if (fr < 300u || fr == seen)
        return;
    seen = fr;
    if (!ready)
        acc = (int32_t)fm1_in.pedal * 16;
    acc += ((int32_t)fm1_in.pedal * 16 - acc) / 4;
    r = acc / 16;
    if (!ready) {
        ready = 1;
        rest = r;
        t_flip = fr;
        return;
    }
    d = r > rest ? r - rest : rest - r;
    if ((on ? d > UP : d > DOWN) == on)
        t_flip = fr;
    else if (fr - t_flip >= DEB) {
        on ^= 1u;
        smk_pedal_on = on;
        cu.idle_ms = 0;
    }
}
static void smk_pedal_poll(void)                 /* every frame */
{
    static uint32_t sent;
    int on, hold;
    if (!smk_piano())
        smk_sus = 0;
    on = smk_pedal_on || smk_sus;
    hold = on && cu.arp_on;
    cfp_sus = (uint8_t)(on && !cu.arp_on);
    if ((cf_sn.out.hold != 0) != hold && cu.now - sent > 60u) {   /* (HOLD's key is a tap: once, then its answer) */
        sent = cu.now;
        cf_post(CFE_KEY, SMK_HOLD_KEY, 0, 1);
        cf_post(CFE_KEY, SMK_HOLD_KEY, 0, 0);
    }
}

/* the faders. A value holds until its fader moves; the fader moved takes it over at once (a fader that did nothing
 * until it met the value would look broken) */
static void smk_fader(uint32_t i, int v)
{
    static const char *const NM[2][4] = {{"Filter", "Chorus", "Delay", "Reverb"},
                                              {"Chords volume", "Bass volume", "Drums volume", "Phaser"}};
    static const uint8_t FX_OF[2][4] = {{CFX_FILTER, CFX_CHORUS, CFX_DELAY, CFX_REVERB}, {0xFF, 0xFF, 0xFF, CFX_PHASER}};
    uint32_t e = FX_OF[smk_fbank][i];
    if (e == 0xFFu) {
        *(i == 0u ? &cs.level_chord : i == 1u ? &cs.bass_level : &cs.level_drums) = (uint8_t)v;
        cf_send_config();
    } else {
        int on;
        if (e == CFX_FILTER)                     /* (all the way down: dark, about 220 Hz, but never silent) */
            cs.fx.v[e][1] = (uint8_t)(15 + v * 84 / 127);
        else
            cs.fx.v[e][2] = (uint8_t)(v * 100 / 127);
        on = e == CFX_FILTER ? v < 127 : v > 0;  /* (the filter open, an effect at nothing: off) */
        smk_fx_mask = (uint8_t)(on ? smk_fx_mask | (1u << e) : smk_fx_mask & ~(1u << e));
        cs.fx.on = smk_fx_mask;                  /* (all off by hand: the fader moved brings them back) */
        cf_fx_apply(&cs.fx);
    }
    smk_show_n(NM[smk_fbank][i], v * 100 / 127, "%", v * 255 / 127);
}
static void smk_faders(void)
{
    static int16_t at[4] = {-1, -1, -1, -1};
    static uint8_t live[4], bank;
    static uint32_t t[4];
    uint32_t i;
    if (bank != smk_fbank) {
        bank = smk_fbank;
        for (i = 0; i < 4u; i++)
            live[i] = 0;
    }
    for (i = 0; i < 4u; i++) {
        int v = fm1_in.fader[i], d = v - at[i];
        if (at[i] < 0 || SMK_REMOTE()) {         /* (a host's, cf_smkr.c: where it stands moves nothing later) */
            at[i] = (int16_t)v;
            live[i] = 0;
            continue;
        }
        if (live[i] && cu.now - t[i] > 1500u)
            live[i] = 0;                         /* (at rest: a reading that creeps moves nothing) */
        if (d == 0 || (!live[i] && d < 4 && d > -4))
            continue;
        at[i] = (int16_t)v;
        live[i] = 1;
        t[i] = cu.now;
        pnl_fader(i, (uint32_t)v);
        smk_sheet_at(2, i + 1u);
        if (!smk_ck.on && !pnl_ctl)
            smk_fader(i, v);
        cu.idle_ms = 0;
    }
}

static void cr_smk_frame(void)                   /* main.c, once a frame */
{
    static uint8_t vol;
    int k1;
    cr_smk_wheels();
    smk_pedal();
    if (fm1_in.frames < 300u || !cu.booted)
        return;
    if (!pnl_ctl && !SMK_REMOTE())
        smk_pedal_poll();
    smk_faders();
    if (SMK_REMOTE()) {                          /* (the panel is a host's: cf_smkr.c) */
        fm1_irq_off();
        smk_master_d = 0;
        tx_poll(fm1_ms);
        fm1_irq_on();
        vol = smk_master_seq;
        return;
    }
    if (smk_mod_new) {
        smk_mod_new = 0;
        if (!pnl_ctl && !smk_ck.on)
            smk_show_n("MOD: brighter", smk_wh.mod * 100 / 127, "%", smk_wh.mod * 255 / 127);
    }
    fm1_irq_off();
    k1 = smk_master_d;
    smk_master_d = 0;
    fm1_irq_on();
    if (k1) {
        pnl_knob(SMK_ENC_MASTER, k1);
        if (smk_ck.on)
            smk_ck.enc[SMK_ENC_MASTER] = (int16_t)(smk_ck.enc[SMK_ENC_MASTER] + k1);
    }
    pnl_frame();
    if (vol != smk_master_seq) {                 /* K1, the volume (hal/smk_input.h): what it is now */
        vol = smk_master_seq;
        smk_sheet_at(1, 1);
        cs.arp_keep = (uint8_t)(0x80 | ((smk_master * 127 + 511) / 1023));   /* (kept: cf_settings.c smk_vol_load) */
        if (!smk_ck.on)
            smk_show_n("Volume", (int)(smk_master * 100 / 1023), "%", (int)(smk_master * 255 / 1023));
        cu.idle_ms = 0;
    }
}

/* -------------------------------------------------------------- lights --- */
static void smk_leds(void)
{
    /* the drum pads' colours: kick, snare, clap, hat; open hat, tom, rim, bell */
    static const uint8_t DC[8][3] = {{7, 0, 0}, {7, 5, 0}, {7, 0, 3}, {0, 6, 6}, {0, 2, 7}, {0, 7, 0}, {4, 0, 7}, {6, 4, 2}};
    uint32_t i, now = cf_sn.now_ms;
    for (i = 0; i < SMK_NLED; i++)
        fm1_led[i] = 0;
    fm1_led[SMK_BTN_KNOB_BANK] = smk_kbank;
    fm1_led[SMK_BTN_FADER_BANK] = smk_fbank;
    fm1_led[SMK_BTN_OCT_DN] = cs.chord.octave < 0;
    fm1_led[SMK_BTN_OCT_UP] = cs.chord.octave > 0;
    fm1_led[SMK_BTN_ARP] = smk_rep.on ? smk_rep.arp : cu.arp_on;
    fm1_led[SMK_BTN_REPEAT] = smk_rep.on;
    fm1_led[SMK_BTN_SCALE] = cs.chord.quantize != CF_Q_OFF;
    fm1_led[SMK_BTN_CHORD] = cs.chord.algo == CF_ALG_TOP_LOCK;
    fm1_led[SMK_BTN_GLOBE] = cu.scr == SCR_GLO;
    fm1_led[SMK_BTN_PARA] = cu.scr == SCR_EDIT || cu.scr == SCR_SAVE || cu.scr == SCR_SQED;
    fm1_led[SMK_BTN_FX] = cs.fx.on != 0;
    fm1_led[SMK_BTN_SEQ] = cu.scr == SCR_DRUM || sq_screen(cu.scr);
    fm1_led[SMK_BTN_PLAY] = cf_sn.dm_on || cf_sn.sq_on;
    fm1_led[SMK_BTN_REC] = sqk.on || cf_sn.sq_rec != 0xFFu ? (uint8_t)((cu.now / 250u) & 1u) : cf_sn.sq_on != 0;
    if (padled_hold_until && (int32_t)(fm1_ms - padled_hold_until) < 0)
        return;
    if (smk_sq_steps()) {                        /* the steps of the drum picked, in its colour; the one playing white */
        sq_pat_t *pt = sq_cur();
        const uint8_t *c = DC[7];
        uint32_t st = (uint32_t)SQ_ST(pt), at = 0xFFu;
        for (i = 0; i < 8u; i++)
            if (SMK_PAD_LANE[i] == squ.lane)
                c = DC[i];
        if (cf_sn.sq_on && cf_sn.sq_pat == squ.pat && cf_sn.sq_bt && cf_sn.sq_bar == squ.bar)
            at = cf_sn.sq_t * st / cf_sn.sq_bt;
        for (i = 0; i < SMK_NPAD; i++) {
            uint32_t m = i >= st ? 0u : (pt->hit[squ.lane][squ.bar] >> i) & 1u ? 14u : i % 4u ? 0u : 1u;
            if (i == at)
                padled_set(i, 70, 70, 70);
            else
                padled_set(i, (uint8_t)(c[0] * m), (uint8_t)(c[1] * m), (uint8_t)(c[2] * m));
        }
        return;
    }
    for (i = 0; i < SMK_NPAD; i++) {
        uint32_t q = smk_pad_role(i), m;
        if (q < 8u) {                            /* a chord type: white over orange, bright while in the chord */
            int on = cu.scr == SCR_EDIT ? q == cu.edit_sec : (cf_sn.out.buttons >> q) & 1u;
            m = on ? 11u : 1u;
            padled_set(i, (uint8_t)(8u * m), (uint8_t)((q < 4u ? 8u : 3u) * m), (uint8_t)((q < 4u ? 8u : 0u) * m));
        } else if (q == 15u && smk_piano()) {    /* sustain: white, bright while it is on */
            m = smk_sus ? 70u : 6u;
            padled_set(i, (uint8_t)m, (uint8_t)m, (uint8_t)m);
        } else {                                 /* a drum: its own colour, bright as it sounds */
            const uint8_t *c = DC[q - 8u];
            uint32_t at = cf_sn.sq_lane_t[SMK_PAD_LANE[q - 8u]];
            int on = cu.scr == SCR_EDIT && q < 10u ? cu.edit_part == (q == 8u ? CF_PART_CHORD : CF_PART_BASS) :
                     at && now - at < 110u;
            m = on ? 14u : 2u;
            padled_set(i, (uint8_t)(c[0] * m), (uint8_t)(c[1] * m), (uint8_t)(c[2] * m));
        }
    }
}

/* ---- the hardware check: what every control reads, on one screen. Keys and pads play as ever; the buttons, the knobs
 * and the faders only show. PATCH leaves */
static int smk_check_input(uint32_t pressed)     /* 1: the check is open and took the input */
{
    uint32_t i, k;
    uint64_t now = fm1_in.keys, fresh;
    if (!smk_ck.on)
        return 0;
    if ((pressed >> SMK_BTN_PATCH) & 1u) {
        smk_start();
        smk_show("Start", cf_snd[0].name, -1);
        return 1;
    }
    for (i = 0; i < FM1_NBTN; i++)
        if ((pressed >> i) & 1u)
            smk_ck.btn = (uint8_t)(i + 1u);
    for (i = 0; i < FM1_NENC; i++)
        if (i != SMK_ENC_MASTER)
            smk_ck.enc[i] = (int16_t)(smk_ck.enc[i] + smk_enc_take(i));
    fresh = now & ~smk_ck.keys;
    smk_ck.keys = now;
    for (k = 0; k < FM1_NKEY; k++)
        if ((fresh >> k) & 1u) {
            smk_ck.key = (uint8_t)(k + 1u);
            smk_ck.vel = fm1_in.key_vel[k];
        }
    for (i = 0; i < SMK_NPAD; i++)
        if (fm1_in.pad_st[i] >= 0x80u && fm1_in.pad_press[i] && (smk_ck.pad != i + 1u || fm1_in.pad_press[i] > smk_ck.pvel)) {
            smk_ck.pad = (uint8_t)(i + 1u);
            smk_ck.pvel = fm1_in.pad_press[i];
        }
    if (pressed)
        cu.idle_ms = 0;
    return 1;
}
static void smk_ck_num(int x, int y, int v, uint8_t c)
{
    char b[12];
    kint(b, v, 0);
    fb_text_c(&CF_FONT_UI, x, y, b, c, 1);
}
static void smk_check_draw(void)
{
    static const char *const LBL[4] = {"F1", "F2", "F3", "F4"};
    char b[32];
    uint32_t i;
    fb_fill(FL_BG);
    fb_text(&CF_FONT_UI, 4, 2, "Hardware check", FL_INK, 1);
    fb_text_r(&CF_FONT_UI, 236, 2, "[PATCH] leaves", FL_INK3, 1);
    fb_text(&CF_FONT_UI, 4, 20, "Key", FL_INK3, 1);
    fb_text(&CF_FONT_UI, 128, 20, "Touch", FL_INK3, 1);
    if (smk_ck.key) {
        cf_pc_name((smk_ck.key - 1) % 12, &cu_spell, b);
        fb_text(&CF_FONT_UI, 50, 20, b, C_ACC(0), 1);
        smk_ck_num(92, 20, smk_ck.key, FL_INK2);
        smk_ck_num(186, 20, smk_ck.vel, C_ACC(0));
    }
    fb_text(&CF_FONT_UI, 4, 36, "Button", FL_INK3, 1);
    if (smk_ck.btn)
        fb_text(&CF_FONT_UI, 50, 36, SMK_BTN_NAME[smk_ck.btn - 1u], C_ACC(0), 1);
    for (i = 0; i < SMK_NPAD; i++) {             /* the pads as they lie, filled by pressure */
        int x = 4 + (int)(i % 8u) * 29, y = i < 8u ? 56 : 80, h = fm1_in.pad_press[i] * 20 / 127;
        fb_rframe(x, y, 27, 22, fm1_in.pad_st[i] >= 0x80u ? C_ACC(0) : FL_INK3);
        if (h)
            fb_rect(x + 1, y + 21 - h, 25, h, C_ACC(1));
    }
    fb_text(&CF_FONT_UI, 4, 104, "Pad", FL_INK3, 1);
    if (smk_ck.pad) {
        smk_ck_num(56, 104, smk_ck.pad, C_ACC(0));
        smk_ck_num(186, 104, smk_ck.pvel, C_ACC(0));
    }
    fb_text(&CF_FONT_UI, 128, 104, "Press", FL_INK3, 1);
    for (i = 0; i < FM1_NENC; i++) {             /* the knobs' clicks */
        b[0] = 'K';
        b[1] = (char)('1' + i);
        b[2] = 0;
        fb_text_c(&CF_FONT_UI, 18 + (int)i * 29, 122, b, FL_INK3, 1);
        smk_ck_num(18 + (int)i * 29, 136, smk_ck.enc[i], smk_ck.enc[i] ? C_ACC(0) : FL_INK2);
    }
    for (i = 0; i < 4u; i++) {                   /* the faders */
        int x = 8 + (int)i * 28, h = fm1_in.fader[i] * 40 / 127;
        fb_rframe(x, 158, 14, 42, FL_INK3);
        if (h)
            fb_rect(x + 1, 199 - h, 12, h, C_ACC(1));
        fb_text_c(&CF_FONT_UI, x + 7, 202, LBL[i], FL_INK3, 1);
        smk_ck_num(x + 7, 216, fm1_in.fader[i], FL_INK2);
    }
    fb_text(&CF_FONT_UI, 124, 156, "Pitch", FL_INK3, 1);   /* the wheels: what they do, and their raw reading */
    smk_ck_num(184, 156, smk_wh.bend * 100 / 8191, C_ACC(0));
    smk_ck_num(220, 156, fm1_in.wheel[0], FL_INK3);
    fb_text(&CF_FONT_UI, 124, 172, "Mod", FL_INK3, 1);
    smk_ck_num(184, 172, smk_wh.mod * 100 / 127, C_ACC(0));
    smk_ck_num(220, 172, fm1_in.wheel[1], FL_INK3);
    fb_text(&CF_FONT_UI, 124, 188, "Pedal", FL_INK3, 1);
    smk_ck_num(220, 188, fm1_in.pedal, FL_INK3);
    fb_text(&CF_FONT_UI, 124, 204, "Battery", FL_INK3, 1);
    smk_ck_num(220, 204, fm1_in.batt, FL_INK3);
    cf_present();
}
/* the lights in the check: each held button's own; the pads red, green, blue, white from the left, bright when hit */
static void smk_check_leds(void)
{
    static const uint8_t RGB[4][3] = {{24, 0, 0}, {0, 24, 0}, {0, 0, 24}, {20, 20, 20}};
    uint32_t i;
    for (i = 0; i < SMK_NLED; i++)
        fm1_led[i] = i < FM1_NBTN ? (uint8_t)((fm1_in.buttons >> i) & 1u) : 0u;
    fm1_led[SMK_BTN_PATCH] = 1;
    for (i = 0; i < SMK_NPAD; i++) {
        uint32_t s = fm1_in.pad_st[i] >= 0x80u ? 8u : 1u, c = i % 4u;
        padled_set(i, (uint8_t)(RGB[c][0] * s), (uint8_t)(RGB[c][1] * s), (uint8_t)(RGB[c][2] * s));
    }
}
/* the lights of the controller: BT; each button while it is held, OCTAVE while the keys are shifted; the pads dim, by
 * their touch as they are hit */
static void smk_ctl_leds(void)
{
    uint32_t i, b = fm1_in.buttons;
    for (i = 0; i < SMK_NLED; i++)
        fm1_led[i] = i < FM1_NBTN ? (uint8_t)((b >> i) & 1u) : 0u;
    fm1_led[SMK_BTN_BT] = 1;
    fm1_led[SMK_BTN_OCT_DN] |= pnl.oct < 0;
    fm1_led[SMK_BTN_OCT_UP] |= pnl.oct > 0;
    for (i = 0; i < SMK_NPAD; i++) {
        uint32_t m = (pnl.pads >> i) & 1u ? 40u + pnl.press[i] : 6u;
        padled_set(i, 0, (uint8_t)(m / 2u), (uint8_t)m);
    }
}
