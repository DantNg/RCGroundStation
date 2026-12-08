#include "config.h"
#include "stm32f4xx_hal.h"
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
    c->version = 1;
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
}

void config_load(void)
{
    const config_t *f = (const config_t *)CONFIG_ADDR;
    if (f->magic == CONFIG_MAGIC && f->size == sizeof *f &&
        f->crc == crc32(f, offsetof(config_t, crc))) {
        g_cfg = *f;
        g_cfg_from_flash = true;
    } else {
        config_defaults(&g_cfg);
        g_cfg_from_flash = false;
    }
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
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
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
