#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "board.h"

#define N_CH 8          /* JL_H JL_V JR_H JR_V AUX1 AUX2 SW1 SW2 */

enum { SWB_SW1 = 1, SWB_SW2 = 2, SWB_KEY = 4, SWB_PWR = 8 };

typedef struct {
    uint16_t raw[N_AXES];       /* 0..4095 */
    uint16_t ch[N_CH];          /* 1000..2000 us */
    uint8_t  sw;                /* SWB_* debounced, 1 = closed/pressed */
} inputs_t;

extern inputs_t g_in;

void inputs_tick_10ms(void);
bool inputs_pwr_btn_raw(void);
bool inputs_pi_running_raw(void);

/* calibration */
void cal_start(void);
int  cal_center(void);           /* returns number of axes accepted */
int8_t cal_result(int i);        /* after cal_center: 0 kept (not moved), 1 taken, 2 taken, no spring */
void cal_cancel(void);
bool cal_active(void);
const char *axis_name(int i);
