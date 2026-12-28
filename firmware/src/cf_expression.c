/* SPDX-License-Identifier: GPL-3.0-only */
/* Main-loop bridge from physical or simulated key readings to the live player.
 * The matrix, ADC and calibration live in fm1_input.h and cr_sense.c.
 * SMK-37: every key has two contacts, so its velocity is known the moment it is down (hal/smk_input.h key_vel, the
 * factory's curves): nothing to wait for. Its keys have no pressure. */
static uint32_t cf_pressure_keys;   /* physical presses actually accepted by the chord player */
#if BOARD_SMK37
#define CF_KEY_VEL(k) fm1_in.key_vel[SMK_KEY_F3 + (k)]
/* GLO > Velocity's SENS (stored as 3 - SENS, 0..6): + louder for a soft touch, - quieter; 0 the factory's curve */
static uint32_t cf_smk_velocity(uint32_t vel)
{
    int32_t s = 3 - (int32_t)((cs.expression >> 2) & 7u), v = (int32_t)vel;
    if (!v || !(cs.expression & CF_EXPR_VEL))
        return 0;
    v = s > 0 ? 127 - (127 - v) * (4 - s) / 4 : v * (4 + (s < -3 ? -3 : s)) / 4;
    return (uint32_t)clampi(v, 1, 127);
}
#elif !defined(CR_SENSE_KEYS)
static uint8_t cf_sim_velocity[CF_NKEYS], cf_sim_pressure[CF_NKEYS];
#endif

static uint8_t cf_key_strike(unsigned key)
{
    if (!(cs.expression & CF_EXPR_VEL))
        return 0;
#ifdef CR_SENSE_KEYS
    return (uint8_t)cr_sense_take(key);
#elif BOARD_SMK37
    return (uint8_t)cf_smk_velocity(CF_KEY_VEL(key));
#else
    return cf_sim_velocity[key];
#endif
}

static int cf_has_selector(uint32_t keys)
{
    while (keys) {
        unsigned key = __builtin_ctz(keys);
        int idx;
        if (cf_key_role(CU_ALGO, key, &idx) == CF_ROLE_BUTTON)
            return 1;
        keys &= keys - 1u;
    }
    return 0;
}

static int cf_wait_for_strike(unsigned key)
{
#if BOARD_SMK37
    (void)key;
    return 0;
#else
    int idx;
    if ((cf_key_role(CU_ALGO, key, &idx) != CF_ROLE_ROOT && CU_ALGO != CF_ALG_PLAIN) ||
        (cu.scr == SCR_EDIT && cf_key_is_upper(key)) ||
        (cu.scr == SCR_SQ && (squ.pat == SQ_SONGPG || sq_frame_trk(SQ_DRUMS))) ||
        (cu.scr == SCR_SQED && squ.trk == SQ_DRUMS))
        return 0;
#ifdef CR_SENSE_KEYS
    if (cr_sense_land[key])
        return 0;
#else
    if (cf_sim_velocity[key])
        return 0;
#endif
    return fm1_ticks() - CF_KEY_T0(key) < 20000u * FM1_TICKS_PER_US;
#endif
}

static void cf_update_pressure(uint32_t now, uint32_t released)
{
#if BOARD_SMK37
    (void)now;
    (void)released;
    cf_pressure_keys = 0;
    cf_channel_pressure = 0;
#else
    static uint32_t pressure_ms;
#ifdef CR_SENSE_KEYS
    while (released) {
        unsigned key = __builtin_ctz(released);
        cr_sense_land[key] = 0;
        sn_p_on[key] = sn_p_s[key] = cr_sense_at[key] = 0;
        released &= released - 1u;
    }
#endif
    cf_pressure_keys &= now;
    if (!(cs.expression & CF_EXPR_AT) || !cf_pressure_keys) {
        cf_channel_pressure = 0;
    } else if (fm1_ms - pressure_ms >= 5u) {
        uint32_t held = cf_pressure_keys & 0xfffffu;
        uint8_t peak = 0;
        pressure_ms = fm1_ms;
#ifdef CR_SENSE_KEYS
        cr_sense_pressure_poll(fm1_ms, 0);
#endif
        while (held) {
            unsigned key = __builtin_ctz(held);
#ifdef CR_SENSE_KEYS
            uint8_t pressure = cr_sense_at[key];
#else
            uint8_t pressure = cf_sim_pressure[key];
#endif
            if (pressure > peak)
                peak = pressure;
            held &= held - 1u;
        }
        cf_channel_pressure = peak;
    }
#endif
}
