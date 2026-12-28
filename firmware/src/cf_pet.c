/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Coral37 contributors */
/* The FM-1's panel for the cats and dogs (eng_animal.c; CORAL_FM1).
 *
 * CAT or DOG as the chord sound: the white keys play single notes, each at its printed place as a piano's, whatever the
 * layout (cf_chord.h CF_ALG_PLAIN); there are no chord buttons then. Eight black keys play a call each, as it was
 * recorded, the ninth (KEYS) gives the call hit last to the white keys, and again their own meow or bark back. A
 * latched chord button is there again with the next sound.
 *
 * HOME held a second, on the main screen: the cat is there at once, a guest. It is no choice of a sound: the
 * settings, the pattern's own sound and the tweak of the sound that was there stay as they are, so HOME held again (or
 * a power-off) brings that sound back as it was. Included by cf_ui.c after cf_dmui.c. */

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
static void guest_pick(uint32_t dog)             /* CAT or DOG: its place in the pool */
{
    uint32_t k;
    for (k = 0; k < ENGINES[ENGI_PET]->npresets; k++)
        if (cb_streq(ENGINES[ENGI_PET]->presets[k].name, dog ? "DOG" : "CAT"))
            cu_guest.pos = (uint8_t)pool_pos_factory(ENGI_PET, k);
}
static void guest_in(void)
{
    sq_snd_poll();                               /* (a sound that came in at the bar line just now: named first) */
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
    guest_pick(0);
    fm1_irq_off();
    cf_stage[CF_PART_CHORD].ready = 0;
    cu_guest.on = 1;
    fm1_irq_on();
    sq_snd_poll();
    cf_message("The cat is here\nhold [HOME]: back");
}
static void guest_out(void)
{
    const cfk_rec_t *r = &cu_guest_rec;
    track_t *t = &trk[CF_PART_CHORD];
    cf_snd_t *n = &cf_snd[CF_PART_CHORD];
    char m[24];
    cu_guest.on = 0;
    cu_guest.back = 1;
    sq_snd_poll();                               /* (the sound chosen, or the pattern's now, with its tweak) */
    cu_guest.back = 0;
    if (cfk_own[CF_PART_CHORD] == cu_guest.own && n->engine == cu_guest.was.engine && n->pos == cu_guest.was.pos) {
        const eng_deep_t *d = cfk_deep(t);
        cu.edited[CF_PART_CHORD] = cu_guest.edited;
        if (cu_guest.kept && r->blen == (d ? d->blob_size : 0u)) {
            uint32_t i;                          /* (the very tweak, were it not in its store) */
            fm1_irq_off();
            for (i = 0; i < P_COUNT; i++)
                if (!param_kept(i))
                    t->p[i] = r->p[i];
            fm1_irq_on();
            if (d)
                d->blob_set(t, r->blob);
            cfk_on[CF_PART_CHORD] = 1;
        }
    } else {
        cu_guest.follow = 1;                     /* (another pattern's sound meanwhile) */
    }
    if (cu_guest.follow && cs.env_link)
        cf_env_follow();
    str_cpy(m, n->name, 13);
    str_cpy(m + str_len(m), " is back", 9);
    cf_message(m);
}
/* PRESETS with the guest there: the other animal; the sounds to choose from stay where they are */
static int guest_presets(int d)
{
    if (!cu_guest.on)
        return 0;
    guest_pick(d > 0);
    sq_snd_poll();
    cf_message(d > 0 ? "The dog is here\nhold [HOME]: back" : "The cat is here\nhold [HOME]: back");
    return 1;
}
/* a screen that works on the sound that is away (the editors, SAVE, SEL, the sequencer): not with the guest there */
static int guest_bars(uint32_t scr)
{
    if (!cu_guest.on || !(sq_screen(scr) || scr == SCR_SEL || scr == SCR_ENV || scr == SCR_EDIT || scr == SCR_SAVE))
        return 0;
    cf_message("First hold [HOME]:\nyour sound comes back");
    return 1;
}
static void guest_home(void) { cu_guest.hold = cu.scr == SCR_HOME ? (cu.now ? cu.now : 1u) : 0u; }   /* HOME went down */
static void guest_poll(void)                     /* every frame: HOME held */
{
    uint32_t oct = (1u << panel.btn[B_OCTDN]) | (1u << panel.btn[B_OCTUP]);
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
    else if (pet_sound())
        cf_message(pet_dog() ? "DOG is your sound now:\nturn PRESETS" : "CAT is your sound now:\nturn PRESETS");
    else
        guest_in();
}
