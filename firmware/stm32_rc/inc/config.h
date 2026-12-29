#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "board.h"

/* Stored in flash sector 1 (0x08004000, 16 KB). The linker keeps code out of it. */
#define CONFIG_ADDR   0x08004000u
#define CONFIG_SECTOR 1u
#define CONFIG_MAGIC  0x31424352u   /* "RCB1" */

enum { UART_MODE_BIN = 0, UART_MODE_TEXT = 1, UART_MODE_E77 = 2 };

typedef struct { uint16_t min, center, max; } axis_cal_t;

typedef struct {
    uint32_t   magic;
    uint16_t   size;
    uint16_t   version;
    axis_cal_t axis[N_AXES];
    uint8_t    invert;          /* bit i = axis i reversed (0-5), bit 6 SW1, bit 7 SW2 */
    uint8_t    uart_mode;       /* UART_MODE_* */
    uint8_t    crsf_invert;     /* E77 JR pin5: 1 = inverted line (idle low) */
    uint8_t    no_pi;           /* fast power-off when no Pi was seen */
    uint8_t    auto_off;        /* shut down on critical battery */
    uint8_t    rc_rate_hz;      /* RC frames to the Pi */
    uint16_t   deadband_us;     /* sticks, around the center */
    uint16_t   cell_low_mv;
    uint16_t   cell_crit_mv;
    uint16_t   vbat_scale;      /* 10000 = nominal divider */
    uint16_t   vcell_scale;
    uint8_t    chmap[8];        /* v2: CRSF CH k+1 = g_in.ch[chmap[k]] (0..7) */
    uint8_t    aux3;            /* v3: bit 0 AUX1, bit 1 AUX2 = 3-position switch (low / mid / high) */
    uint8_t    pad[3];
    uint32_t   crc;
} config_t;

extern config_t g_cfg;
extern bool g_cfg_from_flash;

void config_defaults(config_t *c);
void config_default_map(uint8_t m[8]);
bool config_map_valid(const uint8_t m[8]);
void config_load(void);
bool config_save(void);
