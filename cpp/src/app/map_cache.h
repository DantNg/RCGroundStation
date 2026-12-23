// Bản đồ vệ tinh dùng được khi KHÔNG có mạng.
//
// Plugin OSM của Qt Location tự lưu tile đã xem vào bộ đệm đĩa, nhưng mặc định
// chỉ 50 MB (tile cũ bị xoá dần) và ở ~/.cache. Lớp này:
//   * cố định thư mục bộ đệm ở ~/.lite_gcs/tiles (bản cập nhật không đụng tới),
//     chuyển tile cũ từ ~/.cache/QtLocation sang một lần;
//   * tải trước tile Esri vào đúng thư mục đó, đặt tên theo đúng quy ước của
//     plugin ("osm_100-l-2-<z>-<x>-<y>.jpg", mapId 2 = SatelliteMapDay) — lần khởi
//     động sau plugin nạp sẵn chúng như tile đã từng xem;
//   * tự tải vùng quanh drone khi có toạ độ + có mạng; mất mạng thì tạm dừng và
//     thử lại sau 60 s, không mất hàng đợi;
//   * nhớ tâm bản đồ cuối để khởi động lại mở đúng vùng đã có tile.
#pragma once

#include <QObject>
#include <QSet>
#include <QString>
#include <QVector>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace gcs::app {

class MapCache : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString directory READ directory CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool paused READ paused NOTIFY changed)       // mất mạng, chờ thử lại
    Q_PROPERTY(int done READ done NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(int tileCount READ tileCount NOTIFY changed)  // số tile đang có trên đĩa
    Q_PROPERTY(double lastLat READ lastLat CONSTANT)
    Q_PROPERTY(double lastLon READ lastLon CONSTANT)
    Q_PROPERTY(bool hasLast READ hasLast CONSTANT)

public:
    // giới hạn bộ đệm đĩa (byte) truyền cho plugin — tối đa của int
    static constexpr int kDiskBytes = 2000000000;

    explicit MapCache(QObject *parent = nullptr);

    QString directory() const { return m_dir; }
    bool busy() const { return !m_queue.isEmpty() || m_inflight > 0; }
    bool paused() const { return m_paused; }
    int done() const { return m_done; }
    int total() const { return m_total; }
    int tileCount() const { return m_have.size(); }
    double lastLat() const { return m_lastLat; }
    double lastLon() const { return m_lastLon; }
    bool hasLast() const { return m_hasLast; }

    // tải các tile phủ hình chữ nhật (độ), zoom zMin..zMax; trả về số tile xếp hàng
    Q_INVOKABLE int saveArea(double latMin, double lonMin, double latMax, double lonMax,
                             int zMin, int zMax);
    // tải quanh một điểm (bán kính km)
    Q_INVOKABLE int saveAround(double lat, double lon, double radiusKm, int zMin, int zMax);
    // số tile còn thiếu nếu gọi saveArea (để hỏi trước khi tải vùng lớn)
    Q_INVOKABLE int missingInArea(double latMin, double lonMin, double latMax, double lonMax,
                                  int zMin, int zMax) const;
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void rememberCenter(double lat, double lon);

signals:
    void changed();

private:
    struct Tile { int z, x, y; };
    QString fileName(const Tile &t) const;
    static void tileRange(double latMin, double lonMin, double latMax, double lonMax, int z,
                          int &x0, int &x1, int &y0, int &y1);
    void migrateOldCache();
    void pump();
    void onReply(QNetworkReply *r, Tile t);

    QString m_dir;
    QNetworkAccessManager *m_nam = nullptr;
    QTimer *m_retry = nullptr;
    QVector<Tile> m_queue;
    QSet<QString> m_have;      // tên file đã có (đọc 1 lần lúc khởi động)
    QSet<QString> m_queued;
    int m_inflight = 0;
    int m_done = 0;
    int m_total = 0;
    int m_netFails = 0;        // lỗi mạng liên tiếp
    bool m_paused = false;
    double m_lastLat = 0, m_lastLon = 0;
    bool m_hasLast = false;
};

} // namespace gcs::app
