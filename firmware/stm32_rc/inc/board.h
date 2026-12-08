/* RC Controller v1.5 - WeAct Black Pill STM32F401CC pin map (README "Gán chân STM32F401"). */
#pragma once
#include "stm32f4xx.h"
#include <stdbool.h>
#include <stdint.h>

#define FW_VERSION      "1.0.1"
#define FW_VERSION_NUM  0x0101u

/* power (see power_ctrl.c) */
#define PWR_HOLD_PORT   GPIOB   /* PB10 -> R34 -> Q2: latch for VSYS (own supply) */
#define PWR_HOLD_PIN    10
#define PI_EN_PORT      GPIOB   /* PB1  -> R33 -> Q4 -> Q3: Mini560 -> +5V (CM5 + E77) */
#define PI_EN_PIN       1
#define PWR_BTN_PORT    GPIOB   /* PB5  <- D1 <- SW1, low = pressed, pull-up */
#define PWR_BTN_PIN     5
#define PI_SHDN_PORT    GPIOB   /* PB6  -> R17 -> GPIO17 (gpio-shutdown) */
#define PI_SHDN_PIN     6
#define PI_RUN_PORT     GPIOB   /* PB7  <- R18 <- GPIO27 (gpio-poweroff), pull-down */
#define PI_RUN_PIN      7

/* LEDs */
#define LED_LOW_PORT    GPIOB   /* PB14 -> R30 -> D6 red, high = on */
#define LED_LOW_PIN     14
#define LED_BP_PORT     GPIOC   /* PC13 blue LED on the Black Pill, low = on */
#define LED_BP_PIN      13

/* switches / buttons (pull-up, low = closed) */
#define SW1_PORT        GPIOC   /* J21 */
#define SW1_PIN         15
#define SW2_PORT        GPIOC   /* J22 */
#define SW2_PIN         14
#define KEY_PORT        GPIOA   /* KEY button on the Black Pill */
#define KEY_PIN         0

/* USART1 <-> Pi UART0 (GPIO14/15) through R11/R12 */
#define PI_UART_BAUD    115200u

/* ADC: order of the DMA scan */
enum {
    AIN_JL_H = 0,   /* PA3 ch3  J10 */
    AIN_JL_V,       /* PA4 ch4  J10 */
    AIN_JR_H,       /* PA5 ch5  J11 */
    AIN_JR_V,       /* PA6 ch6  J11 */
    AIN_AUX1,       /* PA7 ch7  J31 */
    AIN_AUX2,       /* PB0 ch8  J32 */
    AIN_VBAT,       /* PA1 ch1  R8 100k / R9 33k from VSYS */
    AIN_VCELL,      /* PA2 ch2  R25 100k / R26 100k from the middle of the pack */
    AIN_VREF,       /* ch17 internal reference */
    AIN_COUNT
};
#define N_AXES 6

static inline void pin_write(GPIO_TypeDef *p, unsigned pin, bool v) { p->BSRR = v ? (1u << pin) : (1u << (pin + 16)); }
static inline bool pin_read(GPIO_TypeDef *p, unsigned pin) { return (p->IDR >> pin) & 1u; }
static inline bool pin_out_get(GPIO_TypeDef *p, unsigned pin) { return (p->ODR >> pin) & 1u; }

/* mode: 0 in, 1 out, 2 AF, 3 analog. pull: 0 none, 1 up, 2 down */
void gpio_cfg(GPIO_TypeDef *p, unsigned pin, unsigned mode, unsigned pull, unsigned af);

/* survives a soft reset (not a power cycle) */
typedef struct {
    uint32_t magic;
    uint32_t dfu;
    uint8_t  was_on, pi_en, hold, _pad;
} noinit_t;
extern noinit_t g_noinit;
#define NOINIT_MAGIC 0x52434E31u
#define DFU_MAGIC    0xDF00B007u

extern uint32_t g_reset_flags;    /* RCC->CSR at boot */
extern bool     g_hse_ok;

void board_check_dfu(void);       /* first thing in main() */
void board_early_gpio(void);      /* power pins, before clocks */
void board_clock_init(void);
void board_gpio_init(void);
void board_iwdg_init(void);
static inline void board_iwdg_kick(void) { IWDG->KR = 0xAAAAu; }
void board_enter_dfu(void);       /* never returns */
const char *board_reset_cause(void);
uint32_t board_uid_hash(void);
