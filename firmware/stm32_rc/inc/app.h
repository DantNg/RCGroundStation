#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "power_ctrl.h"

/* manual overrides from the console: -1 = automatic, 0/1 = forced */
typedef struct { int8_t hold, pien, shdn, led_low, led_bp; } overrides_t;
extern overrides_t g_ovr;
extern power_out_t g_pout;        /* what power_ctrl wants */

void app_set_uart_mode(uint8_t m);
void app_test_leds(void);         /* non-blocking LED walk */
void app_test_shdn_pulse(void);   /* 1 s pulse on PB6 */
void app_crsf_apply(void);        /* re-apply CRSF polarity after "crsf inv" */
const char *power_state_name(power_state_t s);
uint8_t app_status_flags(void);
