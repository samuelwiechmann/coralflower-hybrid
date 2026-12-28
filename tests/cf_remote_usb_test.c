/* SPDX-License-Identifier: GPL-3.0-only */
/* Feed endpoint-sized USB MIDI packets into the production EP1 parser. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CF_REMOTE_USB 1
#define FELUCCA_OTA 1
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
static volatile uint8_t cf_remote_active;
static void fm1_delay_ms(uint32_t n) { (void)n; }
#include "../firmware/src/usb.c"

static void send_frame(const uint8_t *wire, size_t n)
{
    uint8_t packet[64] = {0};
    size_t used = 0;
    while (n) {
        size_t count = n > 3 ? 3 : n;
        packet[used] = n > 3 ? 4 : 4 + count;
        memcpy(packet + used + 1, wire, count);
        wire += count;
        n -= count;
        used += 4;
        if (used == sizeof packet || !n) {
            assert(ep1_take(packet, used));
            used = 0;
        }
    }
}

int main(void)
{
    uint8_t probe[] = {0xf0, 0x7d, 0x52, 0x46, 1, 0xf7};
    uint8_t backup[] = {0xf0, 0x7d, 0x46, 0x4c, 1, 0xf7};
    uint8_t update[] = {0xf0, 0x22, 0x24, 0x35, 0x7f, 0xf7};
    uint8_t maximum[CF_REMOTE_SX_MAX + 1];
    send_frame(probe, sizeof probe);
    assert(cf_remote_sx_w == 1 && !sx_ready);
    assert(cf_remote_sx[0].len == sizeof probe && !memcmp(cf_remote_sx[0].bytes, probe, sizeof probe));
    cf_remote_sx_r++;
    memset(maximum, 0x55, sizeof maximum);
    memcpy(maximum, probe, 5);
    maximum[sizeof maximum - 2] = 0xf7;
    send_frame(maximum, sizeof maximum - 1);
    assert(cf_remote_sx_w == 2 && cf_remote_sx[1].len == sizeof maximum - 1);
    cf_remote_sx_r++;
    maximum[sizeof maximum - 2] = 0;
    maximum[sizeof maximum - 1] = 0xf7;
    send_frame(maximum, sizeof maximum);
    assert(cf_remote_sx_w == 2);
    send_frame(backup, sizeof backup);
    assert(cf_remote_sx_w == 2 && sx_ready && sx_frame_len == sizeof backup - 2);
    assert(!memcmp(sx_frame, backup + 1, sx_frame_len));
    sx_ready = 0;
    send_frame(update, sizeof update);
    assert(usb.ota_req && cf_remote_sx_w == 2);
    /* Six short requests fit in one USB transaction but only four receive
     * slots exist. Retry the same packet after some frames have drained. */
    uint8_t burst[48];
    for (unsigned i = 0; i < 6; ++i) {
        uint8_t event[8] = {4, 0xf0, 0x7d, 0x52, 7, 0x46, (uint8_t)(0x10 + i), 0xf7};
        memcpy(burst + 8 * i, event, 8);
    }
    uint32_t start = cf_remote_sx_w;
    assert(!ep1_take(burst, sizeof burst));
    assert(cf_remote_sx_w == start + 4);
    for (unsigned i = 0; i < 4; ++i)
        assert(cf_remote_sx[(start + i) % CF_REMOTE_SX_SLOTS].bytes[4] == 0x10 + i);
    cf_remote_sx_r += 4;
    assert(ep1_take(burst, sizeof burst));
    assert(cf_remote_sx_w == start + 6);
    for (unsigned i = 4; i < 6; ++i)
        assert(cf_remote_sx[(start + i) % CF_REMOTE_SX_SLOTS].bytes[4] == 0x10 + i);
    puts("USB parser: RemoteFM1, maximum frame, oversize rejection, backup and updater passed");
}
