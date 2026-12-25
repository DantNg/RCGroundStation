#include "app/system_monitor.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>
#include <QThread>
#include <QTimer>

namespace gcs::app {

namespace {
constexpr int kHistory = 120;

QByteArray readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

void push(QVariantList &l, double v)
{
    l.append(v);
    while (l.size() > kHistory)
        l.removeFirst();
}
} // namespace

SystemMonitor::SystemMonitor(QObject *parent) : QObject(parent)
{
    m_cores = QThread::idealThreadCount();
    m_model = QString::fromUtf8(readFile(QStringLiteral("/proc/device-tree/model"))).remove(QChar(0)).trimmed();

    m_vcgencmd = QStandardPaths::findExecutable(QStringLiteral("vcgencmd"));
    if (m_vcgencmd.isEmpty())
        m_vcgencmd = QStandardPaths::findExecutable(QStringLiteral("vcgencmd"), {QStringLiteral("/usr/bin"), QStringLiteral("/opt/vc/bin")});

    // quạt (Pi 5 / CM5 dùng driver pwm-fan → hwmon/fan1_input)
    const QDir hw(QStringLiteral("/sys/class/hwmon"));
    for (const QString &d : hw.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString p = hw.filePath(d) + QStringLiteral("/fan1_input");
        if (QFile::exists(p)) { m_fanPath = p; break; }
    }

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &SystemMonitor::sample);
    m_timer->start();
    sample();
}

void SystemMonitor::sample()
{
    // CPU %: chênh lệch dòng "cpu" của /proc/stat giữa hai lần đọc
    const QByteArray stat = readFile(QStringLiteral("/proc/stat"));
    if (!stat.isEmpty()) {
        const QList<QByteArray> f = stat.left(stat.indexOf('\n')).simplified().split(' ');
        if (f.size() >= 5) {
            quint64 total = 0;
            for (int i = 1; i < f.size(); ++i)
                total += f[i].toULongLong();
            const quint64 idle = f[4].toULongLong() + (f.size() > 5 ? f[5].toULongLong() : 0);
            if (m_prevTotal && total > m_prevTotal)
                m_cpu = 100.0 * (1.0 - double(idle - m_prevIdle) / double(total - m_prevTotal));
            m_prevIdle = idle;
            m_prevTotal = total;
        }
    }

    const QByteArray t = readFile(QStringLiteral("/sys/class/thermal/thermal_zone0/temp"));
    if (!t.isEmpty()) {
        m_temp = t.trimmed().toDouble() / 1000.0;
        if (m_temp > m_maxTemp)
            m_maxTemp = m_temp;
    }

    const QByteArray fq = readFile(QStringLiteral("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"));
    if (!fq.isEmpty())
        m_mhz = int(fq.trimmed().toLongLong() / 1000);

    const QByteArray ld = readFile(QStringLiteral("/proc/loadavg"));
    if (!ld.isEmpty())
        m_load = ld.split(' ').value(0).toDouble();

    const QByteArray mem = readFile(QStringLiteral("/proc/meminfo"));
    if (!mem.isEmpty()) {
        qint64 total = -1, avail = -1;
        for (const QByteArray &line : mem.split('\n')) {
            const QList<QByteArray> p = line.simplified().split(' ');
            if (p.size() < 2) continue;
            if (p[0] == "MemTotal:") total = p[1].toLongLong();
            else if (p[0] == "MemAvailable:") avail = p[1].toLongLong();
        }
        if (total > 0 && avail >= 0) {
            m_memTotal = int(total / 1024);
            m_memUsed = int((total - avail) / 1024);
        }
    }

    if (!m_fanPath.isEmpty())
        m_fan = readFile(m_fanPath).trimmed().toInt();

    const QByteArray up = readFile(QStringLiteral("/proc/uptime"));
    if (!up.isEmpty()) {
        const qint64 s = qint64(up.split(' ').value(0).toDouble());
        m_uptime = QStringLiteral("%1:%2:%3").arg(s / 3600).arg((s / 60) % 60, 2, 10, QChar('0'))
                       .arg(s % 60, 2, 10, QChar('0'));
    }

    if (m_temp >= 0) push(m_tempHist, m_temp);
    if (m_cpu >= 0) push(m_cpuHist, m_cpu);

    if (m_tick++ % 5 == 0)
        runVcgencmd();
    emit changed();
}

// get_throttled + điện áp vào 5 V (pmic_read_adc chỉ có trên Pi 5 / CM5)
void SystemMonitor::runVcgencmd()
{
    if (m_vcgencmd.isEmpty())
        return;
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p] {
        const QString out = QString::fromUtf8(p->readAllStandardOutput());
        p->deleteLater();
        const auto th = QRegularExpression(QStringLiteral("throttled=0x([0-9a-fA-F]+)")).match(out);
        if (th.hasMatch())
            m_throttled = th.captured(1).toInt(nullptr, 16);
        const auto v = QRegularExpression(QStringLiteral("EXT5V_V volt\\(\\d+\\)=([0-9.]+)V")).match(out);
        if (v.hasMatch())
            m_volt = v.captured(1).toDouble();
        emit changed();
    });
    connect(p, &QProcess::errorOccurred, p, &QObject::deleteLater);
    // một lần gọi shell cho cả hai lệnh
    p->start(QStringLiteral("/bin/sh"),
             {QStringLiteral("-c"),
              QStringLiteral("'%1' get_throttled; '%1' pmic_read_adc EXT5V_V 2>/dev/null").arg(m_vcgencmd)});
}

QString SystemMonitor::throttleText() const
{
    if (m_throttled < 0)
        return QString();
    if (m_throttled == 0)
        return QStringLiteral("BÌNH THƯỜNG");
    QStringList now, past;
    if (m_throttled & 0x1) now << QStringLiteral("THIẾU ÁP");
    if (m_throttled & 0x2) now << QStringLiteral("GIẢM XUNG");
    if (m_throttled & 0x4) now << QStringLiteral("ĐANG HẠ XUNG");
    if (m_throttled & 0x8) now << QStringLiteral("GIỚI HẠN NHIỆT");
    if (m_throttled & 0x10000) past << QStringLiteral("thiếu áp");
    if (m_throttled & 0x40000) past << QStringLiteral("hạ xung");
    if (m_throttled & 0x80000) past << QStringLiteral("giới hạn nhiệt");
    QString s = now.join(QStringLiteral(" · "));
    if (!past.isEmpty())
        s += (s.isEmpty() ? QString() : QStringLiteral("  ")) + QStringLiteral("(đã từng: ") + past.join(QStringLiteral(", ")) + QLatin1Char(')');
    return s;
}

} // namespace gcs::app
