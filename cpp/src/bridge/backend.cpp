#include "bridge/backend.h"

#include "domain/flight_modes.h"

#include <QSerialPortInfo>
#include <QVariantMap>

namespace gcs::bridge {

Backend::Backend(app::GcsController *controller, AppConfig config, QObject *parent)
    : QObject(parent), m_controller(controller), m_config(std::move(config))
{
}

QVariantList Backend::quickModes() const
{
    QVariantList out;
    auto append = [&out](const domain::flight_modes::QuickMode &qm) {
        QVariantMap m;
        m.insert(QStringLiteral("label"), qm.label);
        m.insert(QStringLiteral("mode"), qm.modeName);
        m.insert(QStringLiteral("desc"), qm.description);
        out.append(m);
    };
    for (const auto &qm : domain::flight_modes::quickModes())
        append(qm);
    for (const auto &qm : domain::flight_modes::extraModes())
        append(qm);
    return out;
}

QVariantMap Backend::savedLink() const
{
    QVariantMap m;
    m.insert(QStringLiteral("type"), m_config.connectionType);
    m.insert(QStringLiteral("serialPort"), m_config.serialPort);
    m.insert(QStringLiteral("baud"), m_config.baud);
    m.insert(QStringLiteral("udpPort"), m_config.udpPort);
    m.insert(QStringLiteral("tcpHost"), m_config.tcpHost);
    m.insert(QStringLiteral("tcpPort"), m_config.tcpPort);
    m.insert(QStringLiteral("label"), m_config.connectionType == QLatin1String("serial")
                                          ? QStringLiteral("%1 @%2").arg(m_config.label()).arg(m_config.baud)
                                          : m_config.label());
    return m;
}

QStringList Backend::serialPorts() const
{
    QStringList out;
    for (const QSerialPortInfo &p : QSerialPortInfo::availablePorts())
        out << p.portName();
    return out;
}

void Backend::openWith(AppConfig cfg)
{
    cfg.role = m_config.role; // giữ vai trò/quyền của bản dựng
    m_config = cfg;
    m_config.save(); // nhớ đường truyền vừa dùng
    emit savedLinkChanged();
    // báo trước khi mở để ai đang giữ cùng cổng serial (đầu đọc pin bo mạch) nhường ra
    emit serialPortInUse(m_config.connectionType == QLatin1String("serial") ? m_config.serialPort : QString());
    m_controller->connect(m_config.connectionString(), m_config.baud, m_config.label());
}

void Backend::connectUdp(int port)
{
    AppConfig cfg = m_config;
    cfg.connectionType = QStringLiteral("udp");
    cfg.udpPort = port;
    openWith(cfg);
}

void Backend::connectTcp(const QString &host, int port)
{
    AppConfig cfg = m_config;
    cfg.connectionType = QStringLiteral("tcp");
    cfg.tcpHost = host.trimmed().isEmpty() ? QStringLiteral("127.0.0.1") : host.trimmed();
    cfg.tcpPort = port;
    openWith(cfg);
}

void Backend::connectSerial(const QString &portName, int baud)
{
    AppConfig cfg = m_config;
    cfg.connectionType = QStringLiteral("serial");
    cfg.serialPort = portName.trimmed();
    cfg.baud = baud;
    openWith(cfg);
}

void Backend::disconnect()
{
    m_controller->disconnect();
    emit serialPortInUse(QString());
}

void Backend::reconnect()
{
    m_controller->disconnect();
    openWith(m_config);
}

void Backend::arm(bool force) { m_controller->commands().arm(force); }
void Backend::disarm(bool force) { m_controller->commands().disarm(force); }
void Backend::setMode(const QString &modeName) { m_controller->commands().setModeByName(modeName); }
void Backend::takeoff(double altitudeM) { m_controller->commands().takeoff(altitudeM); }
void Backend::flyTo(double lat, double lon, double altRel) { m_controller->commands().flyTo(lat, lon, altRel); }
void Backend::startMission() { m_controller->commands().startMission(); }

} // namespace gcs::bridge
