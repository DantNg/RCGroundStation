#include "crsf_e77.h"
#include "board.h"
#include "crsf_pack.h"
#include "stm32f4xx_hal.h"

#define BAUD       400000u
#define FRAME_LEN  CRSF_RC_FRAME_LEN
#define NBITS      (FRAME_LEN * 10u + 2u)    /* + idle tail */
#define TX_PIN     9u

static uint32_t bits[NBITS];
static bool on, inv;
static uint32_t frames;

static inline uint32_t level(bool one)       /* BSRR word for a logical line level */
{
    bool high = inv ? !one : one;
    return high ? (1u << TX_PIN) : (1u << (TX_PIN + 16u));
}

static void stop_hw(void)
{
    TIM1->CR1 = 0;
    TIM1->DIER = 0;
    DMA2_Stream5->CR &= ~DMA_SxCR_EN;
    while (DMA2_Stream5->CR & DMA_SxCR_EN) {}
    DMA2->HIFCR = DMA_HIFCR_CTCIF5 | DMA_HIFCR_CHTIF5 | DMA_HIFCR_CTEIF5 | DMA_HIFCR_CDMEIF5 | DMA_HIFCR_CFEIF5;
}

void crsf_e77_enable(bool en, bool invert)
{
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;
    (void)RCC->APB2ENR;
    stop_hw();
    on = en;
    inv = invert;
    if (!en) { gpio_cfg(GPIOA, TX_PIN, 0, 0, 0); return; }
    GPIOA->BSRR = level(true);                    /* idle */
    gpio_cfg(GPIOA, TX_PIN, 1, 0, 0);
    GPIOA->OSPEEDR |= 2u << (TX_PIN * 2);
    TIM1->PSC = 0;
    TIM1->ARR = HAL_RCC_GetPCLK2Freq() / BAUD - 1u;   /* APB2 prescaler 1: timer clock = PCLK2 */
}

bool crsf_e77_busy(void)
{
    if (!on) return true;
    if (!(DMA2_Stream5->CR & DMA_SxCR_EN)) return false;
    return !(DMA2->HISR & DMA_HISR_TCIF5);
}

uint32_t crsf_e77_frames(void) { return frames; }

void crsf_e77_send(const uint16_t *us, int n)
{
    if (crsf_e77_busy()) return;
    stop_hw();

    uint8_t f[FRAME_LEN];
    crsf_pack_rc(f, us, n);

    unsigned k = 0;
    for (unsigned b = 0; b < FRAME_LEN; b++) {
        bits[k++] = level(false);                              /* start */
        for (int i = 0; i < 8; i++) bits[k++] = level((f[b] >> i) & 1u);
        bits[k++] = level(true);                               /* stop */
    }
    bits[k++] = level(true);
    bits[k++] = level(true);

    DMA_Stream_TypeDef *s = DMA2_Stream5;
    s->PAR = (uint32_t)&GPIOA->BSRR;
    s->M0AR = (uint32_t)bits;
    s->NDTR = k;
    s->FCR = 0;
    s->CR = (6u << DMA_SxCR_CHSEL_Pos) | DMA_SxCR_PL_1 | DMA_SxCR_PL_0 | DMA_SxCR_MSIZE_1 | DMA_SxCR_PSIZE_1 |
            DMA_SxCR_MINC | DMA_SxCR_DIR_0;
    s->CR |= DMA_SxCR_EN;
    TIM1->CNT = 0;
    TIM1->SR = 0;
    TIM1->DIER = TIM_DIER_UDE;
    TIM1->CR1 = TIM_CR1_CEN;
    frames++;
}
