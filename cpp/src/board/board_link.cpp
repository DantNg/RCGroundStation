#include "board/board_link.h"

#include <QDateTime>
#include <QFile>
#include <QHostAddress>
#include <QProcess>
#include <QSerialPort>
#include <QTimer>
#include <QUdpSocket>

#include <algorithm>
#include <array>
#include <utility>

namespace gcs::board {

namespace {
constexpr int kBaud = 115200;
constexpr int kRetryMs = 3000;
constexpr int kAliveTimeoutMs = 2000;
constexpr int kRcTimeoutMs = 500;
constexpr quint8 kTypeRc = 0x01;
constexpr quint8 kTypeStatus = 0x02;
constexpr quint8 kTypeText = 0x03;
constexpr quint8 kTypeCmd = 0x11;
constexpr quint16 kBridgeSharePort = 14660; // crsf_bridge.py --share
constexpr quint16 kBridgeCmdPort = 14661;   // crsf_bridge.py --cmd-port
constexpr int kConsoleMax = 6000;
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
    m_udpMode = portName.trimmed().compare(QLatin1String("udp"), Qt::CaseInsensitive) == 0
                || QFile::exists(QStringLiteral("/etc/systemd/system/rc-crsf-bridge.service"));
    for (int i = 0; i < 8; ++i)
        m_channels.append(1500);
    for (int i = 0; i < 6; ++i)
        m_raw.append(0);

    m_retry = new QTimer(this);
    m_retry->setInterval(kRetryMs);
    connect(m_retry, &QTimer::timeout, this, &BoardLink::tryOpen);

    m_alive = new QTimer(this);
    m_alive->setInterval(500);
    connect(m_alive, &QTimer::timeout, this, &BoardLink::checkAlive);
    m_alive->start();

