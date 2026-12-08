#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Pi power control. Call power_init() first thing after GPIO init, then power_tick() every 10 ms. */
typedef struct { bool btn_pressed, pi_running; } power_in_t;             /* PB5 low = pressed, PB7 high = Pi running */
typedef struct { bool hold, pi_en, shdn_req; } power_out_t;              /* PB10, PB1, PB6 */
typedef enum { PW_WAIT_ON, PW_ON, PW_SHUTDOWN, PW_PI_OFF, PW_RELEASE, PW_DEAD } power_state_t;
void power_init(power_in_t in, uint32_t now_ms);
power_out_t power_tick(power_in_t in, uint32_t now_ms);
power_state_t power_state(void);

/* Same as a 6 s press (low battery, console "power off"). Ignored unless the state is PW_ON. */
void power_request_off(void);
/* No Pi fitted: if the Pi was never seen running, cut after 1 s instead of waiting T_SHDN_MAX. */
void power_set_no_pi(bool no_pi);
/* Warm reset (watchdog, DFU, NRST) while the system was on: go straight back to PW_ON. */
void power_resume_on(uint32_t now_ms);
