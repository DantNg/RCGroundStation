#include "config.h"
#include "mcu.h"
#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(config_t) % 4 == 0, "config_t must be word sized");

config_t g_cfg;
bool g_cfg_from_flash;

static uint32_t crc32(const void *data, uint32_t len)
{
    const uint8_t *p = data;
    uint32_t c = 0xFFFFFFFFu;
    while (len--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u));
    }
    return ~c;
}

void config_defaults(config_t *c)
{
    memset(c, 0, sizeof *c);
    c->magic = CONFIG_MAGIC;
    c->size = sizeof *c;
    c->version = 3;
    for (int i = 0; i < N_AXES; i++) c->axis[i] = (axis_cal_t){ 0, 2048, 4095 };
    c->uart_mode = UART_MODE_BIN;
    c->crsf_invert = 1;
    c->no_pi = 0;
    c->auto_off = 1;
    c->rc_rate_hz = 50;
    c->deadband_us = 10;
    c->cell_low_mv = 3450;
    c->cell_crit_mv = 3250;
    c->vbat_scale = 10000;
    c->vcell_scale = 10000;
    config_default_map(c->chmap);
#ifdef BOARD_V1F
    c->aux3 = 3;            /* AUX_1 / AUX_2 are 3-position switches on the v1_flip RC */
#endif
}

/* mode 2, AETR: CH1 roll JR_H, CH2 pitch JR_V, CH3 throttle JL_V, CH4 yaw JL_H, CH5 SW1, CH6 SW2,
 * CH7 AUX1, CH8 AUX2 (same as crsf_bridge.py --map 2,3,1,0,6,7,4,5) */
void config_default_map(uint8_t m[8])
{
    static const uint8_t d[8] = { 2, 3, 1, 0, 6, 7, 4, 5 };
    memcpy(m, d, 8);
}

bool config_map_valid(const uint8_t m[8])
{
    for (int i = 0; i < 8; i++) if (m[i] > 7) return false;
    return true;
}

void config_load(void)
{
    /* any older layout (v1 = no chmap, v2 = no aux3) is a prefix of this one: copy it over the defaults */
    const config_t *f = (const config_t *)CONFIG_ADDR;
    const uint32_t v1 = offsetof(config_t, chmap) + 4u;
    uint32_t n = f->size;
    config_defaults(&g_cfg);
    g_cfg_from_flash = false;
    if (f->magic != CONFIG_MAGIC || n < v1 || n > sizeof *f || (n & 3u) ||
        *(const uint32_t *)((const uint8_t *)f + n - 4u) != crc32(f, n - 4u))
        return;
    uint16_t ver = f->version;
    memcpy(&g_cfg, f, n - 4u);
    g_cfg.size = sizeof g_cfg;
    g_cfg.version = 3;
    if (!config_map_valid(g_cfg.chmap)) config_default_map(g_cfg.chmap);
#ifdef BOARD_V1F
    if (ver < 2) {
        /* v1 read the stick axes H/V swapped (PA3/PA4, PA5/PA6): move their calibration along */
        for (int i = 0; i < 4; i += 2) {
            axis_cal_t t = g_cfg.axis[i]; g_cfg.axis[i] = g_cfg.axis[i + 1]; g_cfg.axis[i + 1] = t;
        }
        uint8_t inv = g_cfg.invert;
        g_cfg.invert = (uint8_t)((inv & ~0x0Fu) | ((inv & 0x5u) << 1) | ((inv & 0xAu) >> 1));
    }
#else
    (void)ver;
#endif
    g_cfg_from_flash = n == sizeof *f;   /* older layout: not saved in this one yet */
}

bool config_save(void)
{
    g_cfg.magic = CONFIG_MAGIC;
    g_cfg.size = sizeof g_cfg;
    g_cfg.crc = crc32(&g_cfg, offsetof(config_t, crc));

    FLASH_EraseInitTypeDef er = {
        .TypeErase = FLASH_TYPEERASE_SECTORS,
        .Sector = CONFIG_SECTOR,
        .NbSectors = 1,
        .VoltageRange = FLASH_VOLTAGE_RANGE_3,
    };
    uint32_t bad = 0;
    bool ok = true;
    board_iwdg_kick();
    HAL_FLASH_Unlock();
#ifdef BOARD_V1F
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_ALL_ERRORS);
#else
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
#endif
    if (HAL_FLASHEx_Erase(&er, &bad) != HAL_OK) ok = false;
    board_iwdg_kick();
    const uint32_t *src = (const uint32_t *)&g_cfg;
    for (uint32_t i = 0; ok && i < (sizeof g_cfg + 3) / 4; i++)
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, CONFIG_ADDR + 4 * i, src[i]) != HAL_OK) ok = false;
    HAL_FLASH_Lock();
    if (ok) ok = memcmp((const void *)CONFIG_ADDR, &g_cfg, sizeof g_cfg) == 0;
    g_cfg_from_flash = ok;
    return ok;
}
