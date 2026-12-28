/* SPDX-License-Identifier: GPL-3.0-only */
/* Device side of RemoteFM1 protocol 2, implemented from its public wire format:
 * https://github.com/Quixotic7/RemoteFM1/blob/main/docs/PROTOCOL.md
 *
 * USB MIDI SysEx only. The LCD is written directly (the 115200-byte RGB565
 * shadow doesn't fit); hosts negotiate RAW, FILL, PAL and RLE without COPY/HOLD.
 * All protocol state is owned by the main loop. The audio ISR reads active. */
enum {
    CFR_HELLO = 0x01, CFR_SESSION = 0x10, CFR_LEDS = 0x11, CFR_TILES = 0x12,
    CFR_PANEL_REQ = 0x13, CFR_TOUCH = 0x14,
    CFR_HELLO_R = 0x41, CFR_ACK = 0x46, CFR_FRAME_ACK = 0x52, CFR_PANEL_R = 0x53,
    CFR_MIDI_IN = 0x54,
    CFR_BODY_MAX = 1024, CFR_PANEL_MS = 500,
    CFR_RAW = 0, CFR_FILL = 1, CFR_PAL = 2, CFR_RLE = 3,
    CFR_END = 1, CFR_DECODE_ERR = 1, CFR_RESET = 2,
    CFR_TOUCH_VEL = 1, CFR_TOUCH_PRESS = 2
};

static uint8_t cfr_body[CFR_BODY_MAX] __attribute__((section(".pool")));
static struct {
    uint32_t last_rx, last_panel, last_master, usb_epoch;
    uint32_t keys, buttons, key_taps, button_taps;
    uint32_t frame_bytes, frame_ticks;
    uint16_t enc[7], sent_enc[7], master, sent_master, frame;
    uint16_t keepalive;
    uint8_t frame_open, status, touch;
    uint8_t midi[64], midi_len;
#ifdef CR_SENSE_KEYS
    uint32_t pressure_poll, pressure_ms[20];
    uint8_t pressure[20];
#endif
} cfr_state = {.status = CFR_RESET};

#if BOARD_SMK37
#include "cf_smkr.c"             /* this panel as an FM-1's */
#define CFR_IN rsm.in
#define CFR_ROOM(n) (usb.config && !tx_stall && tx_room() > TX_KEEP + (n))
#define CFR_SX_ROOM(n) (SXQ - (so_w - so_r) >= (n))
#else
#define CFR_IN fm1_in
#endif

static uint32_t cfr_rd16(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8;
}

