#include "board.h"

noinit_t g_noinit __attribute__((section(".noinit")));
uint32_t g_reset_flags;
bool g_hse_ok;

void gpio_cfg(GPIO_TypeDef *p, unsigned pin, unsigned mode, unsigned pull, unsigned af)
{
    unsigned s2 = pin * 2u;
    if (pin < 8) p->AFR[0] = (p->AFR[0] & ~(0xFu << (pin * 4))) | (af << (pin * 4));
    else         p->AFR[1] = (p->AFR[1] & ~(0xFu << ((pin - 8) * 4))) | (af << ((pin - 8) * 4));
    p->OTYPER &= ~(1u << pin);
    p->OSPEEDR = (p->OSPEEDR & ~(3u << s2)) | ((mode == 2 ? 2u : 0u) << s2);
    p->PUPDR = (p->PUPDR & ~(3u << s2)) | (pull << s2);
    p->MODER = (p->MODER & ~(3u << s2)) | (mode << s2);
}

/* Jump to the ROM bootloader (USB DFU) if the previous run asked for it.
 * Runs before any clock or peripheral is touched, so the ROM sees a reset-like state.
 * PI_EN and PWR_HOLD are driven again so the Pi (and the latch, if the bootloader leaves it alone) stay on. */
void board_check_dfu(void)
{
    if (g_noinit.magic != NOINIT_MAGIC || g_noinit.dfu != DFU_MAGIC) return;
    g_noinit.dfu = 0;
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    (void)RCC->AHB1ENR;
    pin_write(PI_EN_PORT, PI_EN_PIN, g_noinit.pi_en);
    pin_write(PWR_HOLD_PORT, PWR_HOLD_PIN, g_noinit.hold);
    gpio_cfg(PI_EN_PORT, PI_EN_PIN, 1, 0, 0);
    gpio_cfg(PWR_HOLD_PORT, PWR_HOLD_PIN, 1, 0, 0);
#ifdef BOARD_V1F
    const uint32_t sysmem = 0x1FF00000u;         /* F72x system memory (ROM bootloader) */
#else
    const uint32_t sysmem = 0x1FFF0000u;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;
    SYSCFG->MEMRMP = 0x01;                       /* system flash at 0 */
#endif
    SCB->VTOR = sysmem;
    uint32_t sp = *(volatile uint32_t *)sysmem;
    uint32_t pc = *(volatile uint32_t *)(sysmem + 4u);
    __set_MSP(sp);
    ((void (*)(void))pc)();
    while (1) {}
}

void board_enter_dfu(void)
{
    __disable_irq();
    g_noinit.magic = NOINIT_MAGIC;
    g_noinit.dfu = DFU_MAGIC;
    g_noinit.pi_en = pin_out_get(PI_EN_PORT, PI_EN_PIN);
    g_noinit.hold = pin_out_get(PWR_HOLD_PORT, PWR_HOLD_PIN);
    NVIC_SystemReset();
}

/* Power pins first: C25/C26 hold the gates for about 1 s after a reset, do not waste it. */
void board_early_gpio(void)
{
    g_reset_flags = RCC->CSR;
    RCC->CSR |= RCC_CSR_RMVF;
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN;
    (void)RCC->AHB1ENR;
    gpio_cfg(PWR_BTN_PORT, PWR_BTN_PIN, 0, 1, 0);
    gpio_cfg(PI_RUN_PORT, PI_RUN_PIN, 0, 2, 0);
    for (volatile int i = 0; i < 2000; i++) {}  /* let the pulls settle (~0.5 ms at 16 MHz) */
}

void board_clock_init(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};
    __HAL_RCC_PWR_CLK_ENABLE();
#ifdef BOARD_V1F
    /* 8 MHz HSE (Y1, optional) or HSI 16 MHz -> PLL 96 MHz SYSCLK, 48 MHz USB (PLLQ) */
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 8;
    osc.PLL.PLLN = 192;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = 4;
#if defined(RCC_PLLCFGR_PLLR)
    osc.PLL.PLLR = 2;
#endif
    g_hse_ok = HAL_RCC_OscConfig(&osc) == HAL_OK;
    if (!g_hse_ok) {
        osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
        osc.HSEState = RCC_HSE_OFF;
        osc.HSIState = RCC_HSI_ON;
        osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
        osc.PLL.PLLSource = RCC_PLLSOURCE_HSI;
        osc.PLL.PLLM = 16;
        if (HAL_RCC_OscConfig(&osc) != HAL_OK) return;
    }
    clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;          /* 48 MHz (max 54) */
    clk.APB2CLKDivider = RCC_HCLK_DIV1;          /* 96 MHz (max 108) */
    HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3);
#else
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2);

    /* 25 MHz HSE -> 84 MHz SYSCLK, 48 MHz USB */
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 25;
    osc.PLL.PLLN = 336;
    osc.PLL.PLLP = RCC_PLLP_DIV4;
    osc.PLL.PLLQ = 7;
    g_hse_ok = HAL_RCC_OscConfig(&osc) == HAL_OK;
    if (!g_hse_ok) {                             /* no crystal: HSI (USB may be unreliable) */
        osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
        osc.HSEState = RCC_HSE_OFF;
        osc.HSIState = RCC_HSI_ON;
        osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
        osc.PLL.PLLSource = RCC_PLLSOURCE_HSI;
        osc.PLL.PLLM = 16;
        if (HAL_RCC_OscConfig(&osc) != HAL_OK) return;   /* stay on HSI 16 MHz */
    }
    clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2);
#endif
}

void board_gpio_init(void)
{
    gpio_cfg(PI_SHDN_PORT, PI_SHDN_PIN, 1, 0, 0);
    pin_write(LED_LOW_PORT, LED_LOW_PIN, 0);
    gpio_cfg(LED_LOW_PORT, LED_LOW_PIN, 1, 0, 0);
    pin_write(LED_BP_PORT, LED_BP_PIN, 1);
    gpio_cfg(LED_BP_PORT, LED_BP_PIN, 1, 0, 0);
    gpio_cfg(SW1_PORT, SW1_PIN, 0, 1, 0);
    gpio_cfg(SW2_PORT, SW2_PIN, 0, 1, 0);
#if HAS_KEY
    gpio_cfg(KEY_PORT, KEY_PIN, 0, 1, 0);
#endif
}

void board_iwdg_init(void)
{
    IWDG->KR = 0x5555u;
    IWDG->PR = 4;          /* LSI 32 kHz / 64 = 500 Hz */
    IWDG->RLR = 1000;      /* 2 s */
    IWDG->KR = 0xAAAAu;
    IWDG->KR = 0xCCCCu;
}

const char *board_reset_cause(void)
{
    uint32_t f = g_reset_flags;
    if (f & RCC_CSR_LPWRRSTF) return "low-power";
    if (f & RCC_CSR_WWDGRSTF) return "wwdg";
    if (f & RCC_CSR_IWDGRSTF) return "watchdog";
    if (f & RCC_CSR_SFTRSTF)  return "software";
    if (f & RCC_CSR_PORRSTF)  return "power-on";
    if (f & RCC_CSR_BORRSTF)  return "brown-out";
    if (f & RCC_CSR_PINRSTF)  return "NRST pin";
    return "?";
}

uint32_t board_uid_hash(void)
{
    const uint32_t *uid = (const uint32_t *)UID_BASE;
    return uid[0] ^ (uid[1] * 31u) ^ (uid[2] * 131u);
}
