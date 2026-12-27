// Ghi nhật ký bay: telemetry (5 Hz) + video FPV, và mở lại để xem lại.
//
// Mỗi chuyến bay là một thư mục ~/.lite_gcs/flights/<yyyyMMdd_HHmmss>/:
//   telemetry.csv  một dòng / 200 ms, cột theo kColumns (t = ms từ lúc bắt đầu)
//   meta.json      giờ bắt đầu, thời lượng, độ cao / tốc độ lớn nhất, quãng đường,
//                  tên file video + thời điểm video bắt đầu (ms, cùng gốc với t)
//   video.mp4      nếu có thiết bị quay (CameraView ghi bằng QMediaRecorder)
//
// Tự ghi khi ARM (autoRecord, mặc định bật) và dừng 3 s sau DISARM; cũng bấm
// GHI / DỪNG tay được. Phần video do QML làm (CameraView) vì CaptureSession ở đó:
// nó theo dõi `recording` + `videoPath`, rồi báo lại videoStarted()/videoStopped().
#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class QTimer;

namespace gcs::app {

class FlightRecorder : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(bool autoRecord READ autoRecord WRITE setAutoRecord NOTIFY autoRecordChanged)
    Q_PROPERTY(QString videoPath READ videoPath NOTIFY recordingChanged)   // file video cần ghi (rỗng = không ghi)
    Q_PROPERTY(bool videoActive READ videoActive NOTIFY videoChanged)
    Q_PROPERTY(QString elapsed READ elapsed NOTIFY tick)
    Q_PROPERTY(QString directory READ directory CONSTANT)
    Q_PROPERTY(QVariantList flights READ flights NOTIFY flightsChanged)
    Q_PROPERTY(QStringList columns READ columns CONSTANT)

public:
    explicit FlightRecorder(QObject *telemetry, QObject *parent = nullptr);
    ~FlightRecorder() override;

    bool recording() const { return m_file.isOpen(); }
    bool autoRecord() const { return m_auto; }
    void setAutoRecord(bool on);
    QString videoPath() const { return recording() ? m_dir + QStringLiteral("/video.mp4") : QString(); }
    bool videoActive() const { return m_videoActive; }
    QString elapsed() const;
    QString directory() const { return m_root; }
    QVariantList flights() const { return m_flights; }
    QStringList columns() const;

    Q_INVOKABLE void start(const QString &reason = QStringLiteral("manual"));
    Q_INVOKABLE void stop();
    // QML (CameraView) báo trạng thái ghi video
    Q_INVOKABLE void videoStarted(const QString &actualFile);
    Q_INVOKABLE void videoStopped();
    // xem lại: {meta, rows: [[t, lat, lon, …], …], modes: [chuỗi mode từng dòng], video: url}
    Q_INVOKABLE QVariantMap load(const QString &id) const;
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE void refresh();

signals:
    void recordingChanged();
    void autoRecordChanged();
    void videoChanged();
    void flightsChanged();
    void tick();

private slots:
    void onArmedChanged();

private:
    void sample();
    void writeMeta(bool final);
    double num(const char *prop) const;

    QObject *m_tel;
    QString m_root;
    QString m_dir;
    QString m_id;
    QString m_reason;
    QFile m_file;
    QElapsedTimer m_clock;
    QDateTime m_startUtc;
    QTimer *m_timer = nullptr;
    QTimer *m_disarmStop = nullptr;
    bool m_auto = true;
    bool m_videoActive = false;
    QString m_videoFile;
    qint64 m_videoStartMs = -1;
    qint64 m_videoEndMs = -1;
    int m_rows = 0;
    double m_maxAlt = 0, m_maxSpeed = 0, m_distance = 0;
    double m_lastLat = 0, m_lastLon = 0;
    bool m_haveLast = false;
    QVariantList m_flights;
};

} // namespace gcs::app
