/* Pin maps:
 *   default   : board v1.5   - WeAct Black Pill STM32F401CC (README "Gán chân STM32F401")
 *   BOARD_V1F : board v1-flip - STM32F722RET6 on the board. Checked pad by pad against the built
 *               board (backup/rc_cm5_v1f_slot_ok.kicad_pcb) and the KiCad STM32F722RETx LQFP64 symbol:
 *               PWR_HOLD = PB10 (pin 28), AUX_2 = PB0 (pin 25), VCELL_SENSE = PB1 (pin 26)
 *               (an earlier pad extraction skipped no-net pads and shifted these by one). */
#pragma once
#include "mcu.h"
#include <stdbool.h>
#include <stdint.h>

#define FW_VERSION      "1.1.0"
#define FW_VERSION_NUM  0x0110u

#ifdef BOARD_V1F
#define BOARD_NAME      "v1-flip F722"
/* power (see power_ctrl.c) */
#define PWR_HOLD_PORT   GPIOB   /* PB10 (pin 28) -> R34 -> Q2: latch for VSYS (own supply) */
#define PWR_HOLD_PIN    10
#define PI_EN_PORT      GPIOB   /* PB12 -> R33 -> Q4 -> Q3: Mini560 -> +5V (CM5 + E77) */
#define PI_EN_PIN       12
#define PWR_BTN_PORT    GPIOB   /* PB5  <- D1 <- SW1, low = pressed, pull-up */
#define PWR_BTN_PIN     5
#define PI_SHDN_PORT    GPIOB   /* PB3  -> RN1 -> GPIO17 (gpio-shutdown) */
#define PI_SHDN_PIN     3
#define PI_RUN_PORT     GPIOB   /* PB4  <- RN1 <- GPIO27 (gpio-poweroff), pull-down */
#define PI_RUN_PIN      4
/* LEDs */
#define LED_LOW_PORT    GPIOB   /* PB14 -> R30 -> D6 red, high = on */
#define LED_LOW_PIN     14
#define LED_BP_PORT     GPIOC   /* PC13 <- D13 blue STAT (anode on +3V3 via R40), low = on */
#define LED_BP_PIN      13
/* switches (pull-up, low = closed) */
#define SW1_PORT        GPIOC   /* J21, C47 */
#define SW1_PIN         15
#define SW2_PORT        GPIOC   /* J22, C48 */
#define SW2_PIN         14
#define HAS_KEY         0
/* USART1 PB6 TX / PB7 RX <-> Pi UART0 (GPIO15/14) through RN1 */
#define PI_TX_PORT      GPIOB
#define PI_TX_PIN       6
#define PI_RX_PORT      GPIOB
#define PI_RX_PIN       7
/* E77 mLRS JR pin5: USART2 TX PA2 -> U7 XOR (PB8 CRSF_INV) -> R13 -> E77 PB7 */
#define CRSF_TX_PORT    GPIOA
#define CRSF_TX_PIN     2
#define CRSF_INV_PORT   GPIOB
#define CRSF_INV_PIN    8
#define HSE_NAME        "HSE 8MHz"
#define PS_HOLD "PB10"
#define PS_RUN "PB4"
#define PS_PIEN "PB12"
#define PS_SHDN "PB3"
#define PS_LED "PC13 (blue STAT D13)"
#define PS_UART "PB6-RN1-J6.10 / J6.8-RN1-PB7"
#else
#define BOARD_NAME      "v1.5 F401"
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
#define LED_LOW_PORT    GPIOB   /* PB14 -> R30 -> D6 red, high = on */
#define LED_LOW_PIN     14
#define LED_BP_PORT     GPIOC   /* PC13 blue LED on the Black Pill, low = on */
#define LED_BP_PIN      13
#define SW1_PORT        GPIOC   /* J21 */
#define SW1_PIN         15
#define SW2_PORT        GPIOC   /* J22 */
#define SW2_PIN         14
#define HAS_KEY         1
#define KEY_PORT        GPIOA   /* KEY button on the Black Pill */
#define KEY_PIN         0
/* USART1 PA9 TX / PA10 RX <-> Pi UART0 (GPIO15/14) through R12/R11 */
#define PI_TX_PORT      GPIOA
#define PI_TX_PIN       9
#define PI_RX_PORT      GPIOA
#define PI_RX_PIN       10
#define HSE_NAME        "HSE 25MHz"
#define PS_HOLD "PB10"
#define PS_RUN "PB7"
#define PS_PIEN "PB1"
#define PS_SHDN "PB6"
#define PS_LED "PC13 (blue on Black Pill)"
#define PS_UART "PA9-R12-J6.10 / J6.8-R11-PA10"
#endif

#define PI_UART_BAUD    115200u

/* ADC: order of the DMA scan (the first N_AXES are the sticks/pots) */
enum {
    AIN_JL_H = 0,   /* PA3 ch3  J10 */
    AIN_JL_V,       /* PA4 ch4  J10 */
    AIN_JR_H,       /* PA5 ch5  J11 */
    AIN_JR_V,       /* PA6 ch6  J11 */
    AIN_AUX1,       /* PA7 ch7  J31 */
    AIN_AUX2,       /* v1.5 PB0 ch8, v1f PB0 ch8  J32 */
    AIN_VBAT,       /* PA1 ch1  R8 100k / R9 33k from VSYS */
    AIN_VCELL,      /* v1.5 PA2 ch2, v1f PB1 ch9: R25 100k / R26 100k from the middle of the pack */
#ifdef BOARD_V1F
    AIN_ISENSE,     /* PA0 ch0  INA180A2 (x50) on RS1 10 mOhm: 0.5 V per A of Pi current */
#endif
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
