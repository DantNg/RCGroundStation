#include "app/flight_recorder.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace gcs::app {

namespace {
constexpr int kSampleMs = 200;       // 5 Hz
constexpr int kDisarmStopMs = 3000;  // ghi thêm 3 s sau DISARM
constexpr double kPi = 3.14159265358979323846;

// cột số (theo thứ tự trong CSV); "mode" là cột chữ cuối cùng
const char *const kNumCols[] = {
    "lat", "lon", "altRel", "altMsl", "groundspeed", "airspeed", "heading", "roll", "pitch",
    "battVolt", "battCurrent", "battPct", "armed", "satellites", "linkPct", "rssi", "remRssi", "snr",
};
constexpr int kNumColCount = int(sizeof kNumCols / sizeof kNumCols[0]);

double haversine(double la1, double lo1, double la2, double lo2)
{
    const double r = 6371000.0, d2r = kPi / 180.0;
    const double dla = (la2 - la1) * d2r, dlo = (lo2 - lo1) * d2r;
    const double a = std::sin(dla / 2) * std::sin(dla / 2)
                     + std::cos(la1 * d2r) * std::cos(la2 * d2r) * std::sin(dlo / 2) * std::sin(dlo / 2);
    return 2 * r * std::asin(std::sqrt(std::min(1.0, a)));
}

QJsonObject readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
} // namespace

FlightRecorder::FlightRecorder(QObject *telemetry, QObject *parent)
    : QObject(parent), m_tel(telemetry)
{
    m_root = QDir::homePath() + QStringLiteral("/.lite_gcs/flights");
    QDir().mkpath(m_root);
    m_auto = QSettings().value(QStringLiteral("flightlog/auto"), true).toBool();

    m_timer = new QTimer(this);
    m_timer->setInterval(kSampleMs);
    connect(m_timer, &QTimer::timeout, this, &FlightRecorder::sample);

    m_disarmStop = new QTimer(this);
    m_disarmStop->setSingleShot(true);
    m_disarmStop->setInterval(kDisarmStopMs);
    connect(m_disarmStop, &QTimer::timeout, this, [this] {
        if (m_reason == QLatin1String("arm"))
            stop();
    });

    if (m_tel)
        connect(m_tel, SIGNAL(armedChanged()), this, SLOT(onArmedChanged()));
    refresh();
}

FlightRecorder::~FlightRecorder()
{
    if (recording()) {
        m_timer->stop();
        m_file.close();
        writeMeta(true);
    }
}

QStringList FlightRecorder::columns() const
{
    QStringList c{QStringLiteral("t")};
    for (const char *n : kNumCols)
        c << QString::fromLatin1(n);
    c << QStringLiteral("mode");
    return c;
}

void FlightRecorder::setAutoRecord(bool on)
{
    if (on == m_auto)
        return;
    m_auto = on;
    QSettings().setValue(QStringLiteral("flightlog/auto"), on);
    emit autoRecordChanged();
}

double FlightRecorder::num(const char *prop) const
{
    if (!m_tel)
        return 0;
    const QVariant v = m_tel->property(prop);
    return v.typeId() == QMetaType::Bool ? (v.toBool() ? 1.0 : 0.0) : v.toDouble();
}

void FlightRecorder::onArmedChanged()
{
    const bool armed = m_tel && m_tel->property("armed").toBool();
    if (armed) {
        m_disarmStop->stop();
        if (m_auto && !recording())
            start(QStringLiteral("arm"));
    } else if (recording() && m_reason == QLatin1String("arm")) {
        m_disarmStop->start();
    }
}

