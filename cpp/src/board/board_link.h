// Liên kết tới MCU bo mạch tay điều khiển (STM32, firmware firmware/stm32_rc —
// bo v1.5 Black Pill F401 và v2.x F722): USART1 ↔ UART0 của Pi (/dev/ttyAMA0,
// 115200 8N1). Đọc cần lái / biến trở / công tắc (RC) và pin tay cầm (STATUS),
// gửi lệnh console (hiệu chỉnh, đảo trục, lưu…).
//
// Giao thức nhị phân (firmware/stm32_rc/inc/uart_pi.h):
//   0xA5 0x5A type len payload[len] crc8      crc8 = CRC-8/DVB-S2 (poly 0xD5) trên type, len, payload
//   0x01 RC      u16 ch[8] (µs), u16 raw[6] (ADC), u8 sw, u8 seq               30 B (50 Hz)
//                ch: JL_H JL_V JR_H JR_V AUX1 AUX2 SW1 SW2 · sw bit: 0 SW1, 1 SW2, 2 KEY, 3 nút nguồn
//   0x02 STATUS  u16 pack_mv, cell1_mv, cell2_mv, vdda_mv, u8 bat_state,
//                u8 pwr_state, u8 flags, u8 reset_cause, u32 uptime_ms, u16 fw     20 B (5 Hz)
//   0x03 TEXT    trả lời lệnh console
//   Pi → STM32: 0x10 PING, 0x11 CMD (một dòng lệnh console)
// Little endian.
//
// Nguồn dữ liệu:
//   * bo v1.5: dịch vụ rc-crsf-bridge (firmware/pi_flash/crsf_bridge.py) giữ
//     ttyAMA0 để phát CRSF cho E77 — cổng này KHÔNG được mở lần hai (hai tiến
//     trình đọc chung sẽ chia đôi luồng byte, cần lái tới drone bị hỏng). Bridge
//     chép luồng byte sang UDP 127.0.0.1:14660 và nhận lệnh ở 14661 → app nghe UDP.
//   * không có bridge: mở thẳng cổng serial.
// Chọn tự động: có /etc/systemd/system/rc-crsf-bridge.service ⇒ UDP. Cổng
// "udp" trong cấu hình ép dùng UDP.
//
// Bo cũ (STM32F722 + RC_STATE 0xAA ở ttyAMA2) dùng ttyAMA0 cho radio MAVLink, nên
// ở chế độ serial cổng này nhường cho MAVLink: ``setBlockedPort()`` đóng nó khi
// link MAVLink serial dùng cùng cổng.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class QSerialPort;
class QTimer;
class QUdpSocket;

namespace gcs::board {

class BoardLink : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString portName READ portName CONSTANT)
    Q_PROPERTY(bool viaBridge READ viaBridge CONSTANT)                // đọc qua rc-crsf-bridge (UDP)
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
    Q_PROPERTY(bool calibrated READ calibrated NOTIFY statusChanged)  // flags bit 6

    // ── cần lái / công tắc (khung RC) ─────────────────────────────────────
    Q_PROPERTY(bool rcConnected READ rcConnected NOTIFY linkChanged)  // có RC trong 0.5 s qua
    Q_PROPERTY(int rcFps READ rcFps NOTIFY linkChanged)
    Q_PROPERTY(QVariantList channels READ channels NOTIFY rcChanged)  // 8 × µs
    Q_PROPERTY(QVariantList raw READ raw NOTIFY rcChanged)            // 6 × 0..4095
    Q_PROPERTY(int switches READ switches NOTIFY rcChanged)           // bit 0 SW1, 1 SW2, 2 KEY, 3 nguồn
    Q_PROPERTY(QString console READ console NOTIFY consoleChanged)    // trả lời lệnh (TEXT)
    // Cấu hình firmware (trả lời lệnh "cfg", fw có lệnh map/cfg — bo v1_flip trở lên):
    //   inv db rate crsfinv autooff nopi low crit vs flash (int), map (list 8 × 1..8),
    //   cal (list 6 × [min, center, max]). Rỗng = firmware cũ chưa có lệnh "cfg".
    Q_PROPERTY(QVariantMap config READ config NOTIFY configChanged)
    Q_PROPERTY(bool hasConfig READ hasConfig NOTIFY configChanged)
    // đã đổi cài đặt trên STM32 (RAM) mà chưa "save" vào flash
    Q_PROPERTY(bool dirty READ dirty NOTIFY configChanged)

