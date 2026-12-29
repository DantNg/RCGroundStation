/* Text console: USB CDC (always), USART1 in TEXT mode, and the Pi through PF_CMD/PF_TEXT frames. */
#include "console.h"
#include "board.h"
#include "mcu.h"
#include "adc.h"
#include "app.h"
#include "battery.h"
#include "config.h"
#include "crsf_e77.h"
#include "inputs.h"
#include "uart_pi.h"
#include "usb_cdc.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void w_usb(const char *s, unsigned n) { usb_cdc_write(s, n); }
static void w_uart(const char *s, unsigned n) { if (uart_pi_mode() == UART_MODE_TEXT) uart_pi_write(s, n); }
static void w_pi(const char *s, unsigned n)
{
    while (n) {
        unsigned k = n > 200 ? 200 : n;
        uart_pi_send_frame(PF_TEXT, s, (uint8_t)k);
        s += k; n -= k;
    }
}

console_t con_usb  = { .name = "usb",  .write = w_usb,  .echo = true };
console_t con_uart = { .name = "uart", .write = w_uart, .echo = true };
console_t con_pi   = { .name = "pi",   .write = w_pi,   .echo = false };

void cprintf(console_t *c, const char *fmt, ...)
{
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n >= (int)sizeof b) n = sizeof b - 1;
    c->write(b, (unsigned)n);
}

static const char *onoff(bool v) { return v ? "on" : "off"; }
static void mv(char *b, unsigned n, unsigned v) { snprintf(b, n, "%u.%02uV", v / 1000u, (v % 1000u) / 10u); }
static const char *ovr(int8_t v) { return v < 0 ? "auto" : (v ? "FORCED 1" : "FORCED 0"); }
static const char *mode_name(uint8_t m) { return m == UART_MODE_BIN ? "bin" : m == UART_MODE_TEXT ? "text" : "e77"; }

void console_banner(console_t *c)
{
    cprintf(c, "\r\n=== RC CM5 controller %s  fw %s  (%s %s) ===\r\n", BOARD_NAME, FW_VERSION, __DATE__, __TIME__);
    cprintf(c, "reset: %s   clock: %s   config: %s\r\n", board_reset_cause(),
            g_hse_ok ? HSE_NAME : "HSI (no crystal)", g_cfg_from_flash ? "flash" : "defaults");
    cprintf(c, "type 'help' for commands, 'test' for a self test\r\n> ");
}

static void prompt(console_t *c) { if (c->echo) cprintf(c, "> "); }

/* ---------------- reports ---------------- */
static void show_rc(console_t *c)
{
    cprintf(c, "RC  JL_H %4u  JL_V %4u  JR_H %4u  JR_V %4u  AUX1 %4u  AUX2 %4u  SW1 %4u  SW2 %4u\r\n",
            g_in.ch[0], g_in.ch[1], g_in.ch[2], g_in.ch[3], g_in.ch[4], g_in.ch[5], g_in.ch[6], g_in.ch[7]);
    cprintf(c, "raw JL_H %4u  JL_V %4u  JR_H %4u  JR_V %4u  AUX1 %4u  AUX2 %4u\r\n",
            g_in.raw[0], g_in.raw[1], g_in.raw[2], g_in.raw[3], g_in.raw[4], g_in.raw[5]);
    cprintf(c, "sw  SW1(J21) %s  SW2(J22) %s  KEY %s  POWER %s\r\n",
            (g_in.sw & SWB_SW1) ? "CLOSED" : "open", (g_in.sw & SWB_SW2) ? "CLOSED" : "open",
            (g_in.sw & SWB_KEY) ? "PRESSED" : "-", (g_in.sw & SWB_PWR) ? "PRESSED" : "-");
}

