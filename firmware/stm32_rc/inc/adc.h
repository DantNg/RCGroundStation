#pragma once
#include <stdint.h>
#include "board.h"

void adc_init(void);
void adc_update(void);              /* call every few ms: averages the DMA ring */
uint16_t adc_raw(int ch);           /* 0..4095, 16-sample average */
uint32_t adc_raw_x16(int ch);       /* 0..65520 sum, for more resolution */
uint16_t adc_mv(int ch);            /* pin voltage, VDDA corrected */
uint16_t adc_vdda_mv(void);
