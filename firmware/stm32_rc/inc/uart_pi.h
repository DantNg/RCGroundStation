#pragma once
#include <stdbool.h>
#include <stdint.h>

/* USART1 (PA9 TX / PA10 RX) to the Pi, J6 pins 10 / 8.
 *
 * BIN mode frame (both directions, little endian):
 *   0xA5 0x5A type len payload[len] crc8      crc8 = CRC-8/DVB-S2 over type, len, payload
 * STM32 -> Pi
 *   0x01 RC      (rc_rate_hz)  u16 ch[8] (us), u16 raw[6], u8 sw, u8 seq                  30 B
 *   0x02 STATUS  (5 Hz)        u16 pack_mv, cell1_mv, cell2_mv, vdda_mv,
 *                              u8 bat_state, u8 pwr_state, u8 flags, u8 reset_cause,
 *                              u32 uptime_ms, u16 fw_version                              20 B
 *   0x03 TEXT    console output (reply to 0x11)
 * Pi -> STM32
 *   0x10 PING    -> immediate STATUS
 *   0x11 TEXT    one console command line, e.g. "status" or "cal start"
 */
enum { PF_RC = 0x01, PF_STATUS = 0x02, PF_TEXT = 0x03, PF_PING = 0x10, PF_CMD = 0x11 };

typedef struct {
    uint32_t rx_frames, rx_crc_err, rx_line_err, tx_drop;
} uart_pi_stats_t;
extern uart_pi_stats_t g_uart_stats;

void uart_pi_init(uint8_t mode);
void uart_pi_set_mode(uint8_t mode);
uint8_t uart_pi_mode(void);
void uart_pi_write(const void *p, unsigned n);
int  uart_pi_getc(void);
void uart_pi_send_frame(uint8_t type, const void *payload, uint8_t len);
void uart_pi_poll(void);                  /* BIN mode: parse and dispatch frames */
int  uart_pi_loopback_test(void);         /* J6 pin 8 <-> pin 10 bridged: 1 pass, 0 fail, -1 e77 mode, -2 bus off */
/* PA9/PA10 high impedance while the Pi/E77 have no +5V (no back-powering) */
void uart_pi_bus_enable(bool en);
bool uart_pi_bus_on(void);

/* implemented by main.c */
void proto_on_frame(uint8_t type, const uint8_t *p, uint8_t len);