static void show_bat(console_t *c)
{
    char a[12], b1[12], b2[12];
    mv(a, sizeof a, g_bat.pack_mv); mv(b1, sizeof b1, g_bat.cell1_mv); mv(b2, sizeof b2, g_bat.cell2_mv);
    cprintf(c, "BAT pack %s  cell1 %s  cell2 %s  state %s%s%s  (low %umV crit %umV/cell, auto-off %s)\r\n",
            a, b1, b2, battery_state_name(g_bat.state), g_bat.imbalance ? "  IMBALANCE" : "", g_bat.mid_ok ? "" : "  MID-TAP INVALID (R25/R26?) -> pack/2",
            g_cfg.cell_low_mv, g_cfg.cell_crit_mv, onoff(g_cfg.auto_off));
}

static void show_power(console_t *c)
{
    cprintf(c, "PWR state %-8s  btn(PB5) %s  pi_running(" PS_RUN ") %u\r\n", power_state_name(power_state()),
            inputs_pwr_btn_raw() ? "PRESSED" : "-", inputs_pi_running_raw());
    cprintf(c, "    HOLD(" PS_HOLD ") %u [%s]  PI_EN(" PS_PIEN ") %u [%s]  SHDN_REQ(" PS_SHDN ") %u [%s]  no_pi %s\r\n",
            pin_out_get(PWR_HOLD_PORT, PWR_HOLD_PIN), ovr(g_ovr.hold),
            pin_out_get(PI_EN_PORT, PI_EN_PIN), ovr(g_ovr.pien),
            pin_out_get(PI_SHDN_PORT, PI_SHDN_PIN), ovr(g_ovr.shdn), onoff(g_cfg.no_pi));
}

static void show_adc(console_t *c)
{
    static const char *const n[AIN_COUNT] = { "PA3 JL_H", "PA4 JL_V", "PA5 JR_H", "PA6 JR_V", "PA7 AUX1",
#ifdef BOARD_V1F
                                              "PB0 AUX2", "PA1 VBAT", "PB1 VCELL", "PA0 ISENSE", "VREFINT" };
#else
                                              "PB0 AUX2", "PA1 VBAT", "PA2 VCELL", "VREFINT" };
#endif
    cprintf(c, "VDDA %u mV  DMA blocks %lu (~780/s, 16 scans, interquartile mean)\r\n", adc_vdda_mv(),
            (unsigned long)adc_blocks());
    for (int i = 0; i < AIN_COUNT; i++) cprintf(c, "  %-9s raw %4u  %4u mV\r\n", n[i], adc_raw(i), adc_mv(i));
}

static void show_status(console_t *c)
{
    show_power(c);
    show_bat(c);
    show_rc(c);
    cprintf(c, "UART mode %s bus %s  rx_frames %lu crc_err %lu line_err %lu tx_drop %lu", mode_name(uart_pi_mode()),
            uart_pi_bus_on() ? "on" : "OFF(no 5V)",
            (unsigned long)g_uart_stats.rx_frames, (unsigned long)g_uart_stats.rx_crc_err,
            (unsigned long)g_uart_stats.rx_line_err, (unsigned long)g_uart_stats.tx_drop);
#ifndef BOARD_V1F
    if (uart_pi_mode() == UART_MODE_E77)
#endif
        cprintf(c, "  crsf_frames %lu (%s)", (unsigned long)crsf_e77_frames(), g_cfg.crsf_invert ? "inverted" : "normal");
    cprintf(c, "\r\nUSB %s  uptime %lu s  VDDA %u mV  reset %s\r\n", usb_cdc_configured() ? "configured" : "-",
            (unsigned long)(HAL_GetTick() / 1000u), adc_vdda_mv(), board_reset_cause());
}

static void mon_line(console_t *c)
{
    char a[12];
    mv(a, sizeof a, g_bat.pack_mv);
    cprintf(c, "L %4u %4u  R %4u %4u  P %4u %4u  SW %c%c%c%c  BAT %s %-8s  %s pi=%u en=%u\r\n",
            g_in.ch[0], g_in.ch[1], g_in.ch[2], g_in.ch[3], g_in.ch[4], g_in.ch[5],
            (g_in.sw & SWB_SW1) ? '1' : '.', (g_in.sw & SWB_SW2) ? '2' : '.',
            (g_in.sw & SWB_KEY) ? 'K' : '.', (g_in.sw & SWB_PWR) ? 'P' : '.',
            a, battery_state_name(g_bat.state), power_state_name(power_state()),
            inputs_pi_running_raw(), pin_out_get(PI_EN_PORT, PI_EN_PIN));
}

