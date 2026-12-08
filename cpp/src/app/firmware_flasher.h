// Nạp firmware qua SWD ngay trên Pi (bo tay điều khiển v2.1, rc_cm5_v21.kicad_sch).
//
// Pi bit-bang SWD bằng openocd (driver linuxgpiod, chạy được trên CM5 / RP1):
//   E77 (STM32WLE5, mLRS)   SWCLK GPIO26 · SWDIO GPIO6  · NRST GPIO13   (R22/R23/R24)
//   STM32 (MCU tay cầm)     SWCLK GPIO24 · SWDIO GPIO25 · không có NRST (R20/R21)
// File firmware lấy từ hai thư mục trên Pi: ~/firmware/e77 và ~/firmware/stm32
// (.hex / .elf / .bin; .bin ghi từ 0x08000000). Tự tạo thư mục nếu chưa có.
//
// Mỗi lần nạp: sinh file cấu hình openocd tạm, chạy
//   openocd -f <cfg> -c "program <file> verify reset exit"
// và đọc log để báo giai đoạn (kết nối → ghi → kiểm tra → reset). Chỉ chạy khi
// người dùng bấm; QML hỏi xác nhận và khoá khi drone đang ARM.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class QProcess;
class QTemporaryFile;

namespace gcs::app {

class FirmwareFlasher : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported CONSTANT)          // Linux + có openocd
    Q_PROPERTY(QString unsupportedReason READ unsupportedReason CONSTANT)
    Q_PROPERTY(QString e77Dir READ e77Dir CONSTANT)
    Q_PROPERTY(QString stm32Dir READ stm32Dir CONSTANT)
    Q_PROPERTY(QVariantList e77Files READ e77Files NOTIFY filesChanged)     // [{name, path, size, time}]
    Q_PROPERTY(QVariantList stm32Files READ stm32Files NOTIFY filesChanged)
    // dòng chip STM32 cho openocd: "f7" (STM32F722, bo v2.1) | "f4" (F401 Black Pill)
    Q_PROPERTY(QString stm32Family READ stm32Family WRITE setStm32Family NOTIFY stm32FamilyChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString target READ target NOTIFY stateChanged)  // "e77" | "stm32" đang / vừa nạp
    Q_PROPERTY(QString phase READ phase NOTIFY stateChanged)    // mô tả giai đoạn hiện tại
    Q_PROPERTY(int progress READ progress NOTIFY stateChanged)  // 0..100 (ước theo giai đoạn)
    // "" chưa chạy · "ok" · "fail" · "cancel"
    Q_PROPERTY(QString result READ result NOTIFY stateChanged)
    Q_PROPERTY(QString log READ log NOTIFY logChanged)

public:
    explicit FirmwareFlasher(QObject *parent = nullptr);
    ~FirmwareFlasher() override;

    bool supported() const { return m_reason.isEmpty(); }
    QString unsupportedReason() const { return m_reason; }
    QString e77Dir() const { return m_e77Dir; }
    QString stm32Dir() const { return m_stm32Dir; }
    QVariantList e77Files() const { return m_e77Files; }
    QVariantList stm32Files() const { return m_stm32Files; }
    QString stm32Family() const { return m_family; }
    void setStm32Family(const QString &f);
    bool busy() const;
    QString target() const { return m_target; }
    QString phase() const { return m_phase; }
    int progress() const { return m_progress; }
    QString result() const { return m_result; }
    QString log() const { return m_log; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void flash(const QString &target, const QString &path);
    Q_INVOKABLE void cancel();

signals:
    void filesChanged();
    void stm32FamilyChanged();
    void stateChanged();
    void logChanged();

private:
    QString buildConfig(const QString &target) const;
    void appendLog(const QString &text);
    void onOutput();
    void onFinished(int exitCode);
    void setPiKeep(bool on); // GPIO22 giữ nguồn Pi + STM32 trong lúc nạp
    void setPhase(const QString &phase, int progress);
    void loadSettings();
    void saveSettings() const;
    static QVariantList listDir(const QString &dir);

    QString m_reason;
    QString m_openocd;
    int m_gpioChip = 0;
    QString m_e77Dir, m_stm32Dir;
    QVariantList m_e77Files, m_stm32Files;
    QString m_family = QStringLiteral("f4"); // tay cầm đang dùng: bo v1.5 Black Pill F401

    QProcess *m_proc = nullptr;
    QTemporaryFile *m_cfg = nullptr;
    QString m_target, m_phase, m_result, m_log;
    QString m_partial; // dòng log chưa trọn
    int m_progress = 0;
    bool m_cancelled = false;
    bool m_sawVerified = false;
};

} // namespace gcs::app
