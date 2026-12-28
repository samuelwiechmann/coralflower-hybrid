/* SPDX-License-Identifier: GPL-3.0-only
 * RemoteFM1 protocol integration: the host sends actual 7-in-8 SysEx and
 * observes the device's wire replies. Protocol reference:
 * https://github.com/Quixotic7/RemoteFM1/blob/main/docs/PROTOCOL.md
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static unsigned checks, failures;
#define CHECK(c, text) do { ++checks; if (!(c)) { ++failures; \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, text); } } while (0)

/* Independent host codec, so framing and high-bit handling are exercised. */
static unsigned host_encode(uint8_t cmd, const uint8_t *body, unsigned n, uint8_t *out)
{
    unsigned i, j, k = 0;
    out[k++] = 0xf0; out[k++] = 0x7d; out[k++] = 0x52; out[k++] = 0x46; out[k++] = cmd;
    for (i = 0; i < n; ) {
        unsigned mask = 0, count = n - i < 7 ? n - i : 7;
        for (j = 0; j < count; j++) mask |= (body[i + j] >> 7) << j;
        out[k++] = (uint8_t)mask;
        for (j = 0; j < count; j++) out[k++] = body[i + j] & 127;
        i += count;
    }
    out[k++] = 0xf7;
    return k;
}
static unsigned host_decode(const uint8_t *wire, unsigned n, uint8_t *body)
{
    unsigned i = 5, k = 0;
    if (n < 6 || wire[0] != 0xf0 || wire[1] != 0x7d || wire[2] != 0x52 || wire[3] != 0x46 || wire[n - 1] != 0xf7) return 0;
    while (i < n - 1) {
        unsigned mask = wire[i++], j;
        for (j = 0; j < 7 && i < n - 1; j++) body[k++] = wire[i++] | (((mask >> j) & 1) << 7);
    }
    return k;
}

#define FELUCCA_VERSION "CoralFlower 0.8.0"
#define FELUCCA_ID "FM-1_123"
#define LCD_BAUD 4
#define SXQ 960
#define MQ 256u
#define FM1_ADC_MASTER 0
#define FM1_TICKS_PER_US 24u
#define CR_SENSE_KEYS 1
static struct { int config, suspended; uint32_t resets; } usb = {1, 0, 0};
static volatile uint32_t fm1_ms, cf_remote_usb_epoch;
static struct { uint32_t notes, buttons, notes_pressed, pressed, released; int16_t enc_steps[7]; uint32_t note_t0[27]; } fm1_in;
static uint8_t fm1_led[11], fm1_led_dim2[11], fm1_led_dim[11], fm1_led_faint[11];
static uint16_t fb_dma[2][240 * 16], screen[240 * 240];
static uint32_t mo_w, mo_r, midi[MQ], transitions_on, transitions_off;
static uint32_t writes, blits, first_dma_word;
static uint8_t cr_sense_at[27], sense_velocity;
static void cf_sense_config(int on, int velocity, int curve) { (void)on; (void)velocity; (void)curve; }
static void cr_sense_pressure_poll(uint32_t now, int unused) { (void)now; (void)unused; }
static uint32_t cr_sense_take(uint32_t key) { (void)key; return sense_velocity; }
static volatile uint8_t cf_remote_active;
static uint8_t replies[64][128];
static unsigned reply_len[64], reply_count;
static uint32_t irq_save(void) { return 0; }
static void irq_restore(uint32_t n) { (void)n; }
static uint32_t fm1_ticks(void) { return fm1_ms * 24000u; }
static int32_t fm1_adc_read(uint32_t ch) { (void)ch; return 512; }
static void midi_out_event(uint32_t p) { midi[mo_w++ % MQ] = p; }
static int ota_wire_send(const uint8_t *p, uint32_t n) {
    if (reply_count >= 64 || n > sizeof replies[0]) abort();
    memcpy(replies[reply_count], p, n); reply_len[reply_count++] = n; return 1;
}
static void lcd_sync(void) {}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) {
    writes++;
    for (uint32_t j = 0; j < h; j++) for (uint32_t i = 0; i < w; i++) screen[(y+j)*240+x+i] = c;
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p) {
    writes++; blits++; first_dma_word = p[0];
    for (uint32_t j = 0; j < h; j++) for (uint32_t i = 0; i < w; i++) screen[(y+j)*240+x+i] = (uint16_t)((p[j*w+i] >> 8) | (p[j*w+i] << 8));
}
static void cf_remote_transition(int active) { cf_remote_active = (uint8_t)active; if (active) transitions_on++; else transitions_off++; }
#include "../firmware/src/cf_remote.c"