void FlightRecorder::start(const QString &reason)
{
    if (recording())
        return;
    m_startUtc = QDateTime::currentDateTime();
    m_id = m_startUtc.toString(QStringLiteral("yyyyMMdd_HHmmss"));
    m_dir = m_root + QLatin1Char('/') + m_id;
    QDir().mkpath(m_dir);
    m_file.setFileName(m_dir + QStringLiteral("/telemetry.csv"));
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning("flight log: cannot open %s", qPrintable(m_file.fileName()));
        return;
    }
    m_file.write(columns().join(QLatin1Char(',')).toUtf8() + '\n');
    m_reason = reason;
    m_rows = 0;
    m_maxAlt = m_maxSpeed = m_distance = 0;
    m_haveLast = false;
    m_videoFile.clear();
    m_videoStartMs = m_videoEndMs = -1;
    m_clock.start();
    writeMeta(false);
    m_timer->start();
    sample();
    emit recordingChanged();
}

void FlightRecorder::stop()
{
    if (!recording())
        return;
    m_disarmStop->stop();
    m_timer->stop();
    sample();
    m_file.close();
    if (m_videoActive)            // QML sẽ dừng ghi video khi videoPath rỗng
        m_videoEndMs = m_clock.elapsed();
    writeMeta(true);
    emit recordingChanged();
    refresh();
}

void FlightRecorder::videoStarted(const QString &actualFile)
{
    if (!recording())
        return;
    QString f = actualFile;
    if (f.startsWith(QLatin1String("file:")))
        f = QUrl(f).toLocalFile();
    m_videoFile = QFileInfo(f).fileName().isEmpty() ? QStringLiteral("video.mp4") : QFileInfo(f).fileName();
    m_videoStartMs = m_clock.elapsed();
    m_videoActive = true;
    writeMeta(false);
    emit videoChanged();
}

void FlightRecorder::videoStopped()
{
    if (!m_videoActive)
        return;
    m_videoActive = false;
    if (recording())
        m_videoEndMs = m_clock.elapsed();
    emit videoChanged();
    // meta đã ghi khi stop(); cập nhật lại nếu video dừng giữa chừng
    if (recording())
        writeMeta(false);
    else
        refresh();
}

void FlightRecorder::sample()
{
    if (!recording())
        return;
    const qint64 t = m_clock.elapsed();
    QString line = QString::number(t);
    for (int i = 0; i < kNumColCount; ++i) {
        const double v = num(kNumCols[i]);
        line += QLatin1Char(',');
        line += (i < 2) ? QString::number(v, 'f', 7) : QString::number(v, 'g', 6);
    }
    QString mode = m_tel ? m_tel->property("modeLabel").toString() : QString();
    mode.remove(QLatin1Char(','));
    line += QLatin1Char(',') + mode + QLatin1Char('\n');
    m_file.write(line.toUtf8());
    if (++m_rows % 5 == 0)
        m_file.flush();   // mất điện cũng chỉ mất ≤ 1 s cuối

    // thống kê cho danh sách
    if (m_tel && m_tel->property("posValid").toBool()) {
        const double la = num("lat"), lo = num("lon");
        if (m_haveLast) {
            const double d = haversine(m_lastLat, m_lastLon, la, lo);
            if (d < 200)   // bỏ các bước nhảy GPS vô lý
                m_distance += d;
        }
        m_lastLat = la;
        m_lastLon = lo;
        m_haveLast = true;
    }
    m_maxAlt = std::max(m_maxAlt, num("altRel"));
    m_maxSpeed = std::max(m_maxSpeed, num("groundspeed"));
    emit tick();
}

