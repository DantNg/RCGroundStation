#include "power_ctrl.h"
#include <assert.h>
#include <stdio.h>
static uint32_t t; static power_out_t o;
static void run(uint32_t ms, bool b, bool r){ for(uint32_t e=t+ms;t<e;t+=10) o=power_tick((power_in_t){b,r},t); }
int main(void){
  power_init((power_in_t){1,0},t); run(2500,1,0); assert(!o.hold&&!o.pi_en);
  power_init((power_in_t){1,0},t); run(3100,1,0); assert(o.hold&&o.pi_en);
  run(8000,1,0); assert(!o.shdn_req);                         /* same press must not shut down */
  run(20000,0,0); run(5000,0,1); assert(o.pi_en);
  run(5500,1,1); run(100,0,1); assert(!o.shdn_req);           /* short press ignored */
  run(6100,1,1); assert(o.shdn_req&&o.pi_en&&o.hold);
  run(8000,1,1); assert(o.pi_en);                             /* Pi still shutting down */
  run(2000,1,0); assert(o.pi_en); run(1500,1,0); assert(!o.pi_en&&o.hold);
  run(3000,1,0); assert(o.hold); run(50,0,0); assert(!o.hold);
  power_init((power_in_t){0,1},t); run(10,0,1); assert(o.hold&&o.pi_en);          /* reset while running */
  run(6000,0,0); assert(!o.pi_en); run(1200,0,0); assert(!o.hold);                /* sudo poweroff */
  power_init((power_in_t){1,0},t); run(3100,1,0); run(100,0,0); run(6100,1,0); assert(o.shdn_req);
  run(30100,0,0); assert(!o.pi_en);                           /* hung Pi: timeout */
  /* firmware request (low battery / console), no Pi fitted, no_pi off: still waits 30 s */
  power_init((power_in_t){1,0},t); run(3100,1,0); run(100,0,0);
  power_request_off(); run(10,0,0); assert(o.shdn_req&&o.pi_en);
  run(29000,0,0); assert(o.pi_en); run(1100,0,0); assert(!o.pi_en);
  run(1100,0,0); assert(!o.hold);
  /* no_pi: cut after 1 s */
  power_set_no_pi(true);
  power_init((power_in_t){1,0},t); run(3100,1,0); run(100,0,0); run(6100,1,0); assert(o.shdn_req);
  run(1100,1,0); assert(!o.pi_en&&o.hold); run(1100,1,0); assert(o.hold); run(20,0,0); assert(!o.hold);
  /* no_pi but the Pi did run: normal handshake still used */
  power_init((power_in_t){1,0},t); run(3100,1,0); run(2000,0,1); power_request_off(); run(10,0,1);
  assert(o.shdn_req); run(5000,0,1); assert(o.pi_en); run(3100,0,0); assert(!o.pi_en);
  power_set_no_pi(false);
  /* request ignored while waiting for the 3 s press */
  power_init((power_in_t){1,0},t); power_request_off(); run(3100,1,0); assert(o.hold&&!o.shdn_req);
  /* warm reset resume without a Pi */
  power_init((power_in_t){0,0},t); power_resume_on(t); run(5000,0,0); assert(o.hold&&o.pi_en&&power_state()==PW_ON);
  puts("all pass"); return 0; }
