#include "app/firmware_flasher.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QThread>
#include <QTimer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QVariantMap>

namespace gcs::app {

namespace {
// chân SWD theo schematic rc_cm5_v21 (số GPIO BCM của Pi)
struct SwdPins {
    int swclk, swdio, srst; // srst < 0 = không nối
};
constexpr SwdPins kE77Pins{26, 6, 13};
constexpr SwdPins kStm32Pins{24, 25, -1};

constexpr int kMaxLog = 12000;

QString settingsPath()
{
    return QDir::homePath() + QStringLiteral("/.lite_gcs/flash.json");
}

// Số gpiochip của khối GPIO chính (Pi 5 / CM5: RP1 "pinctrl-rp1"; Pi cũ: bcm2835/2711).
int detectGpioChip()
{
#ifdef Q_OS_LINUX
    const QDir cls(QStringLiteral("/sys/class/gpio"));
    for (const QString &e : cls.entryList({QStringLiteral("gpiochip*")}, QDir::Dirs | QDir::System)) {
        QFile lf(cls.filePath(e + QStringLiteral("/label")));
        if (!lf.open(QIODevice::ReadOnly))
            continue;
        const QString label = QString::fromUtf8(lf.readAll()).trimmed();
        if (label != QLatin1String("pinctrl-rp1") && !label.startsWith(QLatin1String("pinctrl-bcm")))
            continue;
        // thư mục thiết bị chứa mục "gpiochipN" = số của /dev/gpiochipN
        const QDir dev(cls.filePath(e + QStringLiteral("/device")));
        for (const QString &d : dev.entryList({QStringLiteral("gpiochip*")}, QDir::Dirs | QDir::System)) {
            bool ok = false;
            const int n = d.mid(8).toInt(&ok);
            if (ok)
                return n;
        }
    }
    // dự phòng: gpiodetect (libgpiod) — "gpiochip0 [pinctrl-rp1] (54 lines)"
    const QString tool = QStandardPaths::findExecutable(QStringLiteral("gpiodetect"));
    if (!tool.isEmpty()) {
        QProcess p;
        p.start(tool, {});
        if (p.waitForFinished(2000)) {
            static const QRegularExpression re(QStringLiteral("gpiochip(\\d+)\\s+\\[(pinctrl-rp1|pinctrl-bcm\\w+)\\]"));
            const auto m = re.match(QString::fromUtf8(p.readAllStandardOutput()));
            if (m.hasMatch())
                return m.captured(1).toInt();
        }
    }
#endif
    return 0;
}
} // namespace

FirmwareFlasher::FirmwareFlasher(QObject *parent) : QObject(parent)
{
    m_e77Dir = QDir::homePath() + QStringLiteral("/firmware/e77");
    m_stm32Dir = QDir::homePath() + QStringLiteral("/firmware/stm32");
#ifdef Q_OS_LINUX
    QDir().mkpath(m_e77Dir);
    QDir().mkpath(m_stm32Dir);
    m_openocd = QStandardPaths::findExecutable(QStringLiteral("openocd"));
    if (m_openocd.isEmpty())
        m_reason = QStringLiteral("Chưa cài openocd. Trên Pi chạy: sudo apt install openocd");
    else
        m_gpioChip = detectGpioChip();
#else
    m_reason = QStringLiteral("Nạp qua SWD chỉ chạy trên Raspberry Pi (Linux, openocd + GPIO)");
#endif
    loadSettings();
    refresh();
}

FirmwareFlasher::~FirmwareFlasher()
{
    if (m_proc && m_proc->state() != QProcess::NotRunning) {
        m_proc->kill();
        m_proc->waitForFinished(1000);
    }
}

bool FirmwareFlasher::busy() const
{
    return m_proc && m_proc->state() != QProcess::NotRunning;
}

void FirmwareFlasher::setStm32Family(const QString &f)
{
    const QString v = f == QLatin1String("f4") ? QStringLiteral("f4") : QStringLiteral("f7");
    if (v == m_family)
        return;
    m_family = v;
    saveSettings();
    emit stm32FamilyChanged();
}

QVariantList FirmwareFlasher::listDir(const QString &dir)
{
    QVariantList out;
    const QFileInfoList files = QDir(dir).entryInfoList(
        {QStringLiteral("*.hex"), QStringLiteral("*.elf"), QStringLiteral("*.bin")},
        QDir::Files | QDir::Readable, QDir::Time);
    const QLocale loc;
    for (const QFileInfo &fi : files) {
        QVariantMap m;
        m.insert(QStringLiteral("name"), fi.fileName());
        m.insert(QStringLiteral("path"), fi.absoluteFilePath());
        m.insert(QStringLiteral("size"), loc.formattedDataSize(fi.size(), 1, QLocale::DataSizeTraditionalFormat));
        m.insert(QStringLiteral("time"), fi.lastModified().toString(QStringLiteral("dd/MM/yyyy HH:mm")));
        out.append(m);
    }
    return out;
}

void FirmwareFlasher::refresh()
{
    m_e77Files = listDir(m_e77Dir);
    m_stm32Files = listDir(m_stm32Dir);
    emit filesChanged();
}

QString FirmwareFlasher::buildConfig(const QString &target) const
{
    const bool e77 = target == QLatin1String("e77");
    const SwdPins pins = e77 ? kE77Pins : kStm32Pins;
    const QString chip = QStringLiteral(" -chip %1").arg(m_gpioChip);
    QStringList c;
    c << QStringLiteral("# LiteGCS — nạp %1 qua SWD bit-bang trên GPIO của Pi").arg(e77 ? "E77" : "STM32")
      << QStringLiteral("adapter driver linuxgpiod")
      << QStringLiteral("adapter gpio swclk %1").arg(pins.swclk) + chip
      << QStringLiteral("adapter gpio swdio %1").arg(pins.swdio) + chip;
    if (pins.srst >= 0)
        c << QStringLiteral("adapter gpio srst %1").arg(pins.srst) + chip;
    c << QStringLiteral("transport select swd");
    if (e77) {
        c << QStringLiteral("source [find target/stm32wlx.cfg]")
          // giữ NRST khi kết nối: firmware mLRS có thể tắt SWD / vào low-power
          << QStringLiteral("reset_config srst_only srst_nogate connect_assert_srst");
    } else {
        c << QStringLiteral("source [find target/%1.cfg]")
                 .arg(m_family == QLatin1String("f4") ? "stm32f4x" : "stm32f7x")
          << QStringLiteral("reset_config none separate") // NRST của STM32 không nối tới Pi
          // stm32f7x.cfg đổi "adapter speed" khi reset — driver linuxgpiod không hỗ trợ,
          // lỗi đó làm bước reset sau khi nạp hỏng (chip đứng yên tới khi tắt nguồn)
          << QStringLiteral("$_TARGETNAME configure -event reset-start {}")
          << QStringLiteral("$_TARGETNAME configure -event reset-init {}");
    }
    return c.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

void FirmwareFlasher::flash(const QString &target, const QString &path)
{
    if (!supported() || busy())
        return;
    if (target != QLatin1String("e77") && target != QLatin1String("stm32"))
        return;
    const QFileInfo fi(path);
    if (!fi.isFile()) {
        m_target = target;
        m_result = QStringLiteral("fail");
        setPhase(QStringLiteral("Không tìm thấy file %1").arg(fi.fileName()), 0);
        return;
    }

    delete m_cfg;
    m_cfg = new QTemporaryFile(QDir::tempPath() + QStringLiteral("/litegcs-swd-XXXXXX.cfg"), this);
    if (!m_cfg->open()) {
        m_target = target;
        m_result = QStringLiteral("fail");
        setPhase(QStringLiteral("Không tạo được file cấu hình openocd"), 0);
        return;
    }
    const QString cfg = buildConfig(target);
    m_cfg->write(cfg.toUtf8());
    m_cfg->flush();

    // .bin không có địa chỉ → ghi từ đầu flash; .hex / .elf tự mang địa chỉ
    QString prog = QStringLiteral("program {%1}").arg(fi.absoluteFilePath());
    if (fi.suffix().compare(QLatin1String("bin"), Qt::CaseInsensitive) == 0)
        prog += QStringLiteral(" 0x08000000");
    prog += QStringLiteral(" verify reset exit");

    m_target = target;
    m_result.clear();
    m_cancelled = false;
    m_sawVerified = false;
    m_partial.clear();
    m_log.clear();
    appendLog(QStringLiteral("$ openocd -f %1 -c \"%2\"\n%3")
                  .arg(QFileInfo(m_cfg->fileName()).fileName(), prog, cfg));

    if (!m_proc) {
        m_proc = new QProcess(this);
        m_proc->setProcessChannelMode(QProcess::MergedChannels);
        connect(m_proc, &QProcess::readyRead, this, &FirmwareFlasher::onOutput);
        connect(m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) { onFinished(code); });
        connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                appendLog(QStringLiteral("Không chạy được openocd: %1\n").arg(m_proc->errorString()));
                m_result = QStringLiteral("fail");
                setPhase(QStringLiteral("Không chạy được openocd"), 0);
                setPiKeep(false);
            }
        });
    }
    setPhase(QStringLiteral("Đang kết nối SWD…"), 5);
    setPiKeep(true);
    m_proc->start(m_openocd, {QStringLiteral("-f"), m_cfg->fileName(), QStringLiteral("-c"), prog});
}

