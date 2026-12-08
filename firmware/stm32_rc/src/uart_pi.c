#include "uart_pi.h"
#include "board.h"
#include "config.h"
#include "crc8.h"
#include "crsf_e77.h"
#include "stm32f4xx_hal.h"
#include <string.h>

uart_pi_stats_t g_uart_stats;

#define TXN 4096u
#define RXN 512u
static uint8_t txb[TXN], rxb[RXN];
static volatile uint16_t tx_h, tx_t, rx_h, rx_t;
static uint8_t mode;
static volatile bool hold_rx;          /* loopback test owns the RX ring */

static void usart_setup(bool tx_on)
{
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    (void)RCC->APB2ENR;
    USART1->CR1 = 0;
    uint32_t pclk = HAL_RCC_GetPCLK2Freq();
    USART1->BRR = (pclk + PI_UART_BAUD / 2) / PI_UART_BAUD;
    USART1->CR2 = 0;
    USART1->CR3 = 0;
    USART1->CR1 = USART_CR1_UE | USART_CR1_RE | USART_CR1_RXNEIE | (tx_on ? USART_CR1_TE : 0);
    gpio_cfg(GPIOA, 10, 2, 1, 7);                  /* RX, pull-up: idle high with no Pi */
    if (tx_on) gpio_cfg(GPIOA, 9, 2, 0, 7);
    NVIC_SetPriority(USART1_IRQn, 5);
    NVIC_EnableIRQ(USART1_IRQn);
}

/* The CM5 and the E77 run from +5V, which PI_EN switches. While they have no power, PA9/PA10 must not
 * drive or pull their pins: a 3.3 V TX idle level through R12 back-powers the CM5 3V3 domain via its ESD
 * diodes and can stop its PMIC from starting. main.c enables the bus only after +5V has been up a while. */
static bool bus_on;

static void apply_pins(void)
{
    tx_h = tx_t = 0;
    rx_h = rx_t = 0;
    if (!bus_on) {
        crsf_e77_enable(false, false);
        if (RCC->APB2ENR & RCC_APB2ENR_USART1EN) USART1->CR1 = 0;
        gpio_cfg(GPIOA, 9, 0, 0, 0);               /* high impedance */
        gpio_cfg(GPIOA, 10, 0, 0, 0);
        return;
    }
    if (mode == UART_MODE_E77) {
        usart_setup(false);
        crsf_e77_enable(true, g_cfg.crsf_invert);   /* PA9 becomes a timer-driven GPIO */
    } else {
        crsf_e77_enable(false, false);
        usart_setup(true);
    }
}

void uart_pi_init(uint8_t m)
{
    mode = m > UART_MODE_E77 ? UART_MODE_BIN : m;
    bus_on = false;
    apply_pins();
}

void uart_pi_set_mode(uint8_t m)
{
    if (m > UART_MODE_E77) m = UART_MODE_BIN;
    if (m == mode) return;
    mode = m;
    apply_pins();
}

void uart_pi_bus_enable(bool en)
{
    if (en == bus_on) return;
    bus_on = en;
    apply_pins();
}

bool uart_pi_bus_on(void) { return bus_on; }

uint8_t uart_pi_mode(void) { return mode; }

void USART1_IRQHandler(void)
{
    uint32_t sr = USART1->SR;
    if (sr & (USART_SR_RXNE | USART_SR_ORE | USART_SR_FE | USART_SR_NE)) {
        uint8_t d = (uint8_t)USART1->DR;
        if (sr & (USART_SR_ORE | USART_SR_FE | USART_SR_NE)) g_uart_stats.rx_line_err++;
        if (sr & USART_SR_RXNE) {
            uint16_t n = (uint16_t)((rx_h + 1u) % RXN);
            if (n != rx_t) { rxb[rx_h] = d; rx_h = n; }
        }
    }
    if ((USART1->CR1 & USART_CR1_TXEIE) && (sr & USART_SR_TXE)) {
        if (tx_t != tx_h) { USART1->DR = txb[tx_t]; tx_t = (uint16_t)((tx_t + 1u) % TXN); }
        else USART1->CR1 &= ~USART_CR1_TXEIE;
    }
}

void uart_pi_write(const void *p, unsigned n)
{
    if (mode == UART_MODE_E77 || !bus_on) return;
    const uint8_t *s = p;
    while (n--) {
        uint16_t h = (uint16_t)((tx_h + 1u) % TXN);
        if (h == tx_t) { g_uart_stats.tx_drop++; continue; }
        txb[tx_h] = *s++;
        tx_h = h;
    }
    USART1->CR1 |= USART_CR1_TXEIE;
}

int uart_pi_getc(void)
{
    if (rx_t == rx_h) return -1;
    int c = rxb[rx_t];
    rx_t = (uint16_t)((rx_t + 1u) % RXN);
    return c;
}

void uart_pi_send_frame(uint8_t type, const void *payload, uint8_t len)
{
    if (mode != UART_MODE_BIN || !bus_on) return;
    /* never queue half a frame */
    unsigned freeb = (tx_t + TXN - tx_h - 1u) % TXN;
    if (freeb < len + 5u) { g_uart_stats.tx_drop++; return; }
    uint8_t hdr[4] = { 0xA5, 0x5A, type, len };
    uint8_t c = crc8_d5(0, &hdr[2], 2);
    c = crc8_d5(c, payload, len);
    uart_pi_write(hdr, 4);
    uart_pi_write(payload, len);
    uart_pi_write(&c, 1);
}

void uart_pi_poll(void)
{
    static uint8_t st, type, len, idx, buf[255];
    if (mode != UART_MODE_BIN || hold_rx) return;
    int ch;
    while ((ch = uart_pi_getc()) >= 0) {
        uint8_t b = (uint8_t)ch;
        switch (st) {
        case 0: st = b == 0xA5 ? 1 : 0; break;
        case 1: st = b == 0x5A ? 2 : (b == 0xA5 ? 1 : 0); break;
        case 2: type = b; st = 3; break;
        case 3: len = b; idx = 0; st = len ? 4 : 5; break;
        case 4: buf[idx++] = b; if (idx >= len) st = 5; break;
        case 5: {
            uint8_t h[2] = { type, len };
            uint8_t c = crc8_d5(crc8_d5(0, h, 2), buf, len);
            if (c == b) { g_uart_stats.rx_frames++; proto_on_frame(type, buf, len); }
            else g_uart_stats.rx_crc_err++;
            st = 0;
            break;
        }
        }
    }
}

int uart_pi_loopback_test(void)
{
    if (mode == UART_MODE_E77) return -1;
    if (!bus_on) return -2;
    static const char pat[] = "\x55\xAA" "RC-CM5 loopback 0123456789";
    char got[sizeof pat];
    unsigned n = 0;
    hold_rx = true;
    while (tx_t != tx_h) {}                           /* let pending output go */
    for (volatile int i = 0; i < 20000; i++) {}
    rx_t = rx_h;
    uart_pi_write(pat, sizeof pat - 1);
    uint32_t t0 = HAL_GetTick();
    while (n < sizeof pat - 1 && HAL_GetTick() - t0 < 50) {
        int c = uart_pi_getc();
        if (c >= 0) got[n++] = (char)c;
    }
    hold_rx = false;
    return n == sizeof pat - 1 && memcmp(got, pat, n) == 0;
}