public:
    explicit BoardLink(const QString &portName, QObject *parent = nullptr);

    QString portName() const { return m_portName; }
    bool viaBridge() const { return m_udpMode; }
    bool portOpen() const;
    bool connected() const { return m_connected; }
    bool blocked() const { return m_blocked; }
    int packMv() const { return m_packMv; }
    int cell1Mv() const { return m_cell1Mv; }
    int cell2Mv() const { return m_cell2Mv; }
    int batteryPct() const { return m_pct; }
    int batteryState() const { return m_batState; }
    QString fwVersion() const { return m_fw; }
    bool calibrated() const { return m_flags & 0x40; }
    bool rcConnected() const { return m_rcConnected; }
    int rcFps() const { return m_rcFps; }
    QVariantList channels() const { return m_channels; }
    QVariantList raw() const { return m_raw; }
    int switches() const { return m_switches; }
    QString console() const { return m_console; }
    QVariantMap config() const { return m_config; }
    bool hasConfig() const { return !m_config.isEmpty(); }
    bool dirty() const { return m_dirty; }

    // Hỏi lại cấu hình (gửi "cfg", không ghi vào console).
    Q_INVOKABLE void refreshConfig();

    // Tắt cả tay điều khiển: báo STM32 "power off" (như giữ nút 6 s → kéo GPIO17 cho Pi tắt
    // máy, chờ Pi dừng hẳn rồi nhả pin), đồng thời tự chạy poweroff trên Pi. Không có STM32
    // thì firmware vẫn nhả pin sau khi thấy Pi đã dừng (PI_RUNNING) 5 s.
    Q_INVOKABLE void powerOffController();

    // Gửi một dòng lệnh console tới STM32 (vd "cal start", "save"); trả lời về `console`.
    Q_INVOKABLE void command(const QString &line);
    Q_INVOKABLE void clearConsole();

    // Cổng MAVLink serial đang/ sẽ dùng ("" = MAVLink không dùng serial).
    void setBlockedPort(const QString &port);

    // % pin Li-ion theo điện áp một cell (mV), đường cong xả lúc nghỉ.
    static int cellPercent(int mv);

signals:
    void linkChanged();
    void statusChanged();
    void rcChanged();
    void consoleChanged();
    void configChanged();

private:
    void tryOpen();
    void close();
    void onReadyRead();
    void onUdp();
    void feed(const QByteArray &data);
    void parse(quint8 b);
    void handleFrame(quint8 type, const QByteArray &p);
    void handleStatus(const QByteArray &p);
    void handleRc(const QByteArray &p);
    void checkAlive();
    void sendFrame(quint8 type, const QByteArray &payload);
    void parseTextLine(const QString &line);

    QString m_portName;
    bool m_udpMode = false;
    QSerialPort *m_port = nullptr;
    QUdpSocket *m_udp = nullptr;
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
    int m_flags = 0;
    QString m_fw;

    bool m_rcConnected = false;
    qint64 m_lastRcMs = 0;
    int m_rcCount = 0;     // khung RC trong cửa sổ đo fps
    qint64 m_fpsT0 = 0;
    int m_rcFps = 0;
    QVariantList m_channels;
    QVariantList m_raw;
    int m_switches = 0;
    QString m_console;
    QString m_textLine;    // dòng TEXT chưa trọn
    QVariantMap m_config;
    int m_quietCfg = 0;
    bool m_dirty = false;    // số dòng cfg/cfgcal sắp tới không ghi vào console
};

} // namespace gcs::board
