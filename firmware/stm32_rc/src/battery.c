/* 2S pack: PA1 = VSYS * 33/133 (R8/R9), PA2 = middle tap * 1/2 (R25/R26). */
#include "battery.h"
#include "adc.h"
#include "config.h"
#include "power_ctrl.h"

battery_t g_bat;

#define NO_BAT_MV      2000u   /* below this the board runs from USB only */
#define HYST_MV         100u
#define T_LOW_MS       2000u
#define T_CRIT_MS      5000u
#define T_AUTO_OFF_MS 10000u

static uint32_t f_pack, f_mid;          /* IIR state, mV << 4 */
static bool init;
static uint32_t t_below_low, t_below_crit, t_crit;

static uint32_t raw_pack_mv(void) { return (uint32_t)adc_mv(AIN_VBAT) * 133u / 33u; }
static uint32_t raw_mid_mv(void)  { return (uint32_t)adc_mv(AIN_VCELL) * 2u; }

void battery_tick_10ms(uint32_t now)
{
    uint32_t p = raw_pack_mv() * g_cfg.vbat_scale / 10000u;
    uint32_t m = raw_mid_mv() * g_cfg.vcell_scale / 10000u;
    if (!init) { f_pack = p << 4; f_mid = m << 4; init = true; }
    f_pack += (int32_t)((p << 4) - f_pack) / 8;     /* ~80 ms time constant */
    f_mid  += (int32_t)((m << 4) - f_mid) / 8;
    p = f_pack >> 4; m = f_mid >> 4;

    /* Middle tap sanity: ADC at the rail (R26 missing, tap open) or a cell outside 25..75 % of the pack
     * is a wiring fault, not a dead cell. Then judge the pack as two equal cells instead of shutting down. */
    g_bat.mid_ok = adc_raw(AIN_VCELL) < 4050u && m * 4u > p && m * 4u < p * 3u;
    if (!g_bat.mid_ok) m = p / 2u;

    g_bat.pack_mv = (uint16_t)p;
    g_bat.cell1_mv = (uint16_t)(m < p ? m : p);
    g_bat.cell2_mv = (uint16_t)(p > m ? p - m : 0);
    g_bat.min_cell_mv = g_bat.cell1_mv < g_bat.cell2_mv ? g_bat.cell1_mv : g_bat.cell2_mv;

    if (p < NO_BAT_MV) {
        g_bat.state = BAT_NONE;
        g_bat.imbalance = false;
        t_below_low = t_below_crit = 0;
        return;
    }
    uint16_t c = g_bat.min_cell_mv;
    int d = (int)g_bat.cell1_mv - (int)g_bat.cell2_mv;
    g_bat.imbalance = g_bat.mid_ok && (d > 200 || d < -200);

    bool below_low = c < g_cfg.cell_low_mv;
    bool below_crit = c < g_cfg.cell_crit_mv;
    if (below_low) { if (!t_below_low) t_below_low = now | 1u; } else t_below_low = 0;
    if (below_crit) { if (!t_below_crit) t_below_crit = now | 1u; } else t_below_crit = 0;

    bat_state_t s = g_bat.state == BAT_NONE ? BAT_OK : g_bat.state;
    switch (s) {
    case BAT_OK:
        if (t_below_crit && now - t_below_crit >= T_CRIT_MS) s = BAT_CRIT;
        else if (t_below_low && now - t_below_low >= T_LOW_MS) s = BAT_LOW;
        break;
    case BAT_LOW:
        if (t_below_crit && now - t_below_crit >= T_CRIT_MS) s = BAT_CRIT;
        else if (c > g_cfg.cell_low_mv + HYST_MV) s = BAT_OK;
        break;
    case BAT_CRIT:
        if (c > g_cfg.cell_crit_mv + HYST_MV) s = BAT_LOW;
        break;
    default: break;
    }
    if (s == BAT_CRIT && g_bat.state != BAT_CRIT) t_crit = now;
    g_bat.state = s;

    if (s == BAT_CRIT && g_cfg.auto_off && !g_bat.auto_off_fired && now - t_crit >= T_AUTO_OFF_MS &&
        power_state() == PW_ON) {
        g_bat.auto_off_fired = true;
        power_request_off();
    }
}

const char *battery_state_name(bat_state_t s)
{
    switch (s) {
    case BAT_NONE: return "NONE(USB)";
    case BAT_OK:   return "OK";
    case BAT_LOW:  return "LOW";
    case BAT_CRIT: return "CRITICAL";
    }
    return "?";
}

static bool cal(uint16_t *scale, uint32_t raw_mv, uint16_t real_mv)
{
    if (raw_mv < 500 || real_mv < 500) return false;
    uint32_t s = (uint32_t)real_mv * 10000u / raw_mv;
    if (s < 8000 || s > 12000) return false;       /* more than 20 % off: wrong wiring, not a trim */
    *scale = (uint16_t)s;
    init = false;
    return true;
}

bool battery_cal_pack(uint16_t real_mv) { return cal(&g_cfg.vbat_scale, raw_pack_mv(), real_mv); }
bool battery_cal_cell(uint16_t real_mv) { return cal(&g_cfg.vcell_scale, raw_mid_mv(), real_mv); }
