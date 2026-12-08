#include "board/board_link.h"

#include <QDateTime>
#include <QSerialPort>
#include <QTimer>

#include <algorithm>
#include <array>
#include <utility>

namespace gcs::board {

namespace {
constexpr int kBaud = 115200;
constexpr int kRetryMs = 3000;
constexpr int kAliveTimeoutMs = 2000;
constexpr quint8 kTypeStatus = 0x02;
constexpr int kNoBatMv = 2000; // firmware: dưới mức này bo chạy USB, không có pin

quint8 crc8D5(quint8 crc, const char *p, int n)
{
    while (n--) {
        crc ^= static_cast<quint8>(*p++);
        for (int i = 0; i < 8; i++)
            crc = (crc & 0x80) ? static_cast<quint8>((crc << 1) ^ 0xD5) : static_cast<quint8>(crc << 1);
    }
    return crc;
}

int le16(const QByteArray &p, int i)
{
    return static_cast<quint8>(p[i]) | (static_cast<quint8>(p[i + 1]) << 8);
}

QString devName(const QString &port)
{
    QString s = port.trimmed();
    if (s.startsWith(QLatin1String("/dev/")))
        s = s.mid(5);
    return s;
}
} // namespace

BoardLink::BoardLink(const QString &portName, QObject *parent) : QObject(parent), m_portName(portName)
{
    m_retry = new QTimer(this);
    m_retry->setInterval(kRetryMs);
    connect(m_retry, &QTimer::timeout, this, &BoardLink::tryOpen);

    m_alive = new QTimer(this);
    m_alive->setInterval(500);
    connect(m_alive, &QTimer::timeout, this, &BoardLink::checkAlive);
    m_alive->start();

    if (!m_portName.isEmpty()) {
        m_retry->start();
        QTimer::singleShot(0, this, &BoardLink::tryOpen);
    }
}

bool BoardLink::portOpen() const
{
    return m_port && m_port->isOpen();
}

void BoardLink::setBlockedPort(const QString &port)
{
    const bool block = !m_portName.isEmpty() && !port.isEmpty() && devName(port) == devName(m_portName);
    if (block == m_blocked)
        return;
    m_blocked = block;
    if (m_blocked)
        close();
    emit linkChanged();
    if (!m_blocked)
        tryOpen();
}

void BoardLink::tryOpen()
{
    if (m_portName.isEmpty() || m_blocked || portOpen())
        return;
    if (!m_port) {
        m_port = new QSerialPort(this);
        connect(m_port, &QSerialPort::readyRead, this, &BoardLink::onReadyRead);
        connect(m_port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError e) {
            if (e == QSerialPort::ResourceError) // rút cáp / mất thiết bị → đóng, timer mở lại
                close();
        });
    }
    m_port->setPortName(m_portName);
    m_port->setBaudRate(kBaud);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);
    if (m_port->open(QIODevice::ReadOnly)) {
        m_st = 0;
        emit linkChanged();
    }
}

void BoardLink::close()
{
    if (m_port && m_port->isOpen())
        m_port->close();
    const bool was = m_connected;
    m_connected = false;
    if (was) {
        m_pct = -1;
        m_batState = -1;
        m_cellFilt = 0;
        emit statusChanged();
    }
    emit linkChanged();
}

void BoardLink::onReadyRead()
{
    const QByteArray data = m_port->readAll();
    for (char c : data)
        parse(static_cast<quint8>(c));
}

void BoardLink::parse(quint8 b)
{
    switch (m_st) {
    case 0: m_st = b == 0xA5 ? 1 : 0; break;
    case 1: m_st = b == 0x5A ? 2 : (b == 0xA5 ? 1 : 0); break;
    case 2: m_type = b; m_st = 3; break;
    case 3:
        m_len = b;
        m_buf.clear();
        m_st = m_len ? 4 : 5;
        break;
    case 4:
        m_buf.append(static_cast<char>(b));
        if (m_buf.size() >= m_len)
            m_st = 5;
        break;
    case 5: {
        const char hdr[2] = {static_cast<char>(m_type), static_cast<char>(m_len)};
        const quint8 crc = crc8D5(crc8D5(0, hdr, 2), m_buf.constData(), m_buf.size());
        if (crc == b)
            handleFrame(m_type, m_buf);
        m_st = 0;
        break;
    }
    default: m_st = 0;
    }
}

int BoardLink::cellPercent(int mv)
{
    // Li-ion / 18650 lúc nghỉ (tải nhẹ): mV → %
    static constexpr std::array<std::pair<int, int>, 12> kCurve{{
        {3300, 0}, {3450, 5}, {3550, 10}, {3650, 20}, {3700, 30}, {3750, 40},
        {3800, 50}, {3850, 60}, {3920, 70}, {4000, 80}, {4100, 90}, {4180, 100},
    }};
    if (mv <= kCurve.front().first)
        return 0;
    if (mv >= kCurve.back().first)
        return 100;
    for (size_t i = 1; i < kCurve.size(); ++i) {
        if (mv <= kCurve[i].first) {
            const auto [v0, p0] = kCurve[i - 1];
            const auto [v1, p1] = kCurve[i];
            return p0 + (p1 - p0) * (mv - v0) / (v1 - v0);
        }
    }
    return 100;
}

void BoardLink::handleFrame(quint8 type, const QByteArray &p)
{
    if (type != kTypeStatus || p.size() < 18)
        return;
    m_lastStatusMs = QDateTime::currentMSecsSinceEpoch();
    if (!m_connected) {
        m_connected = true;
        emit linkChanged();
    }

    m_packMv = le16(p, 0);
    m_cell1Mv = le16(p, 2);
    m_cell2Mv = le16(p, 4);
    m_batState = static_cast<quint8>(p[8]);
    const int fw = le16(p, 16);
    m_fw = QStringLiteral("%1.%2.%3").arg(fw >> 8).arg((fw >> 4) & 0xF).arg(fw & 0xF);

    if (m_packMv < kNoBatMv) { // chạy USB, không có pin
        m_pct = -1;
        m_cellFilt = 0;
    } else {
        // cell thấp nhất quyết định (pin 2S nối tiếp); thiếu số đo cell thì lấy nửa pack
        int cell = m_packMv / 2;
        if (m_cell1Mv > 0 && m_cell2Mv > 0)
            cell = std::min(m_cell1Mv, m_cell2Mv);
        m_cellFilt = m_cellFilt <= 0 ? cell : m_cellFilt + 0.1 * (cell - m_cellFilt); // ~2 s ở 5 Hz
        m_pct = cellPercent(static_cast<int>(m_cellFilt + 0.5));
    }
    emit statusChanged();
}

void BoardLink::checkAlive()
{
    if (m_connected && QDateTime::currentMSecsSinceEpoch() - m_lastStatusMs > kAliveTimeoutMs) {
        m_connected = false;
        m_pct = -1;
        m_batState = -1;
        m_cellFilt = 0;
        emit linkChanged();
        emit statusChanged();
    }
}

} // namespace gcs::board
