#include "inputs.h"
#include "adc.h"
#include "config.h"

inputs_t g_in;

static const char *const names[N_AXES] = { "JL_H", "JL_V", "JR_H", "JR_V", "AUX1", "AUX2" };
const char *axis_name(int i) { return (i >= 0 && i < N_AXES) ? names[i] : "?"; }

bool inputs_pwr_btn_raw(void) { return !pin_read(PWR_BTN_PORT, PWR_BTN_PIN); }
bool inputs_pi_running_raw(void) { return pin_read(PI_RUN_PORT, PI_RUN_PIN); }

/* ---- calibration: track min/max while active, center captured at the end ---- */
static bool cal_on;
static uint16_t cmin[N_AXES], cmax[N_AXES];

void cal_start(void)
{
    for (int i = 0; i < N_AXES; i++) { cmin[i] = 4095; cmax[i] = 0; }
    cal_on = true;
}
bool cal_active(void) { return cal_on; }
void cal_cancel(void) { cal_on = false; }

int cal_center(void)
{
    int ok = 0;
    if (!cal_on) return -1;
    for (int i = 0; i < N_AXES; i++) {
        uint16_t c = g_in.raw[i];
        if (cmax[i] <= cmin[i] || cmax[i] - cmin[i] < 1000) continue;   /* not moved: keep old */
        if (i < 4 && (c <= cmin[i] + 200 || c + 200 >= cmax[i])) continue;  /* stick not centred */
        g_cfg.axis[i].min = cmin[i];
        g_cfg.axis[i].max = cmax[i];
        g_cfg.axis[i].center = i < 4 ? c : (uint16_t)((cmin[i] + cmax[i]) / 2);
        ok++;
    }
    cal_on = false;
    return ok;
}

/* ---- mapping ---- */
static uint16_t map_axis(int i, uint16_t raw)
{
    const axis_cal_t *a = &g_cfg.axis[i];
    int32_t us;
    if (i >= 4) {                       /* pots: linear min..max */
        int32_t span = (int32_t)a->max - a->min;
        if (span < 100) span = 100;
        us = 1000 + ((int32_t)raw - a->min) * 1000 / span;
    } else {                            /* sticks: two halves around the center */
        if (raw >= a->center) {
            int32_t span = (int32_t)a->max - a->center; if (span < 50) span = 50;
            us = 1500 + ((int32_t)raw - a->center) * 500 / span;
        } else {
            int32_t span = (int32_t)a->center - a->min; if (span < 50) span = 50;
            us = 1500 - ((int32_t)a->center - raw) * 500 / span;
        }
        int32_t db = g_cfg.deadband_us, d = us - 1500;
        if (db > 0 && db < 200) {
            if (d > -db && d < db) d = 0;
            else d = d > 0 ? (d - db) * 500 / (500 - db) : (d + db) * 500 / (500 - db);
            us = 1500 + d;
        }
    }
    if (us < 1000) us = 1000;
    if (us > 2000) us = 2000;
    if (g_cfg.invert & (1u << i)) us = 3000 - us;
    return (uint16_t)us;
}

/* ---- switches: 3 equal samples in a row ---- */
static uint8_t sw_last, sw_cnt;

void inputs_tick_10ms(void)
{
    for (int i = 0; i < N_AXES; i++) {
        uint16_t r = adc_raw(i);
        g_in.raw[i] = r;
        if (cal_on) { if (r < cmin[i]) cmin[i] = r; if (r > cmax[i]) cmax[i] = r; }
        g_in.ch[i] = map_axis(i, r);
    }
    uint8_t s = 0;
    if (!pin_read(SW1_PORT, SW1_PIN)) s |= SWB_SW1;
    if (!pin_read(SW2_PORT, SW2_PIN)) s |= SWB_SW2;
    if (!pin_read(KEY_PORT, KEY_PIN)) s |= SWB_KEY;
    if (inputs_pwr_btn_raw())         s |= SWB_PWR;
    if (s == sw_last) { if (sw_cnt < 3 && ++sw_cnt == 3) g_in.sw = s; }
    else { sw_last = s; sw_cnt = 1; }
    g_in.ch[6] = (g_in.sw & SWB_SW1) ? 2000 : 1000;
    g_in.ch[7] = (g_in.sw & SWB_SW2) ? 2000 : 1000;
}
