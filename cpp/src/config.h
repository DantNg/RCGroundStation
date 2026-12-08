// Cài đặt kết nối do người dùng chọn, lưu vào một file JSON nhỏ.
//
// Bản desktop tương ứng với ``AppConfig`` (NVS) của firmware. Cố tình giữ nhỏ:
// nó nhớ đường truyền vừa dùng để lần sau kết nối chỉ một cú nhấp.
#pragma once

#include <QString>
#include <QtGlobal>

namespace gcs {

struct AppConfig {
    QString connectionType = QStringLiteral("serial"); // "serial" | "udp" | "tcp"
#ifdef Q_OS_LINUX
    QString serialPort = QStringLiteral("ttyAMA0"); // uart0 của Pi → radio telemetry MAVLink
#else
    QString serialPort;
#endif
    int baud = 115200;
    int udpPort = 14550;
    QString tcpHost = QStringLiteral("127.0.0.1");
    int tcpPort = 5760;

    // Cổng UART tới tay điều khiển RC (STM32, luồng RC_STATE). Trên Pi là
    // /dev/ttyAMA2; để trống để tắt. Biến môi trường LITEGCS_RC_PORT ghi đè.
#ifdef Q_OS_LINUX
    QString rcPort = QStringLiteral("/dev/ttyAMA2");
#else
    QString rcPort;
#endif

    // Cổng UART tới MCU bo mạch v2.x (STM32, khung A5 5A — đọc pin tay cầm).
    // Trên bo v2.1 là /dev/ttyAMA0 (MAVLink đi E77 LPUART ở ttyAMA3). Bo cũ dùng
    // ttyAMA0 cho radio MAVLink: khi MAVLink serial mở cùng cổng thì đầu đọc pin
    // tự nhường. Để trống để tắt. Biến môi trường LITEGCS_BOARD_PORT ghi đè.
#ifdef Q_OS_LINUX
    QString boardPort = QStringLiteral("/dev/ttyAMA0");
#else
    QString boardPort;
#endif

    // Vai trò của bản dựng này trong hệ phân cấp: "admin" | "controller" |
    // "viewer". Quyết định quyền điều khiển (xem domain/roles.h).
    QString role = QStringLiteral("admin");

    // Chuỗi/nhãn kết nối cho transport đã chọn.
    QString connectionString() const;
    QString label() const;

    // ── lưu trữ ──────────────────────────────────────────────────────────────
    static AppConfig load();
    void save() const;
};

} // namespace gcs