void FirmwareFlasher::cancel()
{
    if (!busy())
        return;
    m_cancelled = true;
    m_proc->kill();
}

void FirmwareFlasher::onOutput()
{
    const QString chunk = m_partial + QString::fromUtf8(m_proc->readAll());
    const int cut = chunk.lastIndexOf(QLatin1Char('\n'));
    if (cut < 0) {
        m_partial = chunk;
        return;
    }
    m_partial = chunk.mid(cut + 1);
    const QString done = chunk.left(cut + 1);
    appendLog(done);

    for (const QString &line : done.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.contains(QLatin1String("Programming Started")))
            setPhase(QStringLiteral("Đang ghi flash…"), 30);
        else if (line.contains(QLatin1String("Programming Finished")))
            setPhase(QStringLiteral("Ghi xong, chuẩn bị kiểm tra…"), 75);
        else if (line.contains(QLatin1String("Verify Started")))
            setPhase(QStringLiteral("Đang kiểm tra (verify)…"), 80);
        else if (line.contains(QLatin1String("Verified OK"))) {
            m_sawVerified = true;
            setPhase(QStringLiteral("Kiểm tra OK"), 95);
        } else if (line.contains(QLatin1String("Resetting Target")))
            setPhase(QStringLiteral("Đang khởi động lại chip…"), 98);
        else if (m_progress < 20 && (line.contains(QLatin1String("flash size"))
                                     || line.contains(QLatin1String("Cortex-M"))
                                     || line.contains(QLatin1String("device id"))))
            setPhase(QStringLiteral("Đã nhận chip, chuẩn bị ghi…"), 20);
    }
}

