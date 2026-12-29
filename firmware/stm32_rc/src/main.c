/* RC Controller firmware: v1.5 (STM32F401 Black Pill) and v1-flip (STM32F722, BOARD_V1F).
 * Power latch + Pi power/shutdown handshake, sticks/pots/switches, 2S battery monitor, low-battery LED,
 * binary link to the Pi on USART1, USB CDC test console, optional CRSF straight to the E77. */
#include "board.h"
#include "mcu.h"
#include "adc.h"
#include "app.h"
#include "battery.h"
#include "config.h"
#include "console.h"
#include "crsf_e77.h"
#include "inputs.h"
#include "power_ctrl.h"
#include "uart_pi.h"
#include "usb_cdc.h"
#include <string.h>

overrides_t g_ovr = { -1, -1, -1, -1, -1 };
power_out_t g_pout;

static uint32_t t_led_test, t_shdn_test, t_boot_lamp, t_5v_on;
static uint8_t rc_seq;

const char *power_state_name(power_state_t s)
{
    static const char *const n[] = { "WAIT_ON", "ON", "SHUTDOWN", "PI_OFF", "RELEASE", "DEAD" };
    return (unsigned)s < 6 ? n[s] : "?";
}

void app_set_uart_mode(uint8_t m)
{
    uart_pi_set_mode(m);
    g_cfg.uart_mode = uart_pi_mode();
}

void app_test_leds(void) { t_led_test = HAL_GetTick() | 1u; }
void app_test_shdn_pulse(void) { t_shdn_test = HAL_GetTick() | 1u; }

uint8_t app_status_flags(void)
{
    uint8_t f = 0;
    if (inputs_pi_running_raw())                   f |= 0x01;
    if (pin_out_get(PI_SHDN_PORT, PI_SHDN_PIN))    f |= 0x02;
    if (pin_out_get(PI_EN_PORT, PI_EN_PIN))        f |= 0x04;
    if (pin_out_get(PWR_HOLD_PORT, PWR_HOLD_PIN))  f |= 0x08;
    if (usb_cdc_configured())                      f |= 0x10;
    if (g_hse_ok)                                  f |= 0x20;
    if (cal_active())                              f |= 0x40;
    if (g_bat.imbalance)                           f |= 0x80;
    return f;
}

static uint8_t reset_code(void)
{
    uint32_t f = g_reset_flags;
    if (f & RCC_CSR_IWDGRSTF) return 3;
    if (f & RCC_CSR_SFTRSTF)  return 2;
    if (f & RCC_CSR_PORRSTF)  return 0;
    if (f & RCC_CSR_BORRSTF)  return 4;
    if (f & RCC_CSR_PINRSTF)  return 1;
    return 5;
}

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static void send_status(void)
{
    uint8_t p[20];
    put16(p + 0, g_bat.pack_mv);
    put16(p + 2, g_bat.cell1_mv);
    put16(p + 4, g_bat.cell2_mv);
    put16(p + 6, adc_vdda_mv());
    p[8] = (uint8_t)g_bat.state;
    p[9] = (uint8_t)power_state();
    p[10] = app_status_flags();
    p[11] = reset_code();
    uint32_t t = HAL_GetTick();
    p[12] = (uint8_t)t; p[13] = (uint8_t)(t >> 8); p[14] = (uint8_t)(t >> 16); p[15] = (uint8_t)(t >> 24);
    put16(p + 16, FW_VERSION_NUM);
#ifdef BOARD_V1F
    put16(p + 18, (uint16_t)(adc_mv(AIN_ISENSE) * 2u));   /* Pi current, mA (INA180A2 x50, 10 mOhm) */
#else
    p[18] = p[19] = 0;
#endif
    uart_pi_send_frame(PF_STATUS, p, sizeof p);
}