/* ---------------- self test ---------------- */
static int fails;
static void chk(console_t *c, bool ok, const char *what, const char *fmt, ...)
{
    char b[120];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    cprintf(c, "  [%s] %-22s %s\r\n", ok ? " OK " : "FAIL", what, b);
    if (!ok) fails++;
}
static void info(console_t *c, const char *what, const char *fmt, ...)
{
    char b[120];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    cprintf(c, "  [info] %-22s %s\r\n", what, b);
}

static void self_test(console_t *c)
{
    fails = 0;
    cprintf(c, "--- self test ---\r\n");
    chk(c, g_hse_ok, HSE_NAME " crystal", g_hse_ok ? "running" : "failed, on HSI");
    uint16_t v = adc_vdda_mv();
    chk(c, v > 3100 && v < 3500, "VDDA (3V3 rail)", "%u mV", v);
    for (int i = 0; i < N_AXES; i++) {
        uint16_t r = g_in.raw[i];
        bool rail = r < 30 || r > 4065;
        info(c, axis_name(i), "raw %4u -> %4u us%s", r, g_in.ch[i],
             rail ? "  (at a rail: unplugged/shorted, or stick at the end)" : "");
    }
    info(c, "switches", "SW1 %s  SW2 %s  KEY %s", (g_in.sw & SWB_SW1) ? "closed" : "open",
         (g_in.sw & SWB_SW2) ? "closed" : "open", (g_in.sw & SWB_KEY) ? "pressed" : "-");
    info(c, "power button (PB5)", inputs_pwr_btn_raw() ? "pressed" : "released");
    info(c, "PI_RUNNING (" PS_RUN ")", inputs_pi_running_raw() ? "high (Pi up)" : "low (no Pi / Pi off)");
    if (g_bat.state == BAT_NONE) {
        info(c, "battery", "none - running from USB (%u mV on VSYS)", g_bat.pack_mv);
    } else {
        chk(c, g_bat.pack_mv > 6000 && g_bat.pack_mv < 8700, "battery pack", "%u mV", g_bat.pack_mv);
        chk(c, !g_bat.imbalance, "cell balance", "%u / %u mV", g_bat.cell1_mv, g_bat.cell2_mv);
        chk(c, g_bat.state == BAT_OK, "battery level", "%s", battery_state_name(g_bat.state));
    }
    info(c, "power state", "%s  HOLD %u  PI_EN %u  SHDN %u", power_state_name(power_state()),
         pin_out_get(PWR_HOLD_PORT, PWR_HOLD_PIN), pin_out_get(PI_EN_PORT, PI_EN_PIN),
         pin_out_get(PI_SHDN_PORT, PI_SHDN_PIN));
    info(c, "config", g_cfg_from_flash ? "loaded from flash" : "defaults (run 'cal' then 'save')");
    info(c, "USART1 / Pi", "mode %s, %lu good frames from the Pi", mode_name(uart_pi_mode()),
         (unsigned long)g_uart_stats.rx_frames);
    cprintf(c, "--- %d failure(s). More: 'test led', 'test uart', 'test shdn', 'mon' ---\r\n", fails);
}

/* ---------------- command parsing ---------------- */
static int tok(char *s, char **v, int max)
{
    int n = 0;
    while (*s && n < max) {
        while (*s == ' ' || *s == '\t') s++;
        if (!*s) break;
        v[n++] = s;
        while (*s && *s != ' ' && *s != '\t') s++;
        if (*s) *s++ = 0;
    }
    return n;
}
static bool is(const char *a, const char *b) { return a && strcmp(a, b) == 0; }
static int parse_onoff(const char *a) { return is(a, "on") || is(a, "1") ? 1 : is(a, "off") || is(a, "0") ? 0 : is(a, "auto") ? -1 : -2; }

