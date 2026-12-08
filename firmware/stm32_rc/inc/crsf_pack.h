#pragma once
#include <stdint.h>
#include "crc8.h"

#define CRSF_RC_FRAME_LEN 26u   /* addr, len, type, 22 payload, crc */

static inline uint16_t crsf_us_to_val(int32_t us)
{
    int32_t v = 992 + (us - 1500) * 8 / 5;   /* 1000 us = 192, 1500 = 992, 2000 = 1792 */
    if (v < 172) v = 172;
    if (v > 1811) v = 1811;
    return (uint16_t)v;
}

/* RC_CHANNELS_PACKED (0x16) to the TX module (0xEE): 16 x 11 bit, LSB first. Channels >= n are 1500 us. */
static inline void crsf_pack_rc(uint8_t f[CRSF_RC_FRAME_LEN], const uint16_t *us, int n)
{
    f[0] = 0xEE;
    f[1] = 24;
    f[2] = 0x16;
    uint32_t acc = 0;
    int nb = 0, o = 3;
    for (int i = 0; i < 16; i++) {
        acc |= (uint32_t)crsf_us_to_val(i < n ? us[i] : 1500) << nb;
        nb += 11;
        while (nb >= 8) { f[o++] = (uint8_t)acc; acc >>= 8; nb -= 8; }
    }
    f[25] = crc8_d5(0, &f[2], 23);
}