static void send_cmd(uint8_t cmd, const uint8_t *p, unsigned n) {
    uint8_t wire[1200]; unsigned len = host_encode(cmd, p, n, wire);
    CHECK(cf_remote_sysex(wire, len) == 1, "RemoteFM1 wire message recognized");
}
static unsigned find_reply(unsigned from, uint8_t cmd, uint8_t *body) {
    for (unsigned i = from; i < reply_count; i++) if (replies[i][4] == cmd) return host_decode(replies[i], reply_len[i], body);
    return 0;
}
int main(void) {
    uint8_t body[128], start[] = {1, 0xb8, 0x0b}, stop[] = {0};
    unsigned at;
    send_cmd(1, NULL, 0);
    CHECK(find_reply(0, 0x41, body) == 67, "HELLO_R has Android host's 67-byte layout");
    CHECK(!memcmp(body, "RemoteFM1", 9) && body[16] == 2, "HELLO identifies protocol 2");
    CHECK(body[51] == 240 && body[53] == 240, "HELLO advertises 240x240 screen");
    at = reply_count; send_cmd(0x10, start, sizeof start);
    CHECK(cf_remote_active && transitions_on == 1, "SESSION takes over");
    CHECK(find_reply(at, 0x53, body) == 25 && (body[24] & 1), "takeover publishes active panel snapshot");
    CHECK(reply_count >= at + 2 && replies[at][4] == 0x46, "takeover acknowledges first");
    cf_remote_midi_in(0x643c9009u);
    fm1_in.enc_steps[2] = 70; fm1_in.notes = 1; fm1_ms = 5; cf_remote_tick();
    CHECK(mo_w >= 5, "panel events and initial master sent");
    int key = 0, enc63 = 0, enc7 = 0;
    for (unsigned i = 0; i < mo_w; i++) {
        uint32_t p = midi[i];
        if ((p & 0xffffff00u) == 0x64359f00u) key++;
        if ((p & 0xffffff00u) == 0x7f12be00u) enc63++;
        if ((p & 0xffffff00u) == 0x4712be00u) enc7++;
    }
    CHECK(key && enc63 && enc7, "key and split encoder deltas use RemoteFM1 MIDI mapping");
    { uint8_t tile[] = {0x34, 0x12, 1, 1, 2, 3, 2, 2, 1, 0xf8, 0};
      at = reply_count; send_cmd(0x12, tile, sizeof tile);
      CHECK(screen[3*240+2] == 0xf800 && screen[4*240+3] == 0xf800, "FILL frame reaches screen");
      CHECK(find_reply(at, 0x52, body) == 12 && body[0] == 0x34 && body[1] == 0x12 && !(body[2] & 1), "FRAME_ACK reports frame without decode error"); }
    { uint8_t raw[] = {0x36, 0x12, 1, 1, 10, 10, 2, 1, 0, 0x12, 0x34, 0xab, 0xcd};
      at = reply_count; send_cmd(0x12, raw, sizeof raw);
      CHECK(screen[10*240+10] == 0x1234 && screen[10*240+11] == 0xabcd, "RAW pixels preserve RGB565 order");
      CHECK(first_dma_word == 0x3412, "RAW DMA memory holds panel byte order");
      CHECK(find_reply(at, 0x52, body) == 12 && !(body[2] & 1), "RAW frame acknowledged"); }
    { uint8_t pal[] = {0x37, 0x12, 1, 1, 20, 10, 3, 2, 2, 3, 0xf8, 0, 0x07, 0xe0, 0, 0x1f, 0x18, 0x90};
      send_cmd(0x12, pal, sizeof pal);
      CHECK(screen[10*240+20] == 0xf800 && screen[10*240+21] == 0x07e0 && screen[10*240+22] == 0x001f &&
            screen[11*240+20] == 0x001f && screen[11*240+21] == 0x07e0 && screen[11*240+22] == 0xf800,
            "PAL indices are MSB-first and restart at each row"); }
    { uint8_t rle[] = {0x38, 0x12, 1, 1, 30, 10, 2, 17, 3, 16, 0x12, 0x34, 16, 0xab, 0xcd};
      unsigned before = blits; send_cmd(0x12, rle, sizeof rle);
      CHECK(blits == before + 2, "tall RLE rectangle is drawn in two stripes");
      CHECK(screen[10*240+30] == 0x1234 && screen[18*240+30] == 0x1234 &&
            screen[18*240+31] == 0xabcd && screen[26*240+31] == 0xabcd,
            "RLE runs cross rows and stripe boundaries"); }
    { uint8_t badpal[] = {0x39, 0x12, 1, 1, 40, 10, 1, 1, 2, 3, 0, 0, 0, 1, 0, 2, 0xc0};
      unsigned before = writes; at = reply_count; send_cmd(0x12, badpal, sizeof badpal);
      CHECK(writes == before && find_reply(at, 0x52, body) == 12 && (body[2] & 1), "invalid PAL index causes no rectangle write"); }
    { uint8_t badrle[] = {0x3a, 0x12, 1, 1, 40, 10, 1, 1, 3, 1, 0x12, 0x34};
      unsigned before = writes; at = reply_count; send_cmd(0x12, badrle, sizeof badrle);
      CHECK(writes == before && find_reply(at, 0x52, body) == 12 && (body[2] & 1), "overlong RLE run causes no rectangle write"); }
    { uint8_t bad[] = {0x35, 0x12, 1, 1, 239, 0, 2, 1, 1, 0xff, 0xff};
      at = reply_count; send_cmd(0x12, bad, sizeof bad);
      CHECK(find_reply(at, 0x52, body) == 12 && (body[2] & 1), "invalid rectangle reports decode error"); }
    fm1_in.notes = 0; cf_remote_tick();
    CHECK((midi[(mo_w - 1) % MQ] & 0xffffff00u) == 0x00358f00u, "key release reaches host");
    { uint8_t touch[] = {3}; at = reply_count; send_cmd(0x14, touch, sizeof touch);
      CHECK(find_reply(at, 0x53, body) == 25 && (body[24] & 7) == 7, "TOUCH confirms velocity and pressure flags");
      sense_velocity = 91; fm1_in.notes = 2; fm1_ms = 30; cf_remote_tick();
      CHECK((midi[(mo_w - 1) % MQ] & 0xffffff00u) == 0x5b369f00u, "TOUCH velocity reaches key note");
      cr_sense_at[1] = 45; fm1_ms = 40; cf_remote_tick();
      CHECK((midi[(mo_w - 1) % MQ] & 0xffffff00u) == 0x2d36af00u, "TOUCH pressure reaches poly aftertouch");
      fm1_in.notes = 0; cf_remote_tick(); }
    fm1_ms = 505; at = reply_count; cf_remote_tick();
    CHECK(find_reply(at, 0x53, body) == 25, "active panel heartbeat");
    send_cmd(0x10, stop, sizeof stop);
    CHECK(!cf_remote_active && transitions_off == 1, "SESSION stop returns ownership");
    send_cmd(0x10, start, sizeof start); fm1_ms += 3000; cf_remote_tick();
    CHECK(!cf_remote_active && transitions_off == 2, "keepalive timeout returns ownership");
    send_cmd(0x10, start, sizeof start); usb.config = 0; cf_remote_tick();
    CHECK(!cf_remote_active && transitions_off == 3, "USB disconnect returns ownership");
    usb.config = 1; send_cmd(0x10, start, sizeof start); cf_remote_usb_epoch++; cf_remote_tick();
    CHECK(!cf_remote_active && transitions_off == 4, "USB reset returns ownership");
    printf("cf_remote: %u checks, %u failures\n", checks, failures);
    return failures != 0;
}