static void send_rc(void)
{
    uint8_t p[30];
    for (int i = 0; i < N_CH; i++) put16(p + 2 * i, g_in.ch[i]);
    for (int i = 0; i < N_AXES; i++) put16(p + 16 + 2 * i, g_in.raw[i]);
    p[28] = g_in.sw;
    p[29] = rc_seq++;
    uart_pi_send_frame(PF_RC, p, sizeof p);
}

void proto_on_frame(uint8_t type, const uint8_t *p, uint8_t len)
{
    if (type == PF_PING) send_status();
    else if (type == PF_CMD) {
        char line[sizeof con_pi.line];
        unsigned n = len < sizeof line - 1 ? len : sizeof line - 1;
        memcpy(line, p, n);
        line[n] = 0;
        console_exec(&con_pi, line);
    }
}

static void apply_outputs(power_out_t o)
{
    g_pout = o;
    bool hold = g_ovr.hold >= 0 ? g_ovr.hold : o.hold;
    bool pien = g_ovr.pien >= 0 ? g_ovr.pien : o.pi_en;
    bool shdn = g_ovr.shdn >= 0 ? g_ovr.shdn : o.shdn_req;
    pin_write(PWR_HOLD_PORT, PWR_HOLD_PIN, hold);
    pin_write(PI_EN_PORT, PI_EN_PIN, pien);
    pin_write(PI_SHDN_PORT, PI_SHDN_PIN, shdn);
}

static void leds(uint32_t now)
{
    bool low = false, bp;
    if (g_bat.state == BAT_LOW) low = true;
    else if (g_bat.state == BAT_CRIT) low = (now / 125u) & 1u;

    switch (power_state()) {
    case PW_WAIT_ON:  bp = (now % 2000u) < 50u; break;
    case PW_ON:       bp = (now % 1000u) < 500u; break;
    case PW_SHUTDOWN: bp = (now % 200u) < 100u; break;
    default:          bp = true; break;
    }
    if (t_boot_lamp && now - t_boot_lamp < 300u) low = true;    /* lamp test at boot */
    else t_boot_lamp = 0;
    if (t_led_test) {                                            /* walk: D6, PC13, both, off */
        uint32_t k = (now - t_led_test) / 400u;
        if (k >= 6) t_led_test = 0;
        else { low = (k == 0 || k == 2 || k == 4); bp = (k == 1 || k == 2 || k == 4); }
    }
    if (g_ovr.led_low >= 0) low = g_ovr.led_low;
    if (g_ovr.led_bp >= 0) bp = g_ovr.led_bp;
    pin_write(LED_LOW_PORT, LED_LOW_PIN, low);
    pin_write(LED_BP_PORT, LED_BP_PIN, !bp);
}

#ifdef BOARD_V1F
/* CRSF channel order for the E77 (mode 2, AETR), same as crsf_bridge.py --map 2,3,1,0,6,7,4,5:
 * CH1 roll = JR_H, CH2 pitch = JR_V, CH3 throttle = JL_V, CH4 yaw = JL_H, CH5 SW1, CH6 SW2, CH7 AUX1, CH8 AUX2 */
/* order comes from g_cfg.chmap ("map" console command) */
static bool crsf_on;

static void crsf_tick(bool bus)
{
    bool want = bus && power_state() == PW_ON;
    if (want != crsf_on) { crsf_on = want; crsf_e77_enable(want, g_cfg.crsf_invert); }
    if (!crsf_on) return;
    uint16_t us[N_CH];
    for (int i = 0; i < N_CH; i++) us[i] = g_in.ch[g_cfg.chmap[i] & 7u];
    crsf_e77_send(us, N_CH);
}
void app_crsf_apply(void) { if (crsf_on) crsf_e77_enable(true, g_cfg.crsf_invert); }
#else
void app_crsf_apply(void) { if (uart_pi_mode() == UART_MODE_E77) crsf_e77_enable(true, g_cfg.crsf_invert); }
#endif

