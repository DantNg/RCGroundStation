#include "app/map_cache.h"

#include <QDir>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace gcs::app {

namespace {
constexpr int kMaxInflight = 4;
constexpr int kMaxQueue = 40000;      // chặn vùng quá lớn
constexpr int kFailsToPause = 8;      // lỗi mạng liên tiếp → coi như mất mạng
constexpr int kRetryMs = 60000;
const char *kUrl = "https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/%1/%2/%3";

constexpr double kPi = 3.14159265358979323846;
double clampLat(double lat) { return std::clamp(lat, -85.0511, 85.0511); }
} // namespace

MapCache::MapCache(QObject *parent) : QObject(parent)
{
    m_dir = QDir::homePath() + QStringLiteral("/.lite_gcs/tiles");
    QDir().mkpath(m_dir);
    migrateOldCache();

    const QStringList files = QDir(m_dir).entryList({QStringLiteral("osm_100-*")}, QDir::Files);
    m_have = QSet<QString>(files.begin(), files.end());

    QSettings s;
    m_hasLast = s.contains(QStringLiteral("map/lastLat"));
    m_lastLat = s.value(QStringLiteral("map/lastLat"), 0.0).toDouble();
    m_lastLon = s.value(QStringLiteral("map/lastLon"), 0.0).toDouble();

    m_nam = new QNetworkAccessManager(this);
    m_nam->setTransferTimeout(15000);
    m_retry = new QTimer(this);
    m_retry->setSingleShot(true);
    connect(m_retry, &QTimer::timeout, this, [this] {
        m_paused = false;
        m_netFails = 0;
        emit changed();
        pump();
    });
}

// Tile đã xem trước đây nằm ở bộ đệm mặc định (~/.cache/QtLocation/5.8/tiles/osm)
// → chuyển sang thư mục mới để không mất.
void MapCache::migrateOldCache()
{
    const QString old = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                        + QStringLiteral("/QtLocation/5.8/tiles/osm");
    QDir od(old);
    if (!od.exists())
        return;
    const QStringList files = od.entryList({QStringLiteral("osm_100-*")}, QDir::Files);
    for (const QString &f : files) {
        const QString dst = m_dir + QLatin1Char('/') + f;
        if (!QFile::exists(dst) && !QFile::rename(od.filePath(f), dst))
            QFile::copy(od.filePath(f), dst);
    }
}

QString MapCache::fileName(const Tile &t) const
{
    // khớp QGeoFileTileCacheOsm::tileSpecToFilename: "osm_100" (tên plugin có phiên bản)-dpi-mapId-z-x-y.format
    return QStringLiteral("osm_100-l-2-%1-%2-%3.jpg").arg(t.z).arg(t.x).arg(t.y);
}

void MapCache::tileRange(double latMin, double lonMin, double latMax, double lonMax, int z,
                         int &x0, int &x1, int &y0, int &y1)
{
    const int n = 1 << z;
    auto tx = [n](double lon) {
        return std::clamp(int(std::floor((lon + 180.0) / 360.0 * n)), 0, n - 1);
    };
    auto ty = [n](double lat) {
        const double r = clampLat(lat) * kPi / 180.0;
        const double y = (1.0 - std::log(std::tan(r) + 1.0 / std::cos(r)) / kPi) / 2.0 * n;
        return std::clamp(int(std::floor(y)), 0, n - 1);
    };
    x0 = tx(std::min(lonMin, lonMax));
    x1 = tx(std::max(lonMin, lonMax));
    y0 = ty(std::max(latMin, latMax));   // vĩ độ lớn → y nhỏ
    y1 = ty(std::min(latMin, latMax));
}

int MapCache::missingInArea(double latMin, double lonMin, double latMax, double lonMax,
                            int zMin, int zMax) const
{
    int count = 0;
    for (int z = std::max(0, zMin); z <= std::min(19, zMax); ++z) {
        int x0, x1, y0, y1;
        tileRange(latMin, lonMin, latMax, lonMax, z, x0, x1, y0, y1);
        for (int x = x0; x <= x1; ++x)
            for (int y = y0; y <= y1; ++y)
                if (!m_have.contains(fileName({z, x, y})))
                    ++count;
        if (count > kMaxQueue)
            break;
    }
    return count;
}

