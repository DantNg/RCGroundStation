#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { BAT_NONE = 0, BAT_OK, BAT_LOW, BAT_CRIT } bat_state_t;

typedef struct {
    uint16_t pack_mv;       /* VSYS (after Q1, F1) */
    uint16_t cell1_mv;      /* bottom cell = middle tap */
    uint16_t cell2_mv;      /* top cell = pack - middle */
    uint16_t min_cell_mv;
    bat_state_t state;
    bool imbalance;         /* > 200 mV between cells */
    bool auto_off_fired;
    bool mid_ok;            /* middle tap reading plausible (else cells = pack / 2) */
} battery_t;

extern battery_t g_bat;

void battery_tick_10ms(uint32_t now);
const char *battery_state_name(bat_state_t s);
/* scale from a multimeter reading; returns false if out of range */
bool battery_cal_pack(uint16_t real_mv);
bool battery_cal_cell(uint16_t real_mv);
