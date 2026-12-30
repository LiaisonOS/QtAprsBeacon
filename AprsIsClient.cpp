//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : AprsIsClient — implementation.
//

#include "AprsIsClient.h"
#include "AprsFormat.h"
#include "AprsPasscode.h"
#include "BeaconConfig.h"
#include <QStringList>

static const char *APP_VERS = "QtAprsBeacon 2.4.4";
static const int   RETRY_MS      = 15000;   // reconnect cadence
static const int   KEEPALIVE_SEC = 120;     // send "# keepalive" if idle this long

AprsIsClient::AprsIsClient(BeaconConfig *cfg, QObject *parent)
    : QObject(parent)
    , m_cfg(cfg)
{
    m_sock = new QTcpSocket(this);
    connect(m_sock, &QTcpSocket::connected,     this, &AprsIsClient::onConnected);
    connect(m_sock, &QTcpSocket::disconnected,  this, &AprsIsClient::onDisconnected);
    connect(m_sock, &QTcpSocket::errorOccurred, this, &AprsIsClient::onSocketError);
    connect(m_sock, &QTcpSocket::readyRead,     this, &AprsIsClient::onReadyRead);

    m_timer = new QTimer(this);
    m_timer->setInterval(RETRY_MS);
    connect(m_timer, &QTimer::timeout, this, &AprsIsClient::tick);
    m_timer->start();

    tick();   // attempt an initial connect if enabled
}

bool AprsIsClient::isConnected() const
{
    return m_sock->state() == QTcpSocket::ConnectedState;
}

bool AprsIsClient::canSend() const
{
    return m_sock->state() == QTcpSocket::ConnectedState && m_loggedIn;
}

void AprsIsClient::setStatus(const QString &s)
{
    if (m_status == s) return;
    m_status = s;
    emit statusChanged(s);
}

void AprsIsClient::tick()
{
    if (!m_cfg->aprsisEnabled()) {
        if (m_sock->state() != QTcpSocket::UnconnectedState) m_sock->abort();
        setStatus("APRS-IS off");
        return;
    }
    if (m_sock->state() == QTcpSocket::ConnectedState) {
        // A server that has said NOTHING for 90 s is gone (hotspot lost, router
        // rebooted) even though the connection still looks open: drop it and
        // connect again. It used to stay "connected" for many minutes.
        if (m_lastRx.isValid() && m_lastRx.secsTo(QDateTime::currentDateTime()) >= 90) {
            m_sock->abort();
            m_loggedIn = false;
            setStatus("APRS-IS: no answer from the server for 90 s — reconnecting");
            return;
        }
        // Idle keepalive so the server doesn't drop a quiet TX-only login.
        if (m_lastTx.isValid() && m_lastTx.secsTo(QDateTime::currentDateTime()) >= KEEPALIVE_SEC)
            writeLine("# keepalive");
        return;
    }
    if (m_sock->state() == QTcpSocket::UnconnectedState) {
        m_connServer = m_cfg->aprsisServer();
        m_connPort   = m_cfg->aprsisPort();
        setStatus(QString("APRS-IS: connecting to %1:%2").arg(m_connServer).arg(m_connPort));
        m_sock->connectToHost(m_connServer, static_cast<quint16>(m_connPort));
    }
}

void AprsIsClient::reconfigure()
{
    if (!m_cfg->aprsisEnabled()) {
        if (m_sock->state() != QTcpSocket::UnconnectedState) m_sock->abort();
        setStatus("APRS-IS off");
        return;
    }
    // If the target moved while connected, drop and let tick() reconnect.
    const bool targetChanged = (m_connServer != m_cfg->aprsisServer()
                                || m_connPort != m_cfg->aprsisPort());
    if (m_sock->state() != QTcpSocket::UnconnectedState && targetChanged) {
        m_sock->abort();
    }
    tick();
}

void AprsIsClient::reconnect()
{
    if (m_sock->state() != QTcpSocket::UnconnectedState) m_sock->abort();
    tick();   // reconnects if enabled, or settles to "off" if not
}

void AprsIsClient::onConnected()
{
    m_loggedIn = false;
    m_lastRx = QDateTime::currentDateTime();
    setStatus(QString("APRS-IS: connected to %1 — logging in").arg(m_connServer));
    sendLogin();
}

