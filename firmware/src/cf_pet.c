/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors */
/* The FM-1's panel for the cats and dogs (eng_animal.c; CORAL_FM1).
 *
 * CAT or DOG as the chord sound: the white keys play single notes, each at its printed place as a piano's, whatever the
 * layout (cf_chord.h CF_ALG_PLAIN); there are no chord buttons then. Eight black keys play a call each, as it was
 * recorded, the ninth (KEYS) gives the call hit last to the white keys, and again their own meow or bark back. A
 * latched chord button is there again with the next sound.
 *
 * HOME held a second, on the main screen: HOME's sound (GLO > Display > HOME SND, any sound of the list; SYNC LEAD at
 * first) is there at once, a guest. It is no choice of a sound: the settings, the pattern's own sound and the tweak of the
 * sound that was there stay as they are, so HOME held again (or a power-off) brings that sound back as it was. PRESETS, or
 * an editor opened, makes the guest the chosen sound, and the list goes on from it; HOME held then still brings back the
 * sound from before it, with its tweak. Included by cf_ui.c after cf_dmui.c. */

static const char *const PET_CALL[2][8] = {{"PRR", "PRR", "PRR", "PRR", "MEW", "MEW", "MEOW", "PURR"},
                                           {"WOOF", "ARF", "WUFF", "YIP", "HOWL", "GRR", "PRR", "MEOW"}};
/* .. as they fit on the caps: three letters */
static const char *const PET_CAP[2][8] = {{"PRR", "PRR", "PRR", "PRR", "MEW", "MEW", "MEO", "PUR"},
                                          {"WOF", "ARF", "WUF", "YIP", "HWL", "GRR", "PRR", "MEO"}};
static uint32_t cu_calls;                        /* the black keys that went down as calls: their release is nothing */
static uint8_t cu_call_last;                     /* the call hit last, 1..8 (0: none yet) */
static cfk_rec_t cu_guest_rec __attribute__((section(".pool")));   /* the tweak the guest took the place of */

static int pet_sound(void)
{
    return cf_snd[CF_PART_CHORD].engine == ENGI_PET && trk[CF_PART_CHORD].p[P_E0] < 2;
}
static uint32_t pet_dog(void) { return (uint32_t)trk[CF_PART_CHORD].p[P_E0] & 1u; }
static int pet_upper(int key)                    /* a black key's place, 0..10 */
{
    int k, u = 0;
    for (k = 0; k < key; k++)
        u += cf_key_is_upper(k);
    return u;
}
static int pet_root_note(int key)                /* the note a white key plays */
{
    cf_chord_cfg_t g;
    g.algo = CF_ALG_PLAIN;
    g.quantize = cs.chord.quantize;
    g.tonic = cs.chord.tonic;
    g.scale = cs.chord.scale;
    g.octave = cs.chord.octave;
    return cf_key_root_note(&g, key);
}
static void pet_keys_call(uint32_t c)            /* what the white keys play: 0 their own calls, 1..8 a black key's */
{
    fm1_irq_off();
    trk[CF_PART_CHORD].p[P_E0 + 1] = (int16_t)c;
    fm1_irq_on();
}
/* a key while the animals play (cf_ui.c ui_note_key_aged): 1 when it was a call's */
static int pet_key(int key, int down, uint32_t strike)
{
    uint32_t bit = 1u << key, u;
    if (!down) {
        if (!(cu_calls & bit))
            return 0;
        cu_calls &= ~bit;
        return 1;
    }
    if (!cu_pet || !cf_key_is_upper(key))
        return 0;
    cu_calls |= bit;
    u = (uint32_t)pet_upper(key);
    if (u < 8u) {
        cf_post(CFE_DRUM, 7, u, (int32_t)(strike ? strike : cs.vel));
        cu_call_last = (uint8_t)(u + 1u);
        if (trk[CF_PART_CHORD].p[P_E0 + 1])
            pet_keys_call(cu_call_last);
    } else if (u == 8u) {
        uint32_t c = trk[CF_PART_CHORD].p[P_E0 + 1] ? 0u : cu_call_last ? cu_call_last : 1u;
        char m[24];
        pet_keys_call(c);
        str_cpy(m, "White keys: ", sizeof m);
        str_cpy(m + str_len(m), c ? PET_CALL[pet_dog()][c - 1u] : pet_dog() ? "BARK" : "MEOW", 6);
        cf_message(m);
    }
    return 1;
}
static void pet_keycap(int key, cf_keycap_t *o)  /* a black key's cap */
{
    uint32_t u = (uint32_t)pet_upper(key), c = (uint32_t)trk[CF_PART_CHORD].p[P_E0 + 1];
    int down = (cu.keys >> key) & 1u;
    o->btn = 1;
    if (u < 8u) {
        str_cpy(o->top, PET_CAP[pet_dog()][u], 8);
        o->style = down ? KC_DOWN : c == u + 1u ? KC_SOUNDING : KC_BTN;
    } else if (u == 8u) {
        str_cpy(o->top, "KEY", 8);
        o->style = down ? KC_DOWN : c ? KC_ON : KC_BTN;
    } else {
        o->style = KC_OFF;
    }
}
/* every frame, after the sounds are what they should be: do the keys play the animals? (the sequencer's tracks and
 * SEL keep their chords) */
