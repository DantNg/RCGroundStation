#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Test without a Pi: drive the E77 JR pin5 (PB7 = E77_U1_RX, J6 pin 7) straight from PA9 (J6 pin 10).
 * mLRS (E77 MBLKit target) expects CRSF at 400 kbaud on a single inverted wire; the F401 USART cannot
 * invert, so PA9 is bit-banged by TIM1 update -> DMA2 Stream5 -> GPIOA->BSRR. TX only. */
void crsf_e77_enable(bool on, bool invert);
bool crsf_e77_busy(void);
void crsf_e77_send(const uint16_t *us, int n);   /* n <= 16 channels in us, the rest 1500 */
uint32_t crsf_e77_frames(void);