void AprsIsClient::onDisconnected()
{
    m_loggedIn = false;
    setStatus("APRS-IS: disconnected — will retry");
}

void AprsIsClient::onSocketError()
{
    setStatus(QString("APRS-IS: %1").arg(m_sock->errorString()));
}

void AprsIsClient::sendLogin()
{
    const QString call = m_cfg->ssid();
    int pass = m_cfg->aprsisPasscode();
    if (pass < 0) pass = AprsPasscode::passcodeFor(call);

    QString line = QString("user %1 pass %2 vers %3")
                       .arg(call).arg(pass).arg(APP_VERS);
    const QString filter = m_cfg->aprsisFilter().trimmed();
    if (!filter.isEmpty()) line += " filter " + filter;
    writeLine(line);
}

bool AprsIsClient::writeLine(const QString &line)
{
    if (m_sock->state() != QTcpSocket::ConnectedState) return false;
    QByteArray wire = AprsFormat::textToWire(line);
    wire.append('\r');
    wire.append('\n');
    if (m_sock->write(wire) <= 0) return false;
    m_sock->flush();
    m_lastTx = QDateTime::currentDateTime();
    return true;
}

void AprsIsClient::onReadyRead()
{
    m_rxBuf.append(m_sock->readAll());
    m_lastRx = QDateTime::currentDateTime();
    // APRS-IS is line-oriented, CRLF-terminated.
    int nl;
    while ((nl = m_rxBuf.indexOf('\n')) >= 0) {
        QByteArray raw = m_rxBuf.left(nl);
        m_rxBuf.remove(0, nl + 1);
        if (raw.endsWith('\r')) raw.chop(1);
        if (raw.isEmpty()) continue;
        processLine(AprsFormat::textFromWire(raw));
    }
    // Guard against an unbounded buffer if a peer never sends a newline.
    if (m_rxBuf.size() > 8192) m_rxBuf.clear();
}

void AprsIsClient::processLine(const QString &line)
{
    // Server comments begin with '#'. The login response tells us whether the
    // callsign was verified (required for the server to accept our TX).
    if (line.startsWith('#')) {
        if (line.contains("logresp", Qt::CaseInsensitive)) {
            if (line.contains("unverified", Qt::CaseInsensitive)) {
                m_loggedIn = false;
                setStatus("APRS-IS: connected but UNVERIFIED (check passcode) — RX only");
            } else if (line.contains("verified", Qt::CaseInsensitive)) {
                m_loggedIn = true;
                setStatus(QString("APRS-IS: connected to %1 (verified)").arg(m_connServer));
            }
        }
        return;
    }

    QString src, dest, path, info;
    if (!AprsFormat::parseTnc2(line, &src, &dest, &path, &info)) return;
    if (info.isEmpty()) return;
    emit packetReceived(src, dest, path, info);
    emit frameReceived(src, dest, info);
}

bool AprsIsClient::sendPositionBeacon(double lat, double lon,
                                      const QString &ssidCall,
                                      const QString & /*digiPath*/,
                                      QChar symTable, QChar symCode,
                                      const QString &comment)
{
    // Only once the server VERIFIED the login: with a wrong passcode it takes
    // the line and throws it away, and the packet was counted as sent.
    if (!m_cfg->aprsisEnabled() || !canSend())
        return false;
    const QString info = AprsFormat::positionInfo(lat, lon, symTable, symCode, comment);
    return writeLine(AprsFormat::buildTnc2(ssidCall, "APRS", "TCPIP*", info));
}

bool AprsIsClient::sendMessage(const QString &fromSsidCall,
                               const QString &toCall,
                               const QString & /*digiPath*/,
                               const QString &text,
                               const QString &msgNo)
{
    // Only once the server VERIFIED the login: with a wrong passcode it takes
    // the line and throws it away, and the packet was counted as sent.
    if (!m_cfg->aprsisEnabled() || !canSend())
        return false;
    const QString info = AprsFormat::messageInfo(toCall, text, msgNo);
    return writeLine(AprsFormat::buildTnc2(fromSsidCall, "APRS", "TCPIP*", info));
}

bool AprsIsClient::sendRaw(const QString &tnc2Line)
{
    if (!canSend()) return false;
    return writeLine(tnc2Line);
}
