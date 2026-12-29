#include "inputs.h"
#include "adc.h"
#include "config.h"
#include "power_ctrl.h"

#define CAL_MIN_SPAN 400   /* counts an axis must travel during "cal start" to be taken */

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

/* Per axis: 1 = taken, 0 = not moved (kept old). A stick released off-centre (throttle without a spring)
 * is calibrated too, its centre = middle of the travel. Result per axis in cal_result(). */
static int8_t cres[N_AXES];
int8_t cal_result(int i) { return (i >= 0 && i < N_AXES) ? cres[i] : 0; }

int cal_center(void)
{
    int ok = 0;
    if (!cal_on) return -1;
    for (int i = 0; i < N_AXES; i++) {
        cres[i] = 0;
        uint16_t c = g_in.raw[i];
        if (cmax[i] <= cmin[i] || cmax[i] - cmin[i] < CAL_MIN_SPAN) continue;   /* not moved: keep old */
        uint16_t m = (uint16_t)((cmax[i] - cmin[i]) / 40u);                    /* 2.5 % in: ends reach 1000/2000 */
        uint16_t lo = cmin[i] + m, hi = cmax[i] - m;
        bool centred = c > lo + (hi - lo) / 5u && c < hi - (hi - lo) / 5u;      /* middle 60 % */
        g_cfg.axis[i].min = lo;
        g_cfg.axis[i].max = hi;
        g_cfg.axis[i].center = (i < 4 && centred) ? c : (uint16_t)((lo + hi) / 2u);
        cres[i] = (i < 4 && !centred) ? 2 : 1;                                  /* 2: no spring */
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

/* ---- output ----
 * Filtering is done in adc.c (interquartile mean + adaptive IIR, ~780 Hz). Here only a 2 us output
 * hysteresis, and a freeze while the system powers down (a gimbal whose supply sags first must not
 * make the sticks jump). */
#define HYST_US  2

/* ---- AUX as a 3-position switch ----
 * The switch drives the pin hard to GND (low) or 3V3 (high); in the middle it leaves the pin
 * floating, so the reading only creeps away from the rail (C18 + ADC charge sharing, ~1 s).
 * Leaving the rail at all is therefore "mid": a few tens of counts below/above the rail is enough,
 * which is reached ~10-30 ms after the switch moves instead of waiting for the slow drift. */
#define A3_HI_IN  4050
#define A3_HI_OUT 4010
#define A3_LO_IN    45
#define A3_LO_OUT   85
static uint8_t a3_state[2] = { 1, 1 };    /* 0 low, 1 mid, 2 high */
static uint16_t aux3_pos(int k, uint16_t r)
{
    uint8_t s = a3_state[k];
    if (r >= A3_HI_IN || (s == 2 && r >= A3_HI_OUT)) s = 2;
    else if (r <= A3_LO_IN || (s == 0 && r <= A3_LO_OUT)) s = 0;
    else s = 1;
    a3_state[k] = s;
    uint16_t us = s == 2 ? 2000 : s == 0 ? 1000 : 1500;
    if (g_cfg.invert & (1u << (k + 4))) us = (uint16_t)(3000 - us);
    return us;
}

static bool frozen(void)
{
    power_state_t p = power_state();
    return p == PW_SHUTDOWN || p == PW_PI_OFF || p == PW_RELEASE || p == PW_DEAD;
}

/* ---- switches: 3 equal samples in a row ---- */
static uint8_t sw_last, sw_cnt;

void inputs_tick_10ms(void)
{
    static bool started;
    bool hold = frozen() && started;
    started = true;
    if (!hold) {
        for (int i = 0; i < N_AXES; i++) {
            uint16_t r = adc_raw(i);
            g_in.raw[i] = r;
            if (cal_on) { if (r < cmin[i]) cmin[i] = r; if (r > cmax[i]) cmax[i] = r; }
            uint16_t us = (i >= 4 && (g_cfg.aux3 & (1u << (i - 4)))) ? aux3_pos(i - 4, r) : map_axis(i, r);
            int dd = (int)us - (int)g_in.ch[i];
            if (g_in.ch[i] == 0 || dd >= HYST_US || dd <= -HYST_US || us == 1000 || us == 1500 || us == 2000)
                g_in.ch[i] = us;
        }
    }
    uint8_t s = 0;
    if (!pin_read(SW1_PORT, SW1_PIN)) s |= SWB_SW1;
    if (!pin_read(SW2_PORT, SW2_PIN)) s |= SWB_SW2;
#if HAS_KEY
    if (!pin_read(KEY_PORT, KEY_PIN)) s |= SWB_KEY;
#endif
    if (inputs_pwr_btn_raw())         s |= SWB_PWR;
    if (s == sw_last) { if (sw_cnt < 3 && ++sw_cnt == 3) g_in.sw = s; }
    else { sw_last = s; sw_cnt = 1; }
    if (!hold) {
        bool s1 = (g_in.sw & SWB_SW1) != 0, s2 = (g_in.sw & SWB_SW2) != 0;
        if (g_cfg.invert & 0x40u) s1 = !s1;
        if (g_cfg.invert & 0x80u) s2 = !s2;
        g_in.ch[6] = s1 ? 2000 : 1000;
        g_in.ch[7] = s2 ? 2000 : 1000;
    }
}