static void cfr_wr16(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void cfr_wr32(uint8_t *p, uint32_t value)
{
    cfr_wr16(p, value);
    cfr_wr16(p + 2, value >> 16);
}

static void cfr_send(uint8_t cmd, const uint8_t *body, uint32_t size)
{
    /* Longest reply is HELLO_R, 67 bytes. */
    uint8_t wire[84] = {0xF0, 0x7D, 0x52, 0x46, cmd};
    uint32_t out = 5;
    while (size) {
        uint32_t count = size < 7 ? size : 7;
        uint32_t mask = out++;
        for (uint32_t i = 0; i < count; i++) {
            wire[mask] |= (uint8_t)((body[i] >> 7) << i);
            wire[out++] = body[i] & 0x7F;
        }
        size -= count;
        body += count;
    }
    wire[out++] = 0xF7;
    ota_wire_send(wire, out);
}

static void cfr_hello(void)
{
    static const char version[] = FELUCCA_VERSION, 
#if BOARD_SMK37
        identity[] = "FM-1_930";                 /* (to a host this is an FM-1; the updater knows the model) */
#else
        identity[] = FELUCCA_ID;
#endif
    const char *ver = version;
#if BOARD_SMK37
    if (!memcmp(version, "Coral37 ", 8u))
        ver += 8;
#endif
    if (sizeof version > 12u && !memcmp(version, "CoralFlower ", 12u))
        ver += 12;
    uint8_t body[67] = "RemoteFM1";
    uint32_t caps = (1u << 2) | (1u << 3) | (1u << 5) | (1u << 6) | (1u << 9);
#if defined(CR_SENSE_KEYS) || BOARD_SMK37
    caps |= 1u << 10;
#endif
    body[16] = 2;
    for (uint32_t i = 0; i < 8u && ver[i]; i++)
        body[17 + i] = body[59 + i] = (uint8_t)ver[i];
    body[25] = (usb.config ? 1u : 0u) | 4u;
    body[27] = LCD_BAUD;
#if FELUCCA_FLASH
    body[28] = flash_ok ? 0u : 0xFEu;
#endif
    cfr_wr16(body + 29, SXQ);
    cfr_wr16(body + 39, CFR_BODY_MAX);
    for (uint32_t i = 0; i < 8u && i < sizeof identity - 1u; i++)
        body[43 + i] = (uint8_t)identity[i];
    cfr_wr16(body + 51, 240);
    cfr_wr16(body + 53, 240);
    cfr_wr16(body + 55, caps);
    body[57] = 2;
    body[58] = cf_remote_active;
    cfr_send(CFR_HELLO_R, body, sizeof body);
}

static void cfr_leds(const uint8_t *body)
{
#if BOARD_SMK37
    rsm_leds(body);
#else
    uint32_t irq = irq_save();
    for (uint32_t i = 0; i < 11u; i++) {
        fm1_led[i] = body ? body[i] : 0;
        fm1_led_dim2[i] = body ? body[11u + i] : 0;
        fm1_led_dim[i] = body ? body[22u + i] : 0;
        fm1_led_faint[i] = body ? body[33u + i] : 0;
    }
    if (body && (body[44] & 1u))
        fm1_led[8] |= 2u;
    irq_restore(irq);
#endif
}

static int cfr_midi(uint32_t status, uint32_t a, uint32_t b)
{
    uint32_t irq = irq_save();
#if BOARD_SMK37
    int ready = CFR_ROOM(1u);
#else
    int ready = usb.config && mo_w - mo_r < MQ;
#endif
    if (ready)
        midi_out_event((status >> 4) | status << 8 | a << 16 | b << 24);
    irq_restore(irq);
    return ready;
}

static void cfr_midi_flush(void)
{
#if BOARD_SMK37
    if (!CFR_SX_ROOM(28u))
        return;                                  /* (a host that does not read: never wait for it) */
#endif
    if (cfr_state.midi_len) {
        cfr_send(CFR_MIDI_IN, cfr_state.midi, cfr_state.midi_len);
        cfr_state.midi_len = 0;
    }
}

static void cf_remote_midi_in(uint32_t pkt)
{
    uint32_t status = (pkt >> 8) & 255u;
    uint32_t n;
    if (!cf_remote_active)
        return;
    if (status == 0xF8 || status == 0xFA || status == 0xFB || status == 0xFC)
        n = 1;
    else if (status >= 0x80 && status < 0xF0)
        n = (status >> 4) == 0xC || (status >> 4) == 0xD ? 2 : 3;
    else
        return;
    if (cfr_state.midi_len + n > sizeof cfr_state.midi)
        cfr_midi_flush();
#if BOARD_SMK37
    if (cfr_state.midi_len + n > sizeof cfr_state.midi)
        return;
#endif
    while (n--) {
        pkt >>= 8;
        cfr_state.midi[cfr_state.midi_len++] = (uint8_t)pkt;
    }
}

static uint32_t cfr_master(void)
{
    int32_t v;
#ifdef FM1_INPUT_ANALOG
    if (fm1_an.con)
        v = fm1_an.mvalid ? fm1_an.master : -1;
    else
#endif
        v = fm1_adc_read(FM1_ADC_MASTER);
    if (v >= 0 && v <= 1023)
        cfr_state.master = (uint16_t)v;
    return cfr_state.master;
}

static void cfr_master_send(uint32_t now)
{
    uint32_t sent = cfr_state.sent_master;
    if (sent != 0xFFFFu && now - cfr_state.last_master < 5u)
        return;
    uint32_t master = cfr_master();
    if (master + 2u > sent && master < sent + 2u)
        return;
    uint32_t irq = irq_save();
#if BOARD_SMK37
    if (CFR_ROOM(2u)) {
#else
    if (usb.config && mo_w - mo_r <= MQ - 2u) {
#endif
        uint32_t value = master << 4;
        midi_out_event(0xBE0Bu | 7u << 16 | (value >> 7) << 24);
        midi_out_event(0xBE0Bu | 39u << 16 | (value & 127u) << 24);
        cfr_state.sent_master = (uint16_t)master;
        cfr_state.last_master = now;
    }
    irq_restore(irq);
}

static void cfr_panel(void)
{
    uint8_t body[25] = {0};
    cfr_wr32(body, cf_remote_active ? cfr_state.keys : CFR_IN.notes);
    cfr_wr16(body + 4, cf_remote_active ? cfr_state.buttons : CFR_IN.buttons);
    for (uint32_t i = 0; i < 7u; i++)
        cfr_wr16(body + 6 + 2 * i, cf_remote_active ? cfr_state.sent_enc[i] : cfr_state.enc[i]);
    cfr_wr16(body + 20, cfr_master());
    body[24] = cf_remote_active ? 1u | (cfr_state.touch << 1) : 0;
    cfr_send(CFR_PANEL_R, body, sizeof body);
    cfr_state.last_panel = fm1_ms;
}

static void cfr_touch(uint32_t flags)
{
#ifdef CR_SENSE_KEYS
    uint32_t irq = irq_save();
    cfr_state.touch = flags & (CFR_TOUCH_VEL | CFR_TOUCH_PRESS);
    cf_sense_config(cfr_state.touch != 0, (cfr_state.touch & CFR_TOUCH_VEL) != 0, 3);
    irq_restore(irq);
    memset(cfr_state.pressure, 0, sizeof cfr_state.pressure);
#elif BOARD_SMK37
    cfr_state.touch = flags & (CFR_TOUCH_VEL | CFR_TOUCH_PRESS);   /* (these keys have no pressure: none is sent) */
#else
    (void)flags;
#endif
}

static void cf_remote_end(void)
{
    if (!cf_remote_active)
        return;
    cfr_state.midi_len = 0;
    cfr_state.frame_open = 0;
    cfr_state.status = CFR_RESET;
    cfr_leds(0);
    cf_remote_transition(0);
}

static void cfr_start(uint32_t keepalive)
{
    if (cf_remote_active) {
        /* Drop unsent events from the previous session. */
        uint32_t irq = irq_save();
#if BOARD_SMK37
        tx_discard();
        tx_all_off(0xFFFFu);
        rsm_new();
#else
        mo_r = mo_w;
#endif
        irq_restore(irq);
    } else {
        cf_remote_transition(1);
    }
    cfr_touch(0);
    cfr_leds(0);
#if BOARD_SMK37
    if (!keepalive || keepalive > RSM_KEEPALIVE_MS)
        keepalive = RSM_KEEPALIVE_MS;
#endif
    cfr_state.keepalive = (uint16_t)keepalive;
    cfr_state.usb_epoch = cf_remote_usb_epoch;
    cfr_state.keys = CFR_IN.notes;
    cfr_state.buttons = CFR_IN.buttons;
    cfr_state.key_taps = cfr_state.button_taps = 0;
    cfr_state.midi_len = 0;
    cfr_state.frame_open = 0;
    cfr_state.status = CFR_RESET;
    cfr_state.sent_master = 0xFFFFu;
    for (uint32_t i = 0; i < 7u; i++)
        cfr_state.sent_enc[i] = cfr_state.enc[i];
    cfr_master();
    lcd_fill(0, 0, 240, 240, 0);
}

static uint32_t cfr_pal_index(const uint8_t *row, uint32_t x, uint32_t bpp)
{
    uint32_t bit = x * bpp;
    return (row[bit >> 3] >> (8u - bpp - (bit & 7u))) & ((1u << bpp) - 1u);
}

static uint16_t cfr_color(const uint8_t *p)
{
    /* RAM bytes in panel transfer order: high RGB565 byte first. */
    return (uint16_t)(p[0] | p[1] << 8);
}

/* Return encoded bytes consumed, or -1 on malformed/unsupported input.
 * Validate a complete rectangle before sending any of its pixels. */
static int cfr_rect(const uint8_t *p, uint32_t left)
{
    if (left < 5u)
        return -1;
    uint32_t x = p[0], y = p[1], w = p[2], h = p[3], enc = p[4];
    uint32_t pixels = w * h, size = 0, colors = 0, bpp = 0, stride = 0, base = 0;
    if (!w || !h || x + w > 240u || y + h > 240u)
        return -1;
    p += 5;
    left -= 5;
    switch (enc) {
    case CFR_RAW:
        size = 2u * pixels;
        break;
    case CFR_FILL:
        size = 2u;
        break;
    case CFR_PAL:
        if (!left || p[0] < 2u || p[0] > 16u)
            return -1;
        colors = p[0];
        bpp = colors <= 2u ? 1u : colors <= 4u ? 2u : 4u;
        stride = (w * bpp + 7u) / 8u;
        base = 1u + 2u * colors;
        size = base + stride * h;
        if (size > left)
            return -1;
        for (uint32_t j = 0; j < h; j++)
            for (uint32_t i = 0; i < w; i++)
                if (cfr_pal_index(p + base + j * stride, i, bpp) >= colors)
                    return -1;
        break;
    case CFR_RLE:
        for (uint32_t remaining = pixels; remaining;) {
            if (left - size < 3u || (uint32_t)p[size] + 1u > remaining)
                return -1;
            remaining -= (uint32_t)p[size] + 1u;
            size += 3u;
        }
        break;
    default:
        return -1;
    }
    if (size > left)
        return -1;
    if (!cf_remote_active)
        return (int)(size + 5u);

    if (enc == CFR_FILL) {
        lcd_fill(x, y, w, h, (uint16_t)((p[0] << 8) | p[1]));
        return (int)(size + 5u);
    }
    uint32_t run = 0, color = 0;
    const uint8_t *rle = p;
    for (uint32_t row = 0; row < h;) {
        uint32_t rows = h - row < 16u ? h - row : 16u;
        uint16_t *dma = fb_dma[(row / 16u) & 1u];
        lcd_sync();
        for (uint32_t j = 0; j < rows; j++) {
            for (uint32_t i = 0; i < w; i++) {
                switch (enc) {
                case CFR_RAW:
                    color = cfr_color(p + 2u * ((row + j) * w + i));
                    break;
                case CFR_PAL:
                    color = cfr_color(p + 1u + 2u * cfr_pal_index(p + base + (row + j) * stride, i, bpp));
                    break;
                case CFR_RLE:
                    if (!run) {
                        run = (uint32_t)rle[0] + 1u;
                        color = cfr_color(rle + 1);
                        rle += 3;
                    }
                    run--;
                    break;
                }
                dma[j * w + i] = (uint16_t)color;
            }
        }
        lcd_blit(x, y + row, w, rows, dma);
        row += rows;
    }
    return (int)(size + 5u);
}

static void cfr_tiles(const uint8_t *p, uint32_t n)
{
    if (n < 4) {
        cfr_state.status |= CFR_DECODE_ERR;
        return;
    }
    uint32_t frame = cfr_rd16(p), flags = p[2], count = p[3], at = 4;
    uint32_t begin = fm1_ticks();
    if (!cfr_state.frame_open || frame != cfr_state.frame) {
        if (cfr_state.frame_open)
            cfr_state.status |= CFR_DECODE_ERR;
        cfr_state.frame = (uint16_t)frame;
        cfr_state.frame_bytes = cfr_state.frame_ticks = 0;
        cfr_state.frame_open = 1;
    }
    cfr_state.frame_bytes += n;
    while (count--) {
        int len = cfr_rect(p + at, n - at);
        if (len < 0) {
            cfr_state.status |= CFR_DECODE_ERR;
            break;
        }
        at += (uint32_t)len;
    }
    if (at != n)
        cfr_state.status |= CFR_DECODE_ERR;
    if (cf_remote_active)
        lcd_sync();
    cfr_state.frame_ticks += fm1_ticks() - begin;
    if (flags & CFR_END) {
        uint8_t ack[12] = {0};
        cfr_wr16(ack, frame);
        ack[2] = cfr_state.status;
        cfr_wr32(ack + 3, cfr_state.frame_ticks / FM1_TICKS_PER_US);
        cfr_wr32(ack + 7, cfr_state.frame_bytes);
        cfr_send(CFR_FRAME_ACK, ack, sizeof ack);
        cfr_state.status = 0;
        cfr_state.frame_open = 0;
    }
}

static int cf_remote_sysex(const uint8_t *p, uint32_t n)
{
    if (n < 4 || p[0] != 0xF0 || p[1] != 0x7D || p[2] != 0x52 || p[3] != 0x46)
        return 0;
    if (n < 6 || (p[4] & 0x80) || p[n - 1u] != 0xF7)
        return 1;

    if (cf_remote_active && (!usb.config || usb.suspended || cf_remote_usb_epoch != cfr_state.usb_epoch))
        cf_remote_end();

    uint32_t size = 0;
    for (uint32_t at = 5; at < n - 1u;) {
        uint32_t mask = p[at++];
        uint32_t count = n - 1u - at;
        if (count > 7u)
            count = 7u;
        if (!count || mask >= (1u << count) || size + count > sizeof cfr_body)
            return 1;
        for (uint32_t i = 0; i < count; i++) {
            uint32_t value = p[at++];
            if (value & 0x80)
                return 1;
            cfr_body[size++] = (uint8_t)(value | (((mask >> i) & 1u) << 7));
        }
    }
    cfr_state.last_rx = fm1_ms;
    switch (p[4]) {
    case CFR_HELLO:
        cfr_hello();
        break;
    case CFR_SESSION:
        if (!size)
            break;
        if (cfr_body[0] && usb.config && !usb.suspended) {
            cfr_start(size >= 3 ? cfr_rd16(cfr_body + 1) : 0);
            cfr_send(CFR_ACK, 0, 0);
            cfr_panel();
            cfr_master_send(fm1_ms);
        } else if (cfr_body[0] == 0) {
            cf_remote_end();
            cfr_send(CFR_ACK, 0, 0);
        }
        break;
    case CFR_LEDS:
        if (cf_remote_active && size >= 45u)
            cfr_leds(cfr_body);
        break;
    case CFR_TILES:
        cfr_tiles(cfr_body, size);
        break;
    case CFR_PANEL_REQ:
        cfr_panel();
        break;
    case CFR_TOUCH:
        if (cf_remote_active && size) {
            cfr_touch(cfr_body[0]);
            cfr_panel();
        }
        break;
    }
    return 1;
}

static void cf_remote_tick(void)
{
    uint32_t now = fm1_ms;
    if (!cf_remote_active)
        return;
    if (!usb.config || usb.suspended || cf_remote_usb_epoch != cfr_state.usb_epoch ||
        (cfr_state.keepalive && now - cfr_state.last_rx >= cfr_state.keepalive)) {
        cf_remote_end();
        return;
    }

#if BOARD_SMK37
    rsm_poll(now, cfr_state.keys);
#endif
    uint32_t irq = irq_save();
    uint32_t keys = CFR_IN.notes, buttons = CFR_IN.buttons;
    cfr_state.key_taps |= CFR_IN.notes_pressed & ~keys & ~cfr_state.keys;
    cfr_state.button_taps |= CFR_IN.pressed & ~buttons & ~cfr_state.buttons;
    CFR_IN.notes_pressed = CFR_IN.pressed = CFR_IN.released = 0;
    for (uint32_t i = 0; i < 7u; i++) {
        cfr_state.enc[i] = (uint16_t)(cfr_state.enc[i] + CFR_IN.enc_steps[i]);
        CFR_IN.enc_steps[i] = 0;
    }
    irq_restore(irq);

#ifdef CR_SENSE_KEYS
    if ((cfr_state.touch & CFR_TOUCH_PRESS) && now - cfr_state.pressure_poll >= 5u) {
        cfr_state.pressure_poll = now;
        cr_sense_pressure_poll(now, 0);
    }
#endif
    for (uint32_t k = 0; k < 27u; k++) {
        uint32_t bit = 1u << k;
        if (((keys | cfr_state.key_taps) ^ cfr_state.keys) & bit) {
            int on = ((keys | cfr_state.key_taps) & bit) != 0;
            uint32_t velocity = 100;
#ifdef CR_SENSE_KEYS
            if (on && (keys & bit) &&
                ((cfr_state.touch & CFR_TOUCH_VEL) || ((cfr_state.touch & CFR_TOUCH_PRESS) && k < 20u))) {
                uint32_t sensed = cr_sense_take(k);
                if (!sensed && fm1_ticks() - fm1_in.note_t0[k] < 18u * 1000u * FM1_TICKS_PER_US)
                    continue;
                if (sensed && (cfr_state.touch & CFR_TOUCH_VEL))
                    velocity = sensed;
            }
#elif BOARD_SMK37
            if (cfr_state.touch & CFR_TOUCH_VEL)
                velocity = rsm.vel[k];
#endif
            if (!cfr_midi(on ? 0x9F : 0x8F, 53u + k, on ? velocity : 0))
                return;
            cfr_state.keys ^= bit;
            cfr_state.key_taps &= ~bit;
#ifdef CR_SENSE_KEYS
            if (k < 20u) {
                cfr_state.pressure[k] = 0;
                cfr_state.pressure_ms[k] = now;
            }
#endif
        }
#ifdef CR_SENSE_KEYS
        if (k < 20u && (keys & cfr_state.keys & bit) && (cfr_state.touch & CFR_TOUCH_PRESS) &&
            now - cfr_state.pressure_ms[k] >= 10u) {
            uint32_t pressure = cr_sense_at[k], prev = cfr_state.pressure[k];
            if (pressure >= prev + 2u || pressure + 2u <= prev || (!pressure && prev)) {
                if (!cfr_midi(0xAF, 53u + k, pressure))
                    return;
                cfr_state.pressure[k] = (uint8_t)pressure;
                cfr_state.pressure_ms[k] = now;
            }
        }
#endif
    }
    for (uint32_t b = 0; b < 14u; b++) {
        uint32_t bit = 1u << b;
        if (((buttons | cfr_state.button_taps) ^ cfr_state.buttons) & bit) {
            int on = ((buttons | cfr_state.button_taps) & bit) != 0;
            if (!cfr_midi(on ? 0x9E : 0x8E, b, on ? 127u : 0u))
                return;
            cfr_state.buttons ^= bit;
            cfr_state.button_taps &= ~bit;
        }
    }
    for (uint32_t i = 0; i < 7u; i++) {
        while (cfr_state.enc[i] != cfr_state.sent_enc[i]) {
            int delta = (int16_t)(cfr_state.enc[i] - cfr_state.sent_enc[i]);
            delta = delta > 63 ? 63 : delta < -63 ? -63 : delta;
            if (!cfr_midi(0xBE, 16u + i, (uint32_t)(64 + delta)))
                return;
            cfr_state.sent_enc[i] = (uint16_t)(cfr_state.sent_enc[i] + delta);
        }
    }
    cfr_master_send(now);
    cfr_midi_flush();
#if BOARD_SMK37
    if (!CFR_SX_ROOM(16u))
        return;
#endif
    if (now - cfr_state.last_panel >= CFR_PANEL_MS)
        cfr_panel();
}
