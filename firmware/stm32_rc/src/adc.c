/* ADC1 free-running scan of AIN_COUNT channels, DMA2 Stream0 (channel 0) circular into a double buffer.
 * Each half (HALF scans, ~1.3 ms) is processed in the DMA interrupt, ~780 times a second:
 *   1. interquartile mean per channel: sort the HALF samples, average the middle half
 *      (switching spikes from the buck / Pi load are thrown away, no lag added)
 *   2. median of the last 5 blocks (~6.5 ms window, +2.6 ms delay): a supply dip of up to 2 blocks
 *      on one connector (seen on J10/J31: all its axes drop ~13 % together) is thrown away
 *   3. adaptive IIR: a big change is taken at once, small wobble at rest is smoothed
 * The result is read by the 10 ms main loop, so the input latency stays at a few ms. */
#include "adc.h"

#define HALF   16
#define FRAC   4                      /* fixed point: counts << FRAC */
static volatile uint16_t ring[2 * HALF * AIN_COUNT];
static volatile int32_t  out[AIN_COUNT];      /* filtered, counts << FRAC */
static volatile uint32_t blocks;
#define MED 5
static int32_t hist[AIN_COUNT][MED];
static uint8_t hpos;
static bool primed;
static uint16_t vdda = 3300;

#ifdef BOARD_V1F
#define VREFINT_CAL (*(const uint16_t *)0x1FF07A2Au)   /* raw at VDDA = 3.3 V, 30 degC */
/* the stick connectors are wired with H and V the other way round from the net names:
 * JL_H (left horizontal, yaw) is on PA4, JL_V (throttle) on PA3, JR_H (roll) on PA6, JR_V (pitch) on PA5 */
static const uint8_t chan[AIN_COUNT] = { 4, 3, 6, 5, 7, 8, 1, 9, 0, 17 };    /* AUX2 PB0 (pin 25), VCELL PB1 (pin 26) */
#else
#define VREFINT_CAL (*(const uint16_t *)0x1FFF7A2Au)
static const uint8_t chan[AIN_COUNT] = { 3, 4, 5, 6, 7, 8, 1, 2, 17 };
#endif

static void smp(unsigned ch, unsigned code)  /* sample time code 0..7 */
{
    if (ch >= 10) ADC1->SMPR1 = (ADC1->SMPR1 & ~(7u << ((ch - 10) * 3))) | (code << ((ch - 10) * 3));
    else          ADC1->SMPR2 = (ADC1->SMPR2 & ~(7u << (ch * 3))) | (code << (ch * 3));
}

void adc_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->APB2ENR;

#ifdef BOARD_V1F
    static const uint8_t pa[] = { 0, 1, 3, 4, 5, 6, 7 };       /* PA2 is the CRSF USART */
    for (unsigned k = 0; k < sizeof pa; k++) gpio_cfg(GPIOA, pa[k], 3, 0, 0);
    gpio_cfg(GPIOB, 0, 3, 0, 0);                            /* AUX_2 (J32), LQFP64 pin 25 */
    gpio_cfg(GPIOB, 1, 3, 0, 0);                            /* VCELL_SENSE, LQFP64 pin 26 */
#else
    for (unsigned p = 1; p <= 7; p++) gpio_cfg(GPIOA, p, 3, 0, 0);
    gpio_cfg(GPIOB, 0, 3, 0, 0);
#endif

    NVIC_DisableIRQ(DMA2_Stream0_IRQn);
    ADC1->CR2 = 0;
    ADC1->SR = 0;
    ADC->CCR = ADC_CCR_ADCPRE_0 | ADC_CCR_TSVREFE;          /* PCLK2/4 (24 / 21 MHz), VREFINT on */
    ADC1->CR1 = ADC_CR1_SCAN;
    ADC1->CR2 = ADC_CR2_CONT | ADC_CR2_DMA | ADC_CR2_DDS;
    ADC1->SMPR1 = 0;
    ADC1->SMPR2 = 0;
    for (int i = 0; i < AIN_COUNT; i++)
        smp(chan[i], chan[i] == 17 ? 7u : 6u);               /* 144 cycles; VREFINT 480 (>= 10 us) */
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
    s->NDTR = 2 * HALF * AIN_COUNT;
    s->FCR = 0;
    s->CR = (0u << DMA_SxCR_CHSEL_Pos) | DMA_SxCR_PL_1 | DMA_SxCR_MSIZE_0 | DMA_SxCR_PSIZE_0 |
            DMA_SxCR_MINC | DMA_SxCR_CIRC | DMA_SxCR_HTIE | DMA_SxCR_TCIE;
    s->CR |= DMA_SxCR_EN;
    NVIC_SetPriority(DMA2_Stream0_IRQn, 3);
    NVIC_EnableIRQ(DMA2_Stream0_IRQn);

    ADC1->CR2 |= ADC_CR2_ADON;
    for (volatile int i = 0; i < 1000; i++) {}               /* tSTAB */
    ADC1->CR2 |= ADC_CR2_SWSTART;
}

