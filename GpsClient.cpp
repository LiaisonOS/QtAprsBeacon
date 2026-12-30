//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : GpsClient — implementation.
//

#include "GpsClient.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>

GpsClient::GpsClient(QObject *parent) : QObject(parent)
{
    m_sock = new QTcpSocket(this);
    connect(m_sock, &QTcpSocket::connected,    this, &GpsClient::onConnected);
    connect(m_sock, &QTcpSocket::disconnected, this, &GpsClient::onDisconnected);
    connect(m_sock, &QTcpSocket::readyRead,    this, &GpsClient::onReadyRead);
    connect(m_sock, &QTcpSocket::errorOccurred,this, &GpsClient::onSocketError);

    m_retryTimer = new QTimer(this);
    m_retryTimer->setInterval(5000);
    m_retryTimer->setSingleShot(false);
    connect(m_retryTimer, &QTimer::timeout, this, &GpsClient::retryConnect);
    m_retryTimer->start();

    // First attempt now — retry loop covers reconnects
    retryConnect();
}

void GpsClient::setStatus(const QString &s)
{
    if (m_status == s) return;
    m_status = s;
    emit statusChanged(s);
}

void GpsClient::retryConnect()
{
    if (m_sock->state() == QTcpSocket::ConnectedState) return;
    if (m_sock->state() != QTcpSocket::UnconnectedState) {
        m_sock->abort();
    }
    m_sock->connectToHost("127.0.0.1", 2947);
}

void GpsClient::onConnected()
{
    // gpsd keeps running when the receiver is unplugged or hangs: it just
    // stops reporting. A fix older than 10 s is then NOT a fix - the last
    // position must not be re-sent as current at every beacon.
    if (!m_staleTimer) {
        m_staleTimer = new QTimer(this);
        m_staleTimer->setInterval(2000);
        connect(m_staleTimer, &QTimer::timeout, this, [this]() {
            if (m_hasFix && QDateTime::currentMSecsSinceEpoch() - m_lastFixMs > 10000) {
                m_hasFix = false;
                setStatus("GPS data stopped — no fix");
                emit positionUpdate(m_lat, m_lon, false);
            }
        });
        m_staleTimer->start();
    }
    setStatus("gpsd connected — waiting for fix");
    // Ask gpsd to stream JSON TPV updates
    m_sock->write("?WATCH={\"enable\":true,\"json\":true}\n");
}

void GpsClient::onDisconnected()
{
    setStatus("gpsd disconnected — will retry");
    if (m_hasFix) {
        m_hasFix = false;
        emit positionUpdate(m_lat, m_lon, false);
    }
}

void GpsClient::onSocketError()
{
    setStatus(QString("gpsd: %1").arg(m_sock->errorString()));
}

void GpsClient::onReadyRead()
{
    m_buf.append(m_sock->readAll());
    // Process complete lines (gpsd emits newline-delimited JSON)
    int idx;
    while ((idx = m_buf.indexOf('\n')) >= 0) {
        QByteArray line = m_buf.left(idx);
        m_buf.remove(0, idx + 1);
        parseLine(line);
    }
}

void GpsClient::parseLine(const QByteArray &line)
{
    QJsonParseError err;
    auto doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError) return;
    auto o = doc.object();
    if (o.value("class").toString() != "TPV") return;

    // mode: 0=unknown, 1=no fix, 2=2D, 3=3D. Only 2D/3D count as a fix.
    int mode = o.value("mode").toInt(0);
    bool haveFix = (mode >= 2);

    if (haveFix) {
        double lat = o.value("lat").toDouble();
        double lon = o.value("lon").toDouble();
        // gpsd sometimes emits TPV with mode>=2 but no lat/lon on the
        // very first message — guard against zeros.
        if (lat == 0.0 && lon == 0.0) return;
        m_lat = lat;
        m_lon = lon;
        m_hasFix = true;
        m_lastFixMs = QDateTime::currentMSecsSinceEpoch();
        setStatus(QString("%1D fix").arg(mode));
        emit positionUpdate(m_lat, m_lon, true);
    } else if (m_hasFix) {
        // Lost fix
        m_hasFix = false;
        setStatus("no fix");
        emit positionUpdate(m_lat, m_lon, false);
    }
}