int MapCache::saveArea(double latMin, double lonMin, double latMax, double lonMax,
                       int zMin, int zMax)
{
    if (!busy()) {   // lượt mới → đếm lại tiến độ
        m_done = 0;
        m_total = 0;
    }
    int added = 0;
    // zoom thấp trước: phủ nhanh cả vùng, rồi mới tới chi tiết
    for (int z = std::max(0, zMin); z <= std::min(19, zMax); ++z) {
        int x0, x1, y0, y1;
        tileRange(latMin, lonMin, latMax, lonMax, z, x0, x1, y0, y1);
        for (int x = x0; x <= x1; ++x) {
            for (int y = y0; y <= y1; ++y) {
                if (m_queue.size() >= kMaxQueue)
                    break;
                const Tile t{z, x, y};
                const QString f = fileName(t);
                if (m_have.contains(f) || m_queued.contains(f))
                    continue;
                m_queue.append(t);
                m_queued.insert(f);
                ++added;
            }
        }
    }
    m_total += added;
    emit changed();
    pump();
    return added;
}

int MapCache::saveAround(double lat, double lon, double radiusKm, int zMin, int zMax)
{
    const double dLat = radiusKm / 111.32;
    const double dLon = radiusKm / (111.32 * std::max(0.05, std::cos(lat * kPi / 180.0)));
    return saveArea(lat - dLat, lon - dLon, lat + dLat, lon + dLon, zMin, zMax);
}

void MapCache::cancel()
{
    m_queue.clear();
    m_queued.clear();
    m_retry->stop();
    m_paused = false;
    m_done = m_total = 0;
    emit changed();
}

void MapCache::rememberCenter(double lat, double lon)
{
    QSettings s;
    s.setValue(QStringLiteral("map/lastLat"), lat);
    s.setValue(QStringLiteral("map/lastLon"), lon);
}

void MapCache::pump()
{
    while (!m_paused && m_inflight < kMaxInflight && !m_queue.isEmpty()) {
        const Tile t = m_queue.takeFirst();
        QNetworkRequest req(QUrl(QString::fromLatin1(kUrl).arg(t.z).arg(t.y).arg(t.x)));
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("LiteGCS-QML/1.0 (ground station)"));
        QNetworkReply *r = m_nam->get(req);
        ++m_inflight;
        connect(r, &QNetworkReply::finished, this, [this, r, t] { onReply(r, t); });
    }
}

void MapCache::onReply(QNetworkReply *r, Tile t)
{
    r->deleteLater();
    --m_inflight;
    const QString f = fileName(t);
    const QByteArray data = r->error() == QNetworkReply::NoError ? r->readAll() : QByteArray();
    const bool image = data.size() > 64
                       && (data.startsWith("\xFF\xD8") || data.startsWith("\x89PNG"));

    if (image) {
        QSaveFile out(m_dir + QLatin1Char('/') + f);
        if (out.open(QIODevice::WriteOnly) && out.write(data) == data.size() && out.commit())
            m_have.insert(f);
        m_queued.remove(f);
        m_netFails = 0;
        ++m_done;
    } else if (r->error() == QNetworkReply::ContentNotFoundError) {
        m_queued.remove(f);   // tile không tồn tại ở zoom này — bỏ qua
        ++m_done;
    } else {
        // lỗi mạng: trả tile về hàng đợi; nhiều lỗi liên tiếp → tạm dừng, thử lại sau
        m_queue.prepend(t);
        if (++m_netFails >= kFailsToPause && !m_paused) {
            m_paused = true;
            m_retry->start(kRetryMs);
        }
    }
    emit changed();
    pump();
}

} // namespace gcs::app
