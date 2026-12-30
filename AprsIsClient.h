//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : APRS-IS (internet APRS) transport. Mirrors KissTx's send surface
//           so the app can treat RF and internet uniformly, but the framing
//           is plain TNC2 text over a TCP socket to an APRS-IS server
//           (default rotate.aprs2.net:14580) instead of AX.25/KISS.
//
//           Fully async + self-healing: if there's no internet the socket
//           just keeps retrying and RF is unaffected (offline-first).
//

#pragma once

#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <QString>
#include <QDateTime>

class BeaconConfig;

class AprsIsClient : public QObject
{
    Q_OBJECT
public:
    explicit AprsIsClient(BeaconConfig *cfg, QObject *parent = nullptr);

    // Same signatures as KissTx (TransportHub calls both the same way).
    // digiPath is accepted for signature-compatibility but ignored — APRS-IS
    // uses the "TCPIP*" pseudo-path.
    bool sendPositionBeacon(double lat, double lon,
                            const QString &ssidCall,
                            const QString &digiPath,
                            QChar symTable, QChar symCode,
                            const QString &comment);
    bool sendMessage(const QString &fromSsidCall,
                     const QString &toCall,
                     const QString &digiPath,
                     const QString &text,
                     const QString &msgNo);

    // Send a fully-formed TNC2 line verbatim (the i-gate RF→IS path uses this
    // to forward a packet it already assembled with the qAR construct).
    bool sendRaw(const QString &tnc2Line);

    bool    isConnected() const;
    // Connected AND the server accepted our login: only then does it keep what we send.
    bool    canSend() const;
    bool    isLoggedIn() const { return m_loggedIn; }
    QString status() const { return m_status; }

    // Re-read config (enable/server/port/login/filter) and reconnect if the
    // connection target changed. Safe to call on every config save.
    void reconfigure();

    // Force a fresh connection/login now (used when a login parameter such as
    // the passcode or filter changed and must be re-sent). If APRS-IS is
    // disabled this just drops the socket.
    void reconnect();

signals:
    void statusChanged(const QString &msg);
    // Parallels KissTx: frameReceived for MessageTracker (ACK / msg-to-us),
    // packetReceived (with path) for the i-gate.
    void frameReceived(const QString &src, const QString &dest,
                       const QString &info);
    void packetReceived(const QString &src, const QString &dest,
                        const QString &path, const QString &info);

private slots:
    void onConnected();
    void onDisconnected();
    void onSocketError();
    void onReadyRead();
    void tick();          // retry-connect + idle keepalive

private:
    void setStatus(const QString &s);
    bool writeLine(const QString &line);
    void sendLogin();
    void processLine(const QString &line);

    BeaconConfig *m_cfg;
    QTcpSocket   *m_sock;
    QTimer       *m_timer;            // one timer drives retry + keepalive
    QString       m_status = "APRS-IS off";
    QByteArray    m_rxBuf;
    bool          m_loggedIn = false;
    QDateTime     m_lastTx;
    QDateTime     m_lastRx;           // last line from the server (it sends one at least every 20-30 s)
    QString       m_connServer;       // host/port we actually connected to,
    int           m_connPort = 0;     // so reconfigure() knows when to reconnect
};
