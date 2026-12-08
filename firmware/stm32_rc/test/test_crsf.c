#include "crsf_pack.h"
#include <assert.h>
#include <stdio.h>
/* decode like a receiver does (betaflight crsf.c layout) */
static void unpack(const uint8_t *p, uint16_t *ch)
{
    uint32_t acc = 0; int nb = 0, k = 0;
    for (int i = 0; i < 22; i++) {
        acc |= (uint32_t)p[i] << nb; nb += 8;
        while (nb >= 11 && k < 16) { ch[k++] = acc & 0x7FF; acc >>= 11; nb -= 11; }
    }
}
int main(void)
{
    uint16_t us[8] = { 1000, 1500, 2000, 1234, 1777, 1001, 2000, 1000 }, ch[16];
    uint8_t f[CRSF_RC_FRAME_LEN];
    crsf_pack_rc(f, us, 8);
    assert(f[0] == 0xEE && f[1] == 24 && f[2] == 0x16);
    assert(f[25] == crc8_d5(0, &f[2], 23));
    unpack(&f[3], ch);
    for (int i = 0; i < 16; i++) {
        uint16_t want = crsf_us_to_val(i < 8 ? us[i] : 1500);
        if (ch[i] != want) { printf("ch%d %u != %u\n", i, ch[i], want); return 1; }
    }
    assert(crsf_us_to_val(1000) == 192 && crsf_us_to_val(1500) == 992 && crsf_us_to_val(2000) == 1792);
    /* known CRC-8/DVB-S2 check value: "123456789" -> 0xBC */
    assert(crc8_d5(0, (const uint8_t *)"123456789", 9) == 0xBC);
    puts("crsf pass");
    return 0;
}