static void help(console_t *c)
{
    cprintf(c,
        "status | test | mon [ms] | rc | adc | bat | power | ver\r\n"
        "cal start -> move every stick/pot to both ends -> centre sticks -> cal center -> save\r\n"
        "cal show | cal cancel | cal reset | inv <1-8> on|off | deadband <us> | map a,b,..h | aux3 <1|2> on|off | cfg\r\n"
        "bat cal <pack mV> | bat cellcal <bottom cell mV> | bat low <mV> | bat crit <mV> | autooff on|off\r\n");
    cprintf(c,
        "pin hold|pien|shdn|led|bpled on|off|auto   (manual outputs; 'pin hold off' on battery = power off)\r\n"
        "test led | test shdn | test uart (bridge J6 pin 8-10) | test all\r\n"
        "uart bin|text|e77  (e77: CRSF on J6 pin 10, bridge 10->7) | crsf inv on|off | rate <5-100>\r\n"
        "nopi on|off | power off | save | defaults | reset | dfu\r\n");
}

void console_exec(console_t *c, char *line)
{
    char *v[6] = {0};
    int n = tok(line, v, 6);
    if (n == 0) return;
    const char *a0 = v[0], *a1 = v[1], *a2 = v[2];

    if (is(a0, "help") || is(a0, "?")) help(c);
    else if (is(a0, "ver")) cprintf(c, "fw %s built %s %s, uid %08lX\r\n", FW_VERSION, __DATE__, __TIME__,
                                    (unsigned long)board_uid_hash());
    else if (is(a0, "status")) show_status(c);
    else if (is(a0, "rc")) show_rc(c);
    else if (is(a0, "adc")) show_adc(c);
    else if (is(a0, "adcscan")) {
        /* pin of every ADC1 channel (LQFP64): ch0-7 PA0-PA7, ch8 PB0, ch9 PB1, ch10-15 PC0-PC5 */
        static const char *const pin[16] = { "PA0", "PA1", "PA2", "PA3", "PA4", "PA5", "PA6", "PA7",
                                             "PB0", "PB1", "PC0", "PC1", "PC2", "PC3", "PC4", "PC5" };
        uint16_t a[16], b[16];
        adc_scan_all(a, b);
        (void)pin;
        /* compact: the Pi link drops long bursts; ch0..15 = PA0-7 PB0 PB1 PC0-5 */
        cprintf(c, "scanA %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u\r\n", a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7],
                a[8], a[9], a[10], a[11], a[12], a[13], a[14], a[15]);
        cprintf(c, "scanB %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u\r\n", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
                b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    }
    else if (is(a0, "power")) {
        if (is(a1, "off")) { power_request_off(); cprintf(c, "shutdown requested (same as holding the button 6 s)\r\n"); }
        else show_power(c);
    }
    else if (is(a0, "mon")) {
        int ms = a1 ? atoi(a1) : 200;
        if (ms < 20) ms = 20;
        if (ms > 5000) ms = 5000;
        c->mon_ms = (uint16_t)ms;
        c->mon_next = HAL_GetTick();
        cprintf(c, "monitor every %d ms, press Enter to stop\r\n", ms);
        return;                                      /* no prompt while streaming */
    }
    else if (is(a0, "test")) {
        if (!a1 || is(a1, "all")) self_test(c);
        else if (is(a1, "led")) { app_test_leds(); cprintf(c, "LED walk: D6 (red LOW), " PS_LED ", both, ...\r\n"); }
        else if (is(a1, "shdn")) { app_test_shdn_pulse(); cprintf(c, PS_SHDN " high for 1 s -> measure J6 pin 11 (GPIO17)\r\n"); }
        else if (is(a1, "uart")) {
            int r = uart_pi_loopback_test();
            cprintf(c, r == -2 ? "USART1 pins are off while PI_EN/+5V is off (turn the system on first)\r\n" :
                       r < 0 ? "not available in e77 mode\r\n" : r ? "UART loopback PASS (" PS_UART ")\r\n"
                                                         : "UART loopback FAIL: bridge J6 pin 8 and pin 10, no Pi fitted\r\n");
        }
        else cprintf(c, "test led|shdn|uart|all\r\n");
    }
    else if (is(a0, "cal")) {
        if (is(a1, "start")) { cal_start(); cprintf(c, "calibrating: move all sticks and pots to both ends, centre the sticks, then 'cal center'\r\n"); }
        else if (is(a1, "center") || is(a1, "centre") || is(a1, "done")) {
            int k = cal_center();
            if (k < 0) cprintf(c, "run 'cal start' first\r\n");
            else {
                for (int i = 0; i < N_AXES; i++) {
                    int8_t r = cal_result(i);
                    cprintf(c, "  %s %s  %u..%u..%u\r\n", axis_name(i),
                            r == 1 ? "OK" : r == 2 ? "OK (no spring: centre = middle)" : "kept (not moved)",
                            g_cfg.axis[i].min, g_cfg.axis[i].center, g_cfg.axis[i].max);
                }
                cprintf(c, "%d of 6 axes updated. 'save' to keep it\r\n", k);
            }
        }
        else if (is(a1, "cancel")) { cal_cancel(); cprintf(c, "cancelled\r\n"); }
        else if (is(a1, "reset")) {
            for (int i = 0; i < N_AXES; i++) g_cfg.axis[i] = (axis_cal_t){ 0, 2048, 4095 };
            cprintf(c, "calibration reset to 0/2048/4095 (not saved)\r\n");
        }
        else {
            for (int i = 0; i < N_AXES; i++)
                cprintf(c, "  %d %-4s min %4u center %4u max %4u %s\r\n", i + 1, axis_name(i), g_cfg.axis[i].min,
                        g_cfg.axis[i].center, g_cfg.axis[i].max, (g_cfg.invert & (1u << i)) ? "INVERTED" : "");
            cprintf(c, "  deadband %u us%s\r\n", g_cfg.deadband_us, cal_active() ? "   (calibration running)" : "");
        }
    }
    else if (is(a0, "inv")) {
        int i = a1 ? atoi(a1) - 1 : -1, o = parse_onoff(a2);
        if (i < 0 || i >= N_CH || o < 0) cprintf(c, "inv <1-8> on|off  (1-6 axes, 7 SW1, 8 SW2)\r\n");
        else {
            if (o) g_cfg.invert |= 1u << i; else g_cfg.invert &= ~(1u << i);
            cprintf(c, "%s %s\r\n", i < N_AXES ? axis_name(i) : (i == 6 ? "SW1" : "SW2"), o ? "inverted" : "normal");
        }
    }
    else if (is(a0, "deadband")) {
        int d = a1 ? atoi(a1) : -1;
        if (d < 0 || d > 100) cprintf(c, "deadband <0-100 us>\r\n");
        else { g_cfg.deadband_us = (uint16_t)d; cprintf(c, "deadband %d us\r\n", d); }
    }
    else if (is(a0, "bat")) {
        int x = a2 ? atoi(a2) : 0;
        if (!a1) show_bat(c);
        else if (is(a1, "cal")) cprintf(c, battery_cal_pack((uint16_t)x) ? "pack scale %u\r\n" : "rejected (give the measured pack voltage in mV, battery connected)\r\n", g_cfg.vbat_scale);
        else if (is(a1, "cellcal")) cprintf(c, battery_cal_cell((uint16_t)x) ? "cell scale %u\r\n" : "rejected (give the measured bottom cell voltage in mV)\r\n", g_cfg.vcell_scale);
        else if (is(a1, "low") && x >= 3000 && x <= 4000) { g_cfg.cell_low_mv = (uint16_t)x; show_bat(c); }
        else if (is(a1, "crit") && x >= 2800 && x <= 3800) { g_cfg.cell_crit_mv = (uint16_t)x; show_bat(c); }
        else cprintf(c, "bat | bat cal <mV> | bat cellcal <mV> | bat low <3000-4000> | bat crit <2800-3800>\r\n");
    }
    else if (is(a0, "autooff")) {
        int o = parse_onoff(a1);
        if (o < 0) cprintf(c, "autooff on|off\r\n"); else { g_cfg.auto_off = (uint8_t)o; cprintf(c, "auto-off on critical battery: %s\r\n", onoff(o)); }
    }
    else if (is(a0, "nopi")) {
        int o = parse_onoff(a1);
        if (o < 0) cprintf(c, "nopi on|off\r\n");
        else { g_cfg.no_pi = (uint8_t)o; power_set_no_pi(o); cprintf(c, "no_pi %s: power-off %s\r\n", onoff(o), o ? "after 1 s if the Pi never ran" : "waits for the Pi (max 30 s)"); }
    }
    else if (is(a0, "pin")) {
        int o = parse_onoff(a2);
        int8_t *t = is(a1, "hold") ? &g_ovr.hold : is(a1, "pien") ? &g_ovr.pien : is(a1, "shdn") ? &g_ovr.shdn :
                    is(a1, "led") ? &g_ovr.led_low : is(a1, "bpled") ? &g_ovr.led_bp : NULL;
        if (!t || o < -1) cprintf(c, "pin hold|pien|shdn|led|bpled on|off|auto\r\n");
        else { *t = (int8_t)o; cprintf(c, "%s -> %s\r\n", a1, ovr(*t)); }
    }
    else if (is(a0, "uart")) {
        uint8_t m = is(a1, "bin") ? UART_MODE_BIN : is(a1, "text") ? UART_MODE_TEXT : is(a1, "e77") ? UART_MODE_E77 : 0xFF;
        if (m == 0xFF) cprintf(c, "uart bin|text|e77   (now %s)\r\n", mode_name(uart_pi_mode()));
        else {
            cprintf(c, "USART1 -> %s%s\r\n", mode_name(m),
                    m == UART_MODE_E77 ? ": CRSF 400k on J6 pin 10, bridge J6 pin 10 -> pin 7 (E77 PB7), no Pi fitted" :
                    m == UART_MODE_TEXT ? ": console on J6 pin 8/10 at 115200" : "");
            app_set_uart_mode(m);
        }
    }
    else if (is(a0, "crsf") && is(a1, "inv")) {
        int o = parse_onoff(a2);
        if (o < 0) cprintf(c, "crsf inv on|off\r\n");
        else {
            g_cfg.crsf_invert = (uint8_t)o;
            app_crsf_apply();
            cprintf(c, "CRSF line %s\r\n", o ? "inverted (JR bay)" : "normal");
        }
    }
    else if (is(a0, "rate")) {
        int r = a1 ? atoi(a1) : 0;
        if (r < 5 || r > 100) cprintf(c, "rate <5-100> Hz (now %u)\r\n", g_cfg.rc_rate_hz);
        else { g_cfg.rc_rate_hz = (uint8_t)r; cprintf(c, "RC frames %d Hz\r\n", r); }
    }
    else if (is(a0, "aux3")) {
        /* aux3 <1|2> on|off : AUX pot input read as a 3-position switch */
        int i = a1 ? atoi(a1) - 1 : -1, o = parse_onoff(a2);
        if (i < 0 || i > 1 || o < 0) cprintf(c, "aux3 <1|2> on|off  (now %u)\r\n", g_cfg.aux3);
        else {
            if (o) g_cfg.aux3 |= 1u << i; else g_cfg.aux3 &= ~(1u << i);
            cprintf(c, "AUX%d %s\r\n", i + 1, o ? "3-position switch" : "pot");
        }
    }
    else if (is(a0, "map")) {
        /* map a,b,c,d,e,f,g,h : CRSF CH1..8 sources, 1-based input index
         * (1 JL_H 2 JL_V 3 JR_H 4 JR_V 5 AUX1 6 AUX2 7 SW1 8 SW2); "map default" */
        if (is(a1, "default")) config_default_map(g_cfg.chmap);
        else if (a1) {
            uint8_t m[8]; int k = 0; const char *s = a1;
            while (*s && k < 8) {
                int x = atoi(s);
                if (x < 1 || x > 8) break;
                m[k++] = (uint8_t)(x - 1);
                while (*s && *s != ',') s++;
                if (*s == ',') s++;
            }
            if (k == 8) memcpy(g_cfg.chmap, m, 8);
            else { cprintf(c, "map <8 sources 1-8, comma separated> | map default\r\n"); return; }
        }
        const uint8_t *m = g_cfg.chmap;
        cprintf(c, "map %u,%u,%u,%u,%u,%u,%u,%u\r\n", m[0] + 1, m[1] + 1, m[2] + 1, m[3] + 1, m[4] + 1, m[5] + 1, m[6] + 1, m[7] + 1);
    }
    else if (is(a0, "cfg")) {
        /* machine readable, one short line each (the Pi link drops long bursts) */
        const uint8_t *m = g_cfg.chmap;
        cprintf(c, "cfg inv=%u db=%u rate=%u crsfinv=%u autooff=%u nopi=%u low=%u crit=%u vs=%u aux3=%u flash=%u map=%u,%u,%u,%u,%u,%u,%u,%u\r\n",
                g_cfg.invert, g_cfg.deadband_us, g_cfg.rc_rate_hz, g_cfg.crsf_invert, g_cfg.auto_off, g_cfg.no_pi,
                g_cfg.cell_low_mv, g_cfg.cell_crit_mv, g_cfg.vbat_scale, g_cfg.aux3, g_cfg_from_flash ? 1u : 0u,
                m[0] + 1, m[1] + 1, m[2] + 1, m[3] + 1, m[4] + 1, m[5] + 1, m[6] + 1, m[7] + 1);
        const axis_cal_t *a = g_cfg.axis;
        cprintf(c, "cfgcal %u,%u,%u %u,%u,%u %u,%u,%u %u,%u,%u %u,%u,%u %u,%u,%u\r\n",
                a[0].min, a[0].center, a[0].max, a[1].min, a[1].center, a[1].max, a[2].min, a[2].center, a[2].max,
                a[3].min, a[3].center, a[3].max, a[4].min, a[4].center, a[4].max, a[5].min, a[5].center, a[5].max);
    }
    else if (is(a0, "save")) cprintf(c, config_save() ? "saved\r\n" : "SAVE FAILED\r\n");
    else if (is(a0, "defaults")) { config_defaults(&g_cfg); power_set_no_pi(false); cprintf(c, "defaults loaded (not saved)\r\n"); }
    else if (is(a0, "reset")) { cprintf(c, "reset\r\n"); HAL_Delay(20); usb_cdc_poll(); HAL_Delay(20); NVIC_SystemReset(); }
    else if (is(a0, "dfu")) {
        cprintf(c, "jumping to the USB DFU bootloader (keep USB connected)\r\n");
        uint32_t t = HAL_GetTick();
        while (HAL_GetTick() - t < 50) { usb_cdc_poll(); board_iwdg_kick(); }
        board_enter_dfu();
    }
    else cprintf(c, "unknown '%s', try 'help'\r\n", a0);
}

void console_input(console_t *c, int ch)
{
    if (c->mon_ms) { c->mon_ms = 0; cprintf(c, "monitor stopped\r\n"); prompt(c); if (ch == '\r' || ch == '\n') return; }
    if (ch == '\r' || ch == '\n') {
        if (ch == '\n' && c->len == 0) return;          /* CR LF */
        if (c->echo) cprintf(c, "\r\n");
        c->line[c->len] = 0;
        c->len = 0;
        console_exec(c, c->line);
        if (!c->mon_ms) prompt(c);
    } else if (ch == 8 || ch == 127) {
        if (c->len) { c->len--; if (c->echo) cprintf(c, "\b \b"); }
    } else if (ch >= 32 && ch < 127 && c->len < sizeof c->line - 1) {
        c->line[c->len++] = (char)ch;
        if (c->echo) { char e = (char)ch; c->write(&e, 1); }
    }
}

void console_tick(console_t *c, uint32_t now)
{
    if (!c->mon_ms || (int32_t)(now - c->mon_next) < 0) return;
    c->mon_next = now + c->mon_ms;
    mon_line(c);
}