void FirmwareFlasher::onFinished(int exitCode)
{
    if (!m_partial.isEmpty()) {
        appendLog(m_partial + QLatin1Char('\n'));
        m_partial.clear();
    }
    if (m_cancelled) {
        m_result = QStringLiteral("cancel");
        setPhase(QStringLiteral("Đã huỷ — chip có thể chưa có firmware hợp lệ, hãy nạp lại"), 0);
    } else if (exitCode == 0 && m_sawVerified) {
        m_result = QStringLiteral("ok");
        setPhase(QStringLiteral("Nạp xong, đã kiểm tra và khởi động lại"), 100);
    } else {
        m_result = QStringLiteral("fail");
        // gợi ý theo lỗi hay gặp
        QString hint = QStringLiteral("Nạp thất bại (mã %1) — xem log").arg(exitCode);
        if (m_log.contains(QLatin1String("Error connecting DP")) || m_log.contains(QLatin1String("init mode failed")))
            hint = QStringLiteral("Không kết nối được SWD — kiểm tra nguồn chip và dây SWCLK/SWDIO");
        else if (m_log.contains(QLatin1String("linuxgpiod")) && m_log.contains(QLatin1String("Error")))
            hint = QStringLiteral("Không mở được GPIO — user cần thuộc nhóm gpio, hoặc GPIO đang bị dùng");
        else if (m_log.contains(QLatin1String("couldn't open")) || m_log.contains(QLatin1String("Can't find")))
            hint = QStringLiteral("openocd thiếu file cấu hình target (cần openocd ≥ 0.12)");
        setPhase(hint, m_progress);
    }
    if (m_cfg) {
        m_cfg->deleteLater();
        m_cfg = nullptr;
    }
    // firmware STM32 vừa khởi động thấy PI_RUNNING và tự bật lại PWR_HOLD + PI_EN
    // → chờ 1 s rồi mới nhả PI_KEEP (như firmware/pi_flash/flash.sh)
    QTimer::singleShot(1000, this, [this] { setPiKeep(false); });
}

void FirmwareFlasher::setPiKeep(bool on)
{
#ifdef Q_OS_LINUX
    // GPIO22 = PI_KEEP: khi ở mức cao, phần cứng giữ cả hai khoá nguồn (5 V của Pi
    // và chốt nguồn của STM32) → halt / reset STM32 lúc nạp không cắt điện Pi.
    const QStringList args = on ? QStringList{QStringLiteral("set"), QStringLiteral("22"), QStringLiteral("op"), QStringLiteral("dh")}
                                : QStringList{QStringLiteral("set"), QStringLiteral("22"), QStringLiteral("ip"), QStringLiteral("pd")};
    QProcess p;
    p.start(QStringLiteral("pinctrl"), args);
    const bool ok = p.waitForFinished(3000) && p.exitCode() == 0;
    appendLog(QStringLiteral("PI_KEEP (GPIO22) %1%2\n").arg(on ? QStringLiteral("giữ nguồn") : QStringLiteral("nhả"),
                                                              ok ? QString() : QStringLiteral(" — LỖI pinctrl")));
    if (on && ok)
        QThread::msleep(100);
#else
    Q_UNUSED(on);
#endif
}

void FirmwareFlasher::setPhase(const QString &phase, int progress)
{
    m_phase = phase;
    m_progress = progress;
    emit stateChanged();
}

void FirmwareFlasher::appendLog(const QString &text)
{
    m_log += text;
    if (m_log.size() > kMaxLog)
        m_log = m_log.right(kMaxLog);
    emit logChanged();
}

void FirmwareFlasher::loadSettings()
{
    QFile f(settingsPath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const QString fam = o.value(QStringLiteral("stm32_family")).toString();
    if (fam == QLatin1String("f4") || fam == QLatin1String("f7"))
        m_family = fam;
}

void FirmwareFlasher::saveSettings() const
{
    QDir().mkpath(QFileInfo(settingsPath()).absolutePath());
    QJsonObject o;
    o[QStringLiteral("stm32_family")] = m_family;
    QFile f(settingsPath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
}

} // namespace gcs::app
