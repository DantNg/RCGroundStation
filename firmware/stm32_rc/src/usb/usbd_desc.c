#include "usbd_core.h"
#include "usbd_ctlreq.h"
#include "board.h"
#include <stdio.h>

#define USBD_VID      0x0483   /* ST Virtual COM Port: driverless on Windows 10+, Linux, macOS */
#define USBD_PID      0x5740
#define USBD_LANGID   0x0409

static uint8_t str_buf[USBD_MAX_STR_DESC_SIZ] __attribute__((aligned(4)));

static uint8_t dev_desc[USB_LEN_DEV_DESC] __attribute__((aligned(4))) = {
    0x12, USB_DESC_TYPE_DEVICE, 0x00, 0x02,
    0x02, 0x02, 0x00,                       /* CDC */
    USB_MAX_EP0_SIZE,
    LOBYTE(USBD_VID), HIBYTE(USBD_VID), LOBYTE(USBD_PID), HIBYTE(USBD_PID),
    0x00, 0x02,
    USBD_IDX_MFC_STR, USBD_IDX_PRODUCT_STR, USBD_IDX_SERIAL_STR,
    USBD_MAX_NUM_CONFIGURATION
};

static uint8_t langid_desc[USB_LEN_LANGID_STR_DESC] __attribute__((aligned(4))) = {
    USB_LEN_LANGID_STR_DESC, USB_DESC_TYPE_STRING, LOBYTE(USBD_LANGID), HIBYTE(USBD_LANGID)
};

static uint8_t *d_device(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; *len = sizeof dev_desc; return dev_desc; }
static uint8_t *d_langid(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; *len = sizeof langid_desc; return langid_desc; }
static uint8_t *str(const char *a, uint16_t *len) { USBD_GetString((uint8_t *)a, str_buf, len); return str_buf; }
static uint8_t *d_mfr(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return str("DIY Drone Systems", len); }
static uint8_t *d_prod(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return str("RC CM5 Controller (STM32F401)", len); }
static uint8_t *d_cfg(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return str("CDC Config", len); }
static uint8_t *d_itf(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return str("CDC Console", len); }
static uint8_t *d_serial(USBD_SpeedTypeDef s, uint16_t *len)
{
    (void)s;
    const uint32_t *uid = (const uint32_t *)UID_BASE;
    char b[28];
    snprintf(b, sizeof b, "%08lX%08lX%08lX", (unsigned long)uid[2], (unsigned long)uid[1], (unsigned long)uid[0]);
    return str(b, len);
}

USBD_DescriptorsTypeDef FS_Desc = { d_device, d_langid, d_mfr, d_prod, d_serial, d_cfg, d_itf };
