/* Hold 3 s: Pi on.  Hold 6 s: ask the Pi to shut down, wait for it, cut the Pi, then cut the STM32 itself. */
#include "power_ctrl.h"
#define T_ON        3000u
#define T_OFF       6000u
#define T_SHDN_MAX 30000u   /* Pi never answered: cut anyway */
#define T_SHDN_NOPI 1000u   /* no_pi set and the Pi was never seen running */
#define T_GRACE     3000u   /* Pi signalled halted: let the rootfs finish */
#define T_HALTED    5000u   /* Pi halted by itself (sudo poweroff) */
#define T_PI_OFF    1000u

static power_state_t st;
static power_out_t out;
static uint32_t t_state, t_btn, t_low;
static bool btn_prev, armed, seen_run, low, req_off, no_pi;

static void go(power_state_t s, uint32_t now) { st = s; t_state = now; low = false; }

void power_init(power_in_t in, uint32_t now)
{
    out = (power_out_t){0};
    btn_prev = in.btn_pressed; t_btn = now; seen_run = in.pi_running; armed = false; req_off = false;
    if (in.pi_running) { out.hold = out.pi_en = true; go(PW_ON, now); }   /* STM32 was reset/flashed: keep the Pi alive */
    else go(PW_WAIT_ON, now);
}

void power_resume_on(uint32_t now)
{
    out.hold = out.pi_en = true; out.shdn_req = false;
    seen_run = false; armed = false; req_off = false;
    go(PW_ON, now);
}

void power_request_off(void) { if (st == PW_ON) req_off = true; }
void power_set_no_pi(bool v) { no_pi = v; }

power_out_t power_tick(power_in_t in, uint32_t now)
{
    if (in.btn_pressed != btn_prev) { btn_prev = in.btn_pressed; t_btn = now; }
    uint32_t held = in.btn_pressed ? now - t_btn : 0;

    if (in.pi_running) { low = false; }
    else if (!low) { low = true; t_low = now; }

    switch (st) {
    case PW_WAIT_ON:                    /* only the button keeps the STM32 alive here: release early = off */
        req_off = false;
        if (held >= T_ON) { out.hold = out.pi_en = true; seen_run = false; armed = false; go(PW_ON, now); }
        break;
    case PW_ON:
        if (!in.btn_pressed) armed = true;             /* the 3 s press must be released first */
        if (in.pi_running) seen_run = true;
        if ((armed && held >= T_OFF) || req_off) { req_off = false; out.shdn_req = true; go(PW_SHUTDOWN, now); }
        else if (seen_run && low && now - t_low >= T_HALTED) { go(PW_PI_OFF, now); out.pi_en = false; }
        break;
    case PW_SHUTDOWN: {
        if (in.pi_running) seen_run = true;
        uint32_t t_max = (no_pi && !seen_run) ? T_SHDN_NOPI : T_SHDN_MAX;
        if ((seen_run && low && now - t_low >= T_GRACE) || now - t_state >= t_max) {
            out.pi_en = false; out.shdn_req = false; go(PW_PI_OFF, now);
        }
        break;
    }
    case PW_PI_OFF:
        if (now - t_state >= T_PI_OFF) go(PW_RELEASE, now);
        break;
    case PW_RELEASE:                    /* the pressed button would keep us powered */
        if (!in.btn_pressed) { out.hold = false; go(PW_DEAD, now); }
        break;
    case PW_DEAD:                       /* still alive: USB powered */
        if (now - t_state >= 2000u && !in.btn_pressed) { btn_prev = false; go(PW_WAIT_ON, now); }
        break;
    }
    return out;
}

power_state_t power_state(void) { return st; }
