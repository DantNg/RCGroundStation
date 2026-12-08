#pragma once
#include <stdint.h>
/* CRC-8/DVB-S2 (poly 0xD5), as used by CRSF. Also used by the Pi link. */
static inline uint8_t crc8_d5(uint8_t crc, const uint8_t *p, unsigned n)
{
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0xD5) : (uint8_t)(crc << 1);
    }
    return crc;
}