static void pet_poll(void)
{
    uint8_t on = pet_sound() && !sq_screen(cu.scr) && cu.scr != SCR_SEL && sq_live_part() == CF_PART_CHORD &&
                 !sq_live_bass();
    if (on == cu_pet)
        return;
    cu_pet = on;
    cf_send_config();
}

/* ----------------------------------------------------------- the guest --- */
#define GUEST_HOLD_MS 1000u
static cf_sref_t cu_guest_ref;                   /* the sound the guest took the place of, as what it is */

/* HOME's sound, kept in cfps.rsv: 0 0 the start's, else the engine + 1 and the factory preset, 0x80 | the user's slot, or
 * 0x7F an INIT. One of the user's that is gone: the start's again */
static void home_where(uint32_t *e, uint32_t *pos)
{
    cf_sref_t r;
    uint32_t k = cfps.rsv[1];
    memset(&r, 0, sizeof r);
    r.own = 1;
    r.engine = (uint8_t)(cfps.rsv[0] - 1u);
    r.kind = k & 0x80u ? PK_USER : k == 0x7Fu ? PK_INIT : PK_FACTORY;
    if (r.kind == PK_USER) {
        char nm[13];
        r.slot = (uint8_t)(k & 0x7Fu);
        if (up_used(r.slot)) {
            up_name(r.slot, nm);
            r.nck = cfps_nck(nm);
        }
    } else {
        r.fk = (uint8_t)k;
    }
    if (cfps.rsv[0] && cfps.rsv[0] <= NENGINES && (r.kind != PK_FACTORY || k < ENGINES[r.engine]->npresets) &&
        cfps_ref_where(&r, e, pos))
        return;
    *e = ENGI_FM6;
    *pos = 0;
    for (k = 0; k < ENGINES[ENGI_FM6]->npresets; k++)
        if (cb_streq(ENGINES[ENGI_FM6]->presets[k].name, "SYNC LEAD"))
            *pos = pool_pos_factory(ENGI_FM6, k);
}
static uint32_t home_index(void)                 /* its place in the list */
{
    uint32_t e, pos;
    home_where(&e, &pos);
    return cf_snd_index(CF_PART_CHORD, e, pos);
}
static void home_step(int32_t d)                 /* GLO > Display > HOME SND turned */
{
    int32_t n = (int32_t)cf_snd_count(CF_PART_CHORD);
    uint32_t e, pos;
    cf_snd_t m;
    if (n <= 0)
        return;
    cf_snd_at(CF_PART_CHORD, (uint32_t)((((int32_t)home_index() + d) % n + n) % n), &e, &pos);
    cf_snd_meta(e, pos, &m);
    cfps.rsv[0] = (uint8_t)(e + 1u);
    cfps.rsv[1] = m.kind == PK_USER ? (uint8_t)(0x80u | m.slot) : m.kind == PK_FACTORY ? m.fk : 0x7Fu;
}
static const char *home_name(void)
{
    static cf_snd_t m;
    uint32_t e, pos;
    home_where(&e, &pos);
    cf_snd_meta(e, pos, &m);
    return m.name;
}
static void guest_said(const char *name, const char *then)   /* "NAME is here", and what HOME does */
{
    char m[48];
    str_cpy(m, name, 13);
    str_cpy(m + str_len(m), then, (uint32_t)(sizeof m - str_len(m)));
    cf_message(m);
}
static void guest_in(void)
{
    uint32_t e, pos;
    sq_snd_poll();                               /* (a sound that came in at the bar line just now: named first) */
    home_where(&e, &pos);
    if (cf_snd[CF_PART_CHORD].engine == e && cf_snd[CF_PART_CHORD].pos == pos) {
        guest_said(cf_snd[CF_PART_CHORD].name, " is your\nsound now: turn PRESETS");
        return;
    }
    cu_guest.kept = 0;
    if (cfk_edited(CF_PART_CHORD)) {             /* its tweak: to its store now if it is not there yet, and kept here */
        int s;
        cfk_build(CF_PART_CHORD, &cfk_rec);
        cu_guest_rec = cfk_rec;
        cu_guest.kept = 1;
        if (!cr_safe && !cfs_restore_lock && (s = cfk_store_for(CF_PART_CHORD)) >= 0 && cfk_rec.check != cfk_st[s].saved)
            (void)cfk_write((uint32_t)s, &cfk_rec, ST_NOERASE);
    }
    cu_guest.edited = cu.edited[CF_PART_CHORD];
    cu_guest.was = cf_snd[CF_PART_CHORD];
    cu_guest.own = cfk_own[CF_PART_CHORD];
    cu_guest.follow = 0;
    cu_guest.away = 0;
    cfps_ref_of(&cu_guest_ref, &cf_snd[CF_PART_CHORD]);
    cu_guest.e = (uint8_t)e;
    cu_guest.pos = (uint8_t)pos;
    fm1_irq_off();
    cf_stage[CF_PART_CHORD].ready = 0;
    cu_guest.on = 1;
    fm1_irq_on();
    sq_snd_poll();
    guest_said(cf_snd[CF_PART_CHORD].name, " is here\nhold [HOME]: back");
}
static void guest_tweak(void)                    /* the sound is back: the very tweak it had, were it not in its store */
{
    const cfk_rec_t *r = &cu_guest_rec;
    track_t *t = &trk[CF_PART_CHORD];
    const eng_deep_t *d = cfk_deep(t);
    cu.edited[CF_PART_CHORD] = cu_guest.edited;
    if (cu_guest.kept && r->blen == (d ? d->blob_size : 0u)) {
        uint32_t i;
        fm1_irq_off();
        for (i = 0; i < P_COUNT; i++)
            if (!param_kept(i))
                t->p[i] = r->p[i];
        fm1_irq_on();
        if (d)
            d->blob_set(t, r->blob);
        cfk_on[CF_PART_CHORD] = 1;
    }
}
/* PRESETS turned or an editor opened with the guest there: it is the chosen sound now, as if PRESETS had come to it */
static void guest_keep(void)
{
    if (!cu_guest.on)
        return;
    cu_guest.on = 0;
    ui_snd_heard(CF_PART_CHORD);
    cu_guest.away = cfk_own[CF_PART_CHORD] == cu_guest.own;   /* (another pattern's place meanwhile: no way back) */
    if (cs.env_link)
        cf_env_follow();
}
static int guest_return(void)                    /* .. and back to the sound from before it: 0 when it is gone */
{
    uint32_t e, pos;
    if (!cfps_ref_where(&cu_guest_ref, &e, &pos))
        return 0;
    cf_pool_load(CF_PART_CHORD, e, pos);
    ui_snd_heard(CF_PART_CHORD);
    guest_tweak();
    if (cs.env_link)
        cf_env_follow();
    guest_said(cf_snd[CF_PART_CHORD].name, " is back");
    return 1;
}
static void guest_out(void)
{
    cf_snd_t *n = &cf_snd[CF_PART_CHORD];
    cu_guest.on = 0;
    cu_guest.back = 1;
    sq_snd_poll();                               /* (the sound chosen, or the pattern's now, with its tweak) */
    cu_guest.back = 0;
    if (cfk_own[CF_PART_CHORD] == cu_guest.own && n->engine == cu_guest.was.engine && n->pos == cu_guest.was.pos) {
        guest_tweak();
    } else {
        cu_guest.follow = 1;                     /* (another pattern's sound meanwhile) */
    }
    if (cu_guest.follow && cs.env_link)
        cf_env_follow();
    guest_said(n->name, " is back");
}
/* the sequencer's screens work on the sound that is away: not with the guest there. An editor, SAVE: on the guest, chosen */
static int guest_bars(uint32_t scr)
{
    if (!cu_guest.on)
        return 0;
    if (sq_screen(scr)) {
        cf_message("First hold [HOME]:\nyour sound comes back");
        return 1;
    }
    if (scr == SCR_ENV || scr == SCR_EDIT || scr == SCR_SAVE)
        guest_keep();
    return 0;
}
static void guest_home(void) { cu_guest.hold = cu.scr == SCR_HOME ? (cu.now ? cu.now : 1u) : 0u; }   /* HOME went down */
static void guest_poll(void)                     /* every frame: HOME held */
{
    uint32_t oct = (1u << panel.btn[B_OCTDN]) | (1u << panel.btn[B_OCTUP]);
    if (cu_guest.away && cfk_own[CF_PART_CHORD] != cu_guest.own)
        cu_guest.away = 0;                       /* (another pattern's sound: the way back was not from there) */
    if (!cu_guest.hold)
        return;
    if (!((fm1_in.buttons >> panel.btn[B_HOME]) & 1u) || (fm1_in.buttons & oct) || cu.upd_left || cu.scr != SCR_HOME) {
        cu_guest.hold = 0;                       /* (let go early; or the update's three buttons) */
        return;
    }
    if (cu.now - cu_guest.hold < GUEST_HOLD_MS)
        return;
    cu_guest.hold = 0;
    if (sqk.on || cf_sn.sq_rec != 0xFFu)
        cf_message("First stop recording:\npress [REC]");
    else if (cu_guest.on)
        guest_out();
    else if (cu_guest.away && guest_return())
        cu_guest.away = 0;
    else
        guest_in();
}
