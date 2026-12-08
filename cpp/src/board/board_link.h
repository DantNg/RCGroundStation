// Liên kết tới MCU bo mạch tay điều khiển v2.x (STM32, firmware stm32_rc) qua
// USART1 ↔ UART0 của Pi (/dev/ttyAMA0, 115200 8N1) — chỉ để đọc PIN tay cầm.
//
// Giao thức nhị phân (firmware/stm32_rc/inc/uart_pi.h):
//   0xA5 0x5A type len payload[len] crc8      crc8 = CRC-8/DVB-S2 (poly 0xD5) trên type, len, payload
//   0x01 RC      u16 ch[8], u16 raw[6], u8 sw, u8 seq                              30 B
//   0x02 STATUS  u16 pack_mv, cell1_mv, cell2_mv, vdda_mv, u8 bat_state,
//                u8 pwr_state, u8 flags, u8 reset_cause, u32 uptime_ms, u16 fw     20 B (5 Hz)
// Little endian. Lớp này chỉ dùng STATUS; RC (0x01) đếm để biết link còn sống.
//
// Bo cũ (STM32F722 + RC_STATE 0xAA ở ttyAMA2) dùng ttyAMA0 cho radio MAVLink, nên
// cổng này nhường cho MAVLink: ``setBlockedPort()`` đóng nó khi link MAVLink
// serial dùng cùng cổng, và chỉ mở lại khi MAVLink chuyển đi cổng khác.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

class QSerialPort;
class QTimer;

namespace gcs::board {

class BoardLink : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString portName READ portName CONSTANT)
    Q_PROPERTY(bool portOpen READ portOpen NOTIFY linkChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY linkChanged)      // có STATUS trong 2 s qua
    Q_PROPERTY(bool blocked READ blocked NOTIFY linkChanged)          // cổng đang nhường cho MAVLink
    Q_PROPERTY(int packMv READ packMv NOTIFY statusChanged)
    Q_PROPERTY(int cell1Mv READ cell1Mv NOTIFY statusChanged)
    Q_PROPERTY(int cell2Mv READ cell2Mv NOTIFY statusChanged)
    Q_PROPERTY(int batteryPct READ batteryPct NOTIFY statusChanged)   // -1 = chưa biết
    // 0 NONE (chạy USB, không pin) · 1 OK · 2 LOW · 3 CRIT — theo firmware
    Q_PROPERTY(int batteryState READ batteryState NOTIFY statusChanged)
    Q_PROPERTY(QString fwVersion READ fwVersion NOTIFY statusChanged)

public:
    explicit BoardLink(const QString &portName, QObject *parent = nullptr);

    QString portName() const { return m_portName; }
    bool portOpen() const;
    bool connected() const { return m_connected; }
    bool blocked() const { return m_blocked; }
    int packMv() const { return m_packMv; }
    int cell1Mv() const { return m_cell1Mv; }
    int cell2Mv() const { return m_cell2Mv; }
    int batteryPct() const { return m_pct; }
    int batteryState() const { return m_batState; }
    QString fwVersion() const { return m_fw; }

    // Cổng MAVLink serial đang/ sẽ dùng ("" = MAVLink không dùng serial).
    void setBlockedPort(const QString &port);

    // % pin Li-ion theo điện áp một cell (mV), đường cong xả lúc nghỉ.
    static int cellPercent(int mv);

signals:
    void linkChanged();
    void statusChanged();

private:
    void tryOpen();
    void close();
    void onReadyRead();
    void parse(quint8 b);
    void handleFrame(quint8 type, const QByteArray &p);
    void checkAlive();

    QString m_portName;
    QSerialPort *m_port = nullptr;
    QTimer *m_retry = nullptr;
    QTimer *m_alive = nullptr;
    bool m_blocked = false;
    bool m_connected = false;
    qint64 m_lastStatusMs = 0;

    // bộ phân tích khung
    int m_st = 0;
    quint8 m_type = 0, m_len = 0;
    QByteArray m_buf;

    int m_packMv = 0, m_cell1Mv = 0, m_cell2Mv = 0;
    double m_cellFilt = 0; // mV cell thấp nhất, lọc mũ để % không nhảy
    int m_pct = -1;
    int m_batState = -1;
    QString m_fw;
};

} // namespace gcs::board