static void poll_consoles(void)
{
    int c;
    while ((c = usb_cdc_getc()) >= 0) console_input(&con_usb, c);
    if (uart_pi_mode() == UART_MODE_TEXT)
        while ((c = uart_pi_getc()) >= 0) console_input(&con_uart, c);
    uart_pi_poll();
    if (usb_cdc_take_open_event()) console_banner(&con_usb);
}

int main(void)
{
    board_check_dfu();
    board_early_gpio();

    /* power decision before anything slow */
    bool warm = !(g_reset_flags & (RCC_CSR_PORRSTF | RCC_CSR_BORRSTF));
    power_in_t pin = { inputs_pwr_btn_raw(), inputs_pi_running_raw() };
    power_init(pin, 0);
    /* soft reset / back from DFU: keep the system on if it was on, or if the latch was held when
     * the DFU jump was made (e.g. forced on with "pin hold on" during a shutdown) */
    if (warm && g_noinit.magic == NOINIT_MAGIC && (g_noinit.was_on || g_noinit.hold) && power_state() != PW_ON)
        power_resume_on(0);
    g_noinit.hold = 0;
    g_noinit.magic = NOINIT_MAGIC;
    g_noinit.dfu = 0;
    apply_outputs(power_tick(pin, 0));
    gpio_cfg(PWR_HOLD_PORT, PWR_HOLD_PIN, 1, 0, 0);
    gpio_cfg(PI_EN_PORT, PI_EN_PIN, 1, 0, 0);

    HAL_Init();
    board_clock_init();
    board_gpio_init();
    config_load();
    power_set_no_pi(g_cfg.no_pi);
    adc_init();
    uart_pi_init(g_cfg.uart_mode);
    usb_cdc_init();
    board_iwdg_init();
    t_boot_lamp = HAL_GetTick() | 1u;

    uint32_t t10 = HAL_GetTick(), t_rc = t10, t_stat = t10, t_e77 = t10;
    for (;;) {
        board_iwdg_kick();
        poll_consoles();
        usb_cdc_poll();
        uint32_t now = HAL_GetTick();

        if (now - t10 >= 10u) {
            t10 = (now - t10 > 50u) ? now : t10 + 10u;
            adc_update();
            inputs_tick_10ms();
            battery_tick_10ms(now);
            pin.btn_pressed = inputs_pwr_btn_raw();
            pin.pi_running = inputs_pi_running_raw();
            apply_outputs(power_tick(pin, now));
            g_noinit.was_on = power_state() == PW_ON;
            /* USART1/E77 pins only after +5V (PI_EN) has been on for 1.5 s */
            if (!pin_out_get(PI_EN_PORT, PI_EN_PIN)) t_5v_on = 0;
            else if (!t_5v_on) t_5v_on = now | 1u;
            uart_pi_bus_enable(t_5v_on && now - t_5v_on >= 1500u);
#ifdef BOARD_V1F
            crsf_tick(uart_pi_bus_on());               /* 100 Hz to the E77 */
#endif
            if (t_shdn_test) {
                if (now - t_shdn_test < 1000u) g_ovr.shdn = 1;
                else { g_ovr.shdn = -1; t_shdn_test = 0; }
            }
            leds(now);
        }

        uint8_t rate = g_cfg.rc_rate_hz;
        if (rate < 5 || rate > 100) rate = 50;
        if (uart_pi_mode() == UART_MODE_BIN) {
            if (now - t_rc >= 1000u / rate) { t_rc = now; send_rc(); }
            if (now - t_stat >= 200u) { t_stat = now; send_status(); }
        }
        if (uart_pi_mode() == UART_MODE_E77 && now - t_e77 >= 10u) {
            t_e77 = now;
            crsf_e77_send(g_in.ch, N_CH);
        }

        console_tick(&con_usb, now);
        console_tick(&con_uart, now);
        console_tick(&con_pi, now);
    }
}

/* ---- interrupt handlers not owned by a driver ---- */
void SysTick_Handler(void) { HAL_IncTick(); }
void HardFault_Handler(void) { while (1) {} }   /* the watchdog resets, power state resumes */