    if (m_udpMode) {
        m_udp = new QUdpSocket(this);
        connect(m_udp, &QUdpSocket::readyRead, this, &BoardLink::onUdp);
        m_udp->bind(QHostAddress::LocalHost, kBridgeSharePort, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    } else if (!m_portName.isEmpty()) {
        m_retry->start();
        QTimer::singleShot(0, this, &BoardLink::tryOpen);
    }
}

bool BoardLink::portOpen() const
{
    if (m_udpMode)
        return m_udp && m_udp->state() == QAbstractSocket::BoundState;
    return m_port && m_port->isOpen();
}

void BoardLink::setBlockedPort(const QString &port)
{
    if (m_udpMode) // bridge giữ cổng, app không mở serial → không có gì để nhường
        return;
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
    if (m_port->open(QIODevice::ReadWrite)) {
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
    m_rcConnected = false;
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
    feed(m_port->readAll());
}

void BoardLink::onUdp()
{
    while (m_udp->hasPendingDatagrams()) {
        QByteArray d;
        d.resize(static_cast<int>(m_udp->pendingDatagramSize()));
        m_udp->readDatagram(d.data(), d.size());
        feed(d);
    }
}

void BoardLink::feed(const QByteArray &data)
{
    for (char c : data)
        parse(static_cast<quint8>(c));
}

void BoardLink::sendFrame(quint8 type, const QByteArray &payload)
{
    QByteArray f;
    f.append(char(0xA5)).append(char(0x5A)).append(char(type)).append(char(payload.size()));
    f.append(payload);
    f.append(char(crc8D5(0, f.constData() + 2, f.size() - 2)));
    if (m_udpMode) {
        if (m_udp)
            m_udp->writeDatagram(f, QHostAddress::LocalHost, kBridgeCmdPort);
    } else if (portOpen()) {
        m_port->write(f);
    }
}

void BoardLink::command(const QString &line)
{
    const QByteArray cmd = line.trimmed().toLatin1().left(200);
    if (cmd.isEmpty())
        return;
    m_console += QStringLiteral("> ") + QString::fromLatin1(cmd) + QLatin1Char('\n');
    // lệnh đổi cài đặt (chỉ trong RAM tới khi "save")
    static const char *const kChanging[] = { "inv ", "deadband ", "map ", "rate ", "crsf inv", "bat cal", "bat cellcal",
                                             "bat low", "bat crit", "autooff ", "nopi ", "cal center", "cal done",
                                             "cal reset", "defaults" };
    for (const char *k : kChanging) {
        if (cmd.startsWith(k)) {
            if (!m_dirty) {
                m_dirty = true;
                emit configChanged();
            }
            break;
        }
    }
    if (m_console.size() > kConsoleMax)
        m_console = m_console.right(kConsoleMax);
    emit consoleChanged();
    sendFrame(kTypeCmd, cmd);
}

void BoardLink::clearConsole()
{
    m_console.clear();
    emit consoleChanged();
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
    if (type == kTypeStatus && p.size() >= 18)
        handleStatus(p);
    else if (type == kTypeRc && p.size() >= 30)
        handleRc(p);
    else if (type == kTypeText && !p.isEmpty()) {
        m_textLine += QString::fromLatin1(p).remove(QLatin1Char('\r'));
        bool shown = false;
        int nl;
        while ((nl = m_textLine.indexOf(QLatin1Char('\n'))) >= 0) {
            const QString line = m_textLine.left(nl);
            m_textLine.remove(0, nl + 1);
            const bool cfg = line.startsWith(QLatin1String("cfg ")) || line.startsWith(QLatin1String("cfgcal "));
            if (cfg)
                parseTextLine(line);
            if ((cfg || line.startsWith(QLatin1String("unknown 'cfg'"))) && m_quietCfg > 0) {
                --m_quietCfg;
                continue;
            }
            if (line == QLatin1String("saved") && m_dirty) {
                m_dirty = false;
                emit configChanged();
            }
            m_console += line + QLatin1Char('\n');
            shown = true;
        }
        if (m_textLine.size() > 400)  // không có xuống dòng: hiện luôn
            m_console += std::exchange(m_textLine, QString()), shown = true;
        if (shown) {
            if (m_console.size() > kConsoleMax)
                m_console = m_console.right(kConsoleMax);
            emit consoleChanged();
        }
    }
}

void BoardLink::powerOffController()
{
    if (m_connected)
        command(QStringLiteral("power off"));
#ifdef Q_OS_LINUX
    // để STM32 kịp nhận lệnh rồi mới tắt hệ điều hành
    QTimer::singleShot(1500, this, [] {
        if (!QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("--no-ask-password"), QStringLiteral("poweroff")}))
            QProcess::startDetached(QStringLiteral("sudo"), {QStringLiteral("-n"), QStringLiteral("/sbin/poweroff")});
    });
#endif
}

void BoardLink::refreshConfig()
{
    m_quietCfg = 2;
    sendFrame(kTypeCmd, QByteArrayLiteral("cfg"));
}

void BoardLink::parseTextLine(const QString &line)
{
    QVariantMap c = m_config;
    const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.value(0) == QLatin1String("cfg")) {
        for (int i = 1; i < parts.size(); ++i) {
            const int eq = parts[i].indexOf(QLatin1Char('='));
            if (eq <= 0)
                continue;
            const QString k = parts[i].left(eq), v = parts[i].mid(eq + 1);
            if (k == QLatin1String("map")) {
                QVariantList m;
                for (const QString &x : v.split(QLatin1Char(',')))
                    m << x.toInt();
                if (m.size() == 8)
                    c.insert(k, m);
            } else {
                c.insert(k, v.toInt());
            }
        }
    } else if (parts.value(0) == QLatin1String("cfgcal") && parts.size() >= 7) {
        QVariantList cal;
        for (int i = 1; i <= 6; ++i) {
            QVariantList a;
            for (const QString &x : parts[i].split(QLatin1Char(',')))
                a << x.toInt();
            cal << QVariant(a);
        }
        c.insert(QStringLiteral("cal"), cal);
    }
    if (c != m_config) {
        m_config = c;
        emit configChanged();
    }
}

void BoardLink::handleRc(const QByteArray &p)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_lastRcMs = now;
    ++m_rcCount;
    for (int i = 0; i < 8; ++i)
        m_channels[i] = le16(p, 2 * i);
    for (int i = 0; i < 6; ++i)
        m_raw[i] = le16(p, 16 + 2 * i);
    m_switches = static_cast<quint8>(p[28]);
    if (!m_rcConnected) {
        m_rcConnected = true;
        m_rcCount = 1;
        m_fpsT0 = now;
        emit linkChanged();
    }
    emit rcChanged();
}

void BoardLink::handleStatus(const QByteArray &p)
{
    m_lastStatusMs = QDateTime::currentMSecsSinceEpoch();
    if (!m_connected) {
        m_connected = true;
        emit linkChanged();
        refreshConfig();   // firmware mới trả "cfg …", firmware cũ trả "unknown"
    }

    m_packMv = le16(p, 0);
    m_cell1Mv = le16(p, 2);
    m_cell2Mv = le16(p, 4);
    m_batState = static_cast<quint8>(p[8]);
    m_flags = static_cast<quint8>(p[10]);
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
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_rcConnected && now - m_lastRcMs > kRcTimeoutMs) {
        m_rcConnected = false;
        m_rcFps = 0;
        emit linkChanged();
    } else if (m_rcConnected && now - m_fpsT0 >= 1000) {
        const int fps = static_cast<int>(m_rcCount * 1000 / (now - m_fpsT0));
        m_rcCount = 0;
        m_fpsT0 = now;
        if (fps != m_rcFps) {
            m_rcFps = fps;
            emit linkChanged();
        }
    }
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
