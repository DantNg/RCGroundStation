#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct console {
    const char *name;
    void (*write)(const char *s, unsigned n);
    bool echo;
    char line[100];
    uint8_t len;
    uint16_t mon_ms;              /* 0 = monitor off */
    uint32_t mon_next;
} console_t;

extern console_t con_usb, con_uart, con_pi;

void console_input(console_t *c, int ch);
void console_exec(console_t *c, char *line);
void console_tick(console_t *c, uint32_t now);
void console_banner(console_t *c);
void cprintf(console_t *c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
