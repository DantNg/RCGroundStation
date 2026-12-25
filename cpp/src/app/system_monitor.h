// Theo dõi tài nguyên của chính tay điều khiển (Pi / CM5): CPU %, nhiệt độ, xung
// nhịp, RAM, quạt, điện áp vào 5 V và cờ hạ xung (throttle) của firmware Pi.
//
// Đọc /proc và /sys mỗi giây (rẻ); `vcgencmd` (throttle, điện áp 5 V) chạy nền
// mỗi 5 s. Trên máy không phải Linux / không có file thì giá trị là -1 → QML hiện "—".
// Giữ lịch sử 120 mẫu (2 phút) cho biểu đồ nhỏ.
#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class QTimer;

namespace gcs::app {

class SystemMonitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(double cpuPct READ cpuPct NOTIFY changed)
    Q_PROPERTY(double cpuTemp READ cpuTemp NOTIFY changed)       // °C
    Q_PROPERTY(double maxTemp READ maxTemp NOTIFY changed)       // cao nhất từ khi mở app
    Q_PROPERTY(int cpuMHz READ cpuMHz NOTIFY changed)
    Q_PROPERTY(int cores READ cores CONSTANT)
    Q_PROPERTY(double load1 READ load1 NOTIFY changed)
    Q_PROPERTY(int memUsedMB READ memUsedMB NOTIFY changed)
    Q_PROPERTY(int memTotalMB READ memTotalMB NOTIFY changed)
    Q_PROPERTY(int fanRpm READ fanRpm NOTIFY changed)
    Q_PROPERTY(double inputVolt READ inputVolt NOTIFY changed)   // EXT5V (Pi 5 / CM5)
    Q_PROPERTY(int throttled READ throttled NOTIFY changed)      // bitmask get_throttled, -1 = không rõ
    Q_PROPERTY(QString throttleText READ throttleText NOTIFY changed)
    Q_PROPERTY(QString uptime READ uptime NOTIFY changed)
    Q_PROPERTY(QString model READ model CONSTANT)
    Q_PROPERTY(QVariantList tempHistory READ tempHistory NOTIFY changed)
    Q_PROPERTY(QVariantList cpuHistory READ cpuHistory NOTIFY changed)

public:
    explicit SystemMonitor(QObject *parent = nullptr);

    double cpuPct() const { return m_cpu; }
    double cpuTemp() const { return m_temp; }
    double maxTemp() const { return m_maxTemp; }
    int cpuMHz() const { return m_mhz; }
    int cores() const { return m_cores; }
    double load1() const { return m_load; }
    int memUsedMB() const { return m_memUsed; }
    int memTotalMB() const { return m_memTotal; }
    int fanRpm() const { return m_fan; }
    double inputVolt() const { return m_volt; }
    int throttled() const { return m_throttled; }
    QString throttleText() const;
    QString uptime() const { return m_uptime; }
    QString model() const { return m_model; }
    QVariantList tempHistory() const { return m_tempHist; }
    QVariantList cpuHistory() const { return m_cpuHist; }

signals:
    void changed();

private:
    void sample();
    void runVcgencmd();

    QTimer *m_timer = nullptr;
    QString m_vcgencmd;
    QString m_fanPath;
    int m_tick = 0;
    quint64 m_prevIdle = 0, m_prevTotal = 0;

    double m_cpu = -1, m_temp = -1, m_maxTemp = -1, m_load = -1, m_volt = -1;
    int m_mhz = -1, m_cores = 0, m_memUsed = -1, m_memTotal = -1, m_fan = -1, m_throttled = -1;
    QString m_uptime, m_model;
    QVariantList m_tempHist, m_cpuHist;
};

} // namespace gcs::app
