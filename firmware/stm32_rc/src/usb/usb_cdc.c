#include "usb_cdc.h"
#include "usbd_core.h"
#include "usbd_cdc.h"

extern USBD_DescriptorsTypeDef FS_Desc;
static USBD_HandleTypeDef hUsb;

#define TXN 4096u
#define RXN 256u
static uint8_t txr[TXN], rxr[RXN];
static volatile uint16_t tx_h, tx_t, rx_h, rx_t;
static uint8_t rx_pkt[CDC_DATA_FS_MAX_PACKET_SIZE] __attribute__((aligned(4)));
static uint8_t tx_pkt[CDC_DATA_FS_MAX_PACKET_SIZE] __attribute__((aligned(4)));
static uint8_t line_coding[7] = { 0x00, 0xC2, 0x01, 0x00, 0, 0, 8 };   /* 115200 8N1 */
static volatile bool dtr, open_evt;

static int8_t itf_init(void)
{
    USBD_CDC_SetTxBuffer(&hUsb, tx_pkt, 0);
    USBD_CDC_SetRxBuffer(&hUsb, rx_pkt);
    return USBD_OK;
}
static int8_t itf_deinit(void) { dtr = false; return USBD_OK; }

static int8_t itf_control(uint8_t cmd, uint8_t *pbuf, uint16_t len)
{
    (void)len;
    switch (cmd) {
    case CDC_SET_LINE_CODING: for (int i = 0; i < 7; i++) line_coding[i] = pbuf[i]; break;
    case CDC_GET_LINE_CODING: for (int i = 0; i < 7; i++) pbuf[i] = line_coding[i]; break;
    case CDC_SET_CONTROL_LINE_STATE: {
        USBD_SetupReqTypedef *req = (USBD_SetupReqTypedef *)pbuf;
        bool d = req->wValue & 1u;
        if (d && !dtr) open_evt = true;
        dtr = d;
        break;
    }
    default: break;
    }
    return USBD_OK;
}

static int8_t itf_receive(uint8_t *buf, uint32_t *len)
{
    for (uint32_t i = 0; i < *len; i++) {
        uint16_t n = (uint16_t)((rx_h + 1u) % RXN);
        if (n == rx_t) break;
        rxr[rx_h] = buf[i];
        rx_h = n;
    }
    USBD_CDC_SetRxBuffer(&hUsb, rx_pkt);
    USBD_CDC_ReceivePacket(&hUsb);
    return USBD_OK;
}

static int8_t itf_txcplt(uint8_t *buf, uint32_t *len, uint8_t ep) { (void)buf; (void)len; (void)ep; return USBD_OK; }

static USBD_CDC_ItfTypeDef fops = { itf_init, itf_deinit, itf_control, itf_receive, itf_txcplt };

void usb_cdc_init(void)
{
    USBD_Init(&hUsb, &FS_Desc, DEVICE_FS);
    USBD_RegisterClass(&hUsb, &USBD_CDC);
    USBD_CDC_RegisterInterface(&hUsb, &fops);
    USBD_Start(&hUsb);
}

bool usb_cdc_configured(void) { return hUsb.dev_state == USBD_STATE_CONFIGURED; }
bool usb_cdc_dtr(void) { return usb_cdc_configured() && dtr; }
bool usb_cdc_take_open_event(void) { bool e = open_evt; open_evt = false; return e && usb_cdc_configured(); }

void usb_cdc_write(const void *p, unsigned n)
{
    if (!usb_cdc_configured()) return;
    const uint8_t *s = p;
    while (n--) {
        uint16_t h = (uint16_t)((tx_h + 1u) % TXN);
        if (h == tx_t) return;                      /* full: drop, never block */
        txr[tx_h] = *s++;
        tx_h = h;
    }
}

int usb_cdc_getc(void)
{
    if (rx_t == rx_h) return -1;
    int c = rxr[rx_t];
    rx_t = (uint16_t)((rx_t + 1u) % RXN);
    return c;
}

void usb_cdc_poll(void)
{
    if (!usb_cdc_configured()) { tx_t = tx_h; return; }
    USBD_CDC_HandleTypeDef *c = (USBD_CDC_HandleTypeDef *)hUsb.pClassData;
    if (!c || c->TxState != 0 || tx_t == tx_h) return;
    unsigned n = 0;
    while (tx_t != tx_h && n < sizeof tx_pkt - 1) {     /* < 64: no ZLP needed */
        tx_pkt[n++] = txr[tx_t];
        tx_t = (uint16_t)((tx_t + 1u) % TXN);
    }
    USBD_CDC_SetTxBuffer(&hUsb, tx_pkt, (uint32_t)n);
    USBD_CDC_TransmitPacket(&hUsb);
}
