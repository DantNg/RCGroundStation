#pragma once
#include <stdint.h>
#include "board.h"

void adc_init(void);
void adc_update(void);              /* call every few ms: VDDA from VREFINT, overrun recovery */
uint16_t adc_raw(int ch);           /* 0..4095, filtered */
uint32_t adc_raw_x16(int ch);       /* filtered value << 4 (0..65520) */
uint32_t adc_blocks(void);          /* processed DMA half-buffers (~780/s) */
uint16_t adc_mv(int ch);            /* pin voltage, VDDA corrected */
uint16_t adc_vdda_mv(void);
void adc_scan_all(uint16_t after_vref[16], uint16_t after_temp[16]);   /* diagnostic, restarts the scan */
