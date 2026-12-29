/* Board v1-flip: CRSF to the E77 (mLRS JR pin5) on USART2 TX (PA2), 400 kbaud 8N1.
 * U7 (74LVC1G86 XOR) sets the line polarity: E77_CRSF = PA2 xor CRSF_INV (PB8).
 * mLRS expects the inverted line (idle low) unless built with MLRS_FEATURE_CRSF_NONINVERTED.
 * TX only; the E77 USART1 TX back to PA15 is not used. */
#include "crsf_e77.h"
#include "board.h"
#include "crsf_pack.h"
#include "mcu.h"

#define BAUD 400000u

static uint8_t buf[CRSF_RC_FRAME_LEN];
static volatile uint8_t idx, len;
static bool on;
static uint32_t frames;

void crsf_e77_enable(bool en, bool invert)
{
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    (void)RCC->APB1ENR;
    USART2->CR1 = 0;
    NVIC_DisableIRQ(USART2_IRQn);
    idx = len = 0;
    pin_write(CRSF_INV_PORT, CRSF_INV_PIN, invert);
    gpio_cfg(CRSF_INV_PORT, CRSF_INV_PIN, 1, 0, 0);
    on = en;
    if (!en) { gpio_cfg(CRSF_TX_PORT, CRSF_TX_PIN, 0, 0, 0); return; }   /* high-Z: R45 keeps XOR defined */
    USART2->BRR = (HAL_RCC_GetPCLK1Freq() + BAUD / 2) / BAUD;
    USART2->CR2 = 0;
    USART2->CR3 = 0;
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE;
    gpio_cfg(CRSF_TX_PORT, CRSF_TX_PIN, 2, 0, 7);                        /* AF7 USART2_TX */
    NVIC_SetPriority(USART2_IRQn, 4);
    NVIC_EnableIRQ(USART2_IRQn);
}

bool crsf_e77_busy(void) { return !on || idx < len; }
uint32_t crsf_e77_frames(void) { return frames; }

void USART2_IRQHandler(void)
{
    if ((USART2->CR1 & USART_CR1_TXEIE) && (USART2->ISR & USART_ISR_TXE)) {
        if (idx < len) USART2->TDR = buf[idx++];
        if (idx >= len) USART2->CR1 &= ~USART_CR1_TXEIE;
    }
}

void crsf_e77_send(const uint16_t *us, int n)
{
    if (crsf_e77_busy()) return;
    crsf_pack_rc(buf, us, n);
    idx = 0;
    len = CRSF_RC_FRAME_LEN;
    frames++;
    USART2->CR1 |= USART_CR1_TXEIE;
}