void FlightRecorder::writeMeta(bool final)
{
    QJsonObject o;
    o[QStringLiteral("id")] = m_id;
    o[QStringLiteral("start")] = m_startUtc.toString(Qt::ISODate);
    o[QStringLiteral("durationMs")] = double(m_clock.isValid() ? m_clock.elapsed() : 0);
    o[QStringLiteral("reason")] = m_reason;
    o[QStringLiteral("rows")] = m_rows;
    o[QStringLiteral("maxAlt")] = m_maxAlt;
    o[QStringLiteral("maxSpeed")] = m_maxSpeed;
    o[QStringLiteral("distance")] = m_distance;
    o[QStringLiteral("video")] = m_videoFile;
    o[QStringLiteral("videoStartMs")] = double(m_videoStartMs);
    o[QStringLiteral("videoEndMs")] = double(m_videoEndMs);
    o[QStringLiteral("complete")] = final;
    QSaveFile f(m_dir + QStringLiteral("/meta.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(o).toJson());
        f.commit();
    }
}

QString FlightRecorder::elapsed() const
{
    if (!recording())
        return QString();
    const qint64 s = m_clock.elapsed() / 1000;
    return QStringLiteral("%1:%2").arg(s / 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
}

void FlightRecorder::refresh()
{
    m_flights.clear();
    QDir root(m_root);
    const QStringList dirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (const QString &d : dirs) {
        if (recording() && d == m_id)
            continue;   // chuyến đang ghi không hiện để mở
        const QString path = root.filePath(d);
        if (!QFile::exists(path + QStringLiteral("/telemetry.csv")))
            continue;
        QJsonObject m = readJson(path + QStringLiteral("/meta.json"));
        QVariantMap e = m.toVariantMap();
        e[QStringLiteral("id")] = d;
        const QString vf = m.value(QStringLiteral("video")).toString();
        e[QStringLiteral("hasVideo")] = !vf.isEmpty() && QFile::exists(path + QLatin1Char('/') + vf);
        qint64 bytes = 0;
        for (const QFileInfo &fi : QDir(path).entryInfoList(QDir::Files))
            bytes += fi.size();
        e[QStringLiteral("sizeMB")] = double(bytes) / (1024.0 * 1024.0);
        if (!e.contains(QStringLiteral("start")))
            e[QStringLiteral("start")] = QDateTime::fromString(d, QStringLiteral("yyyyMMdd_HHmmss")).toString(Qt::ISODate);
        m_flights.append(e);
    }
    emit flightsChanged();
}

QVariantMap FlightRecorder::load(const QString &id) const
{
    QVariantMap out;
    if (id.contains(QLatin1Char('/')) || id.contains(QLatin1Char('\\')) || id.startsWith(QLatin1Char('.')))
        return out;
    const QString path = m_root + QLatin1Char('/') + id;
    const QJsonObject meta = readJson(path + QStringLiteral("/meta.json"));
    out[QStringLiteral("meta")] = meta.toVariantMap();

    QFile f(path + QStringLiteral("/telemetry.csv"));
    QVariantList rows;
    QStringList modes;
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&f);
        const QStringList header = in.readLine().split(QLatin1Char(','));
        const int nNum = int(header.size()) - 1;   // t + cột số; cột cuối là mode
        while (!in.atEnd()) {
            const QStringList p = in.readLine().split(QLatin1Char(','));
            if (p.size() < header.size())
                continue;   // dòng cuối dở dang (mất điện)
            QVariantList r;
            r.reserve(nNum);
            for (int i = 0; i < nNum; ++i)
                r << p[i].toDouble();
            rows << QVariant(r);
            modes << p.last();
        }
    }
    out[QStringLiteral("rows")] = rows;
    out[QStringLiteral("modes")] = modes;

    const QString vf = meta.value(QStringLiteral("video")).toString();
    if (!vf.isEmpty() && QFile::exists(path + QLatin1Char('/') + vf))
        out[QStringLiteral("video")] = QUrl::fromLocalFile(path + QLatin1Char('/') + vf).toString();
    out[QStringLiteral("videoStartMs")] = meta.value(QStringLiteral("videoStartMs")).toDouble(-1);
    return out;
}

bool FlightRecorder::remove(const QString &id)
{
    if (id.isEmpty() || id.contains(QLatin1Char('/')) || id.contains(QLatin1Char('\\')) || id.startsWith(QLatin1Char('.')))
        return false;
    if (recording() && id == m_id)
        return false;
    const bool ok = QDir(m_root + QLatin1Char('/') + id).removeRecursively();
    refresh();
    return ok;
}

} // namespace gcs::app