static void process(const volatile uint16_t *blk)
{
    for (int c = 0; c < AIN_COUNT; c++) {
        uint16_t v[HALF];
        for (int k = 0; k < HALF; k++) {                     /* insertion sort, 16 values */
            uint16_t x = blk[k * AIN_COUNT + c];
            int j = k;
            while (j > 0 && v[j - 1] > x) { v[j] = v[j - 1]; j--; }
            v[j] = x;
        }
        uint32_t acc = 0;
        for (int k = HALF / 4; k < HALF - HALF / 4; k++) acc += v[k];
        int32_t x = (int32_t)((acc << FRAC) / (HALF / 2));    /* interquartile mean, counts << FRAC */

        if (!primed) { for (int k = 0; k < MED; k++) hist[c][k] = x; out[c] = x; continue; }
        hist[c][hpos] = x;
        int32_t m[MED];
        for (int k = 0; k < MED; k++) {                      /* median of 5 */
            int32_t t = hist[c][k];
            int j = k;
            while (j > 0 && m[j - 1] > t) { m[j] = m[j - 1]; j--; }
            m[j] = t;
        }
        x = m[MED / 2];
        int32_t y = out[c], d = x - y, e = d < 0 ? -d : d;
        /* step k = |d| / 24 counts, at least 1/16: >= 24 counts (fast stick move) follows at once */
        const int32_t full = 24 << FRAC;
        if (e >= full) y = x;
        else {
            int32_t num = e < full / 16 ? full / 16 : e;
            y += d * num / full;
        }
        out[c] = y;
    }
    if (primed) hpos = (uint8_t)((hpos + 1u) % MED);
    primed = true;
    blocks++;
}

void DMA2_Stream0_IRQHandler(void)
{
    uint32_t f = DMA2->LISR;
    DMA2->LIFCR = f & 0x3Du;
    if (f & DMA_LISR_HTIF0) process(&ring[0]);
    if (f & DMA_LISR_TCIF0) process(&ring[HALF * AIN_COUNT]);
}

void adc_update(void)
{
    /* recover from overrun (e.g. long flash erase stall) */
    if (ADC1->SR & ADC_SR_OVR) {
        ADC1->CR2 &= ~ADC_CR2_ADON;
        adc_init();
        return;
    }
    uint32_t cal = VREFINT_CAL;
    int32_t r = out[AIN_VREF];
    if (cal > 1000 && cal < 2000 && r > (1000 << FRAC)) {
        uint32_t v = (uint32_t)(((uint64_t)3300u * cal << FRAC) / (uint32_t)r);
        if (v > 2400 && v < 3700) vdda = (uint16_t)v;
    }
}

static inline uint32_t val(int ch) { int32_t v = out[ch]; return v < 0 ? 0u : (uint32_t)v; }
uint32_t adc_raw_x16(int ch) { return val(ch); }
uint16_t adc_raw(int ch) { return (uint16_t)((val(ch) + (1u << (FRAC - 1))) >> FRAC); }
uint16_t adc_mv(int ch) { return (uint16_t)((uint64_t)val(ch) * vdda / (4095u << FRAC)); }
uint16_t adc_vdda_mv(void) { return vdda; }
uint32_t adc_blocks(void) { return blocks; }

/* ---- diagnostic: every ADC1 channel 0..15, single conversions --------------------------------
 * Each channel is converted twice: once right after VREFINT (~1.2 V) and once right after the
 * temperature sensor (~0.7 V). A pin that is really driven reads the same both times; a floating
 * pin keeps the charge of the previous conversion, so its two readings differ (and follow the
 * internal channel). The DMA scan is stopped meanwhile and restarted by adc_init(). */
static uint16_t conv1(unsigned ch)
{
    ADC1->SQR3 = ch;
    ADC1->SR = 0;
    ADC1->CR2 |= ADC_CR2_SWSTART;
    for (uint32_t n = 0; !(ADC1->SR & ADC_SR_EOC) && n < 200000u; n++) {}
    return (uint16_t)ADC1->DR;
}

void adc_scan_all(uint16_t after_vref[16], uint16_t after_temp[16])
{
    DMA2_Stream0->CR &= ~DMA_SxCR_EN;
    while (DMA2_Stream0->CR & DMA_SxCR_EN) {}
    ADC1->CR2 = 0;
    ADC1->CR1 = 0;
    ADC1->SQR1 = 0;                                         /* one conversion */
    ADC1->SMPR1 = 0x07FFFFFFu;                              /* 480 cycles everywhere */
    ADC1->SMPR2 = 0x3FFFFFFFu;
    ADC->CCR = ADC_CCR_ADCPRE_0 | ADC_CCR_TSVREFE;
    ADC1->CR2 = ADC_CR2_ADON;
    for (volatile int d = 0; d < 2000; d++) {}
    for (unsigned ch = 0; ch < 16; ch++) {
        (void)conv1(17); after_vref[ch] = conv1(ch);
        (void)conv1(18); after_temp[ch] = conv1(ch);
    }
    adc_init();
}
