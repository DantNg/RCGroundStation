/* ADC1 continuous scan of 9 channels, DMA2 Stream0 into a 16-scan ring. */
#include "adc.h"

#define SCANS 16
static volatile uint16_t ring[SCANS * AIN_COUNT];
static uint32_t sum[AIN_COUNT];
static uint16_t vdda = 3300;

#define VREFINT_CAL (*(const uint16_t *)0x1FFF7A2Au)   /* raw at VDDA = 3.3 V, 30 degC */

static const uint8_t chan[AIN_COUNT] = { 3, 4, 5, 6, 7, 8, 1, 2, 17 };

void adc_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->APB2ENR;

    for (unsigned p = 1; p <= 7; p++) gpio_cfg(GPIOA, p, 3, 0, 0);
    gpio_cfg(GPIOB, 0, 3, 0, 0);

    ADC1->CR2 = 0;
    ADC1->SR = 0;
    ADC->CCR = ADC_CCR_ADCPRE_0 | ADC_CCR_TSVREFE;          /* PCLK2/4 = 21 MHz, VREFINT on */
    ADC1->CR1 = ADC_CR1_SCAN;
    ADC1->CR2 = ADC_CR2_CONT | ADC_CR2_DMA | ADC_CR2_DDS;
    ADC1->SMPR1 = 7u << ((17 - 10) * 3);                     /* 480 cycles everywhere */
    ADC1->SMPR2 = 0x3FFFFFFFu;
    ADC1->SQR1 = (AIN_COUNT - 1u) << ADC_SQR1_L_Pos;
    ADC1->SQR2 = 0; ADC1->SQR3 = 0;
    for (int i = 0; i < AIN_COUNT; i++) {
        if (i < 6) ADC1->SQR3 |= (uint32_t)chan[i] << (5 * i);
        else       ADC1->SQR2 |= (uint32_t)chan[i] << (5 * (i - 6));
    }

    DMA_Stream_TypeDef *s = DMA2_Stream0;
    s->CR = 0;
    while (s->CR & DMA_SxCR_EN) {}
    DMA2->LIFCR = 0x3Du;                                    /* clear stream0 flags */
    s->PAR = (uint32_t)&ADC1->DR;
    s->M0AR = (uint32_t)ring;
    s->NDTR = SCANS * AIN_COUNT;
    s->FCR = 0;
    s->CR = (0u << DMA_SxCR_CHSEL_Pos) | DMA_SxCR_PL_1 | DMA_SxCR_MSIZE_0 | DMA_SxCR_PSIZE_0 |
            DMA_SxCR_MINC | DMA_SxCR_CIRC;
    s->CR |= DMA_SxCR_EN;

    ADC1->CR2 |= ADC_CR2_ADON;
    for (volatile int i = 0; i < 1000; i++) {}               /* tSTAB */
    ADC1->CR2 |= ADC_CR2_SWSTART;
}

void adc_update(void)
{
    /* recover from overrun (e.g. long flash erase stall) */
    if (ADC1->SR & ADC_SR_OVR) {
        ADC1->CR2 &= ~ADC_CR2_ADON;
        adc_init();
        return;
    }
    uint32_t acc[AIN_COUNT] = {0};
    for (int k = 0; k < SCANS; k++)
        for (int i = 0; i < AIN_COUNT; i++) acc[i] += ring[k * AIN_COUNT + i];
    for (int i = 0; i < AIN_COUNT; i++) sum[i] = acc[i];

    uint32_t cal = VREFINT_CAL;
    if (cal > 1000 && cal < 2000 && sum[AIN_VREF] > 1000u * SCANS) {
        uint32_t v = 3300u * cal * SCANS / sum[AIN_VREF];
        if (v > 2400 && v < 3700) vdda = (uint16_t)v;
    }
}

uint32_t adc_raw_x16(int ch) { return sum[ch]; }
uint16_t adc_raw(int ch) { return (uint16_t)(sum[ch] / SCANS); }
uint16_t adc_mv(int ch) { return (uint16_t)((uint64_t)sum[ch] * vdda / (4095u * SCANS)); }
uint16_t adc_vdda_mv(void) { return vdda; }
