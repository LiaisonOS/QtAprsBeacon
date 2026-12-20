//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : Build an APRS position UI frame, wrap it in KISS framing,
//           and hand it to Direwolf on localhost:8001 for over-the-air
//           transmission. Direwolf owns PTT + audio; we just supply
//           the bytes.
//

#pragma once

#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <QString>

class KissTx : public QObject
{
    Q_OBJECT
public:
    explicit KissTx(QObject *parent = nullptr);

    // Fire-and-forget: build UI + KISS-wrap + write. Returns false on
    // socket error (caller can retry later). All params are UTF-8.
    //   ssidCall  : "VA2OPS-1"          — SSID mandatory (0 for none)
    //   digiPath  : "WIDE1-1,WIDE2-1"   — comma-separated, may be empty
    //   symTable  : '/' primary or '\\' alternate
    //   symCode   : APRS symbol code ('>' = car, etc.)
    //   comment   : free text (kept < 43 chars per APRS spec)
    bool sendPositionBeacon(double lat, double lon,
                            const QString &ssidCall,
                            const QString &digiPath,
                            QChar symTable, QChar symCode,
                            const QString &comment);

    // APRS text message. Payload format per spec:
    //   :ADDRESSEE:message text{msgno
    // where ADDRESSEE is exactly 9 chars (space-padded), text ≤ 67 chars,
    // and {msgno is optional (1-5 chars for ACK matching). We pass msgno
    // as-is; caller can leave empty to skip ACK tracking.
    bool sendMessage(const QString &fromSsidCall,
                     const QString &toCall,
                     const QString &digiPath,
                     const QString &text,
                     const QString &msgNo);

    // Transmit an arbitrary APRS info payload as a UI frame from fromSsidCall
    // over digiPath. Used by the i-gate to put a third-party ("}") packet on
    // RF when gating an APRS-IS message down to a locally-heard station.
    bool sendInfo(const QString &fromSsidCall,
                  const QString &digiPath,
                  const QString &info);

    bool    isConnected() const;
    QString status() const { return m_status; }

    // Direwolf KISS-over-TCP endpoint (default 127.0.0.1:8001). The rig pool
    // sets a per-rig port so Beacon can run alongside Mesh25 on another rig.
    void setEndpoint(const QString &host, quint16 port)
        { m_host = host; m_port = port; }

signals:
    void statusChanged(const QString &msg);
    void beaconSent(int bytes);
    // Emitted for every valid inbound AX.25 UI frame Direwolf hands us.
    // src/dest include SSID (e.g. "VE2ABC-1"), info is the APRS payload
    // (e.g. ":VA2OPS-2 :ack00042" for a message ACK).
    void frameReceived(const QString &src, const QString &dest,
                       const QString &info);
    // Same event, but also carries the decoded digipeater path (comma-joined,
    // used hops marked with '*'). The i-gate needs the path to build a correct
    // qAR-forwarded line and to honour NOGATE/RFONLY; MessageTracker doesn't,
    // so it stays on the simpler frameReceived above.
    void packetReceived(const QString &src, const QString &dest,
                        const QString &path, const QString &info);

private slots:
    void onConnected();
    void onDisconnected();
    void onSocketError();
    void onReadyRead();
    void retryConnect();

private:
    void setStatus(const QString &s);

    // AX.25 helpers.
    //
    // ssidBase encodes bit 7 of the SSID byte, which means different
    // things depending on the address position:
    //   Dest / Src: bit 7 = C-bit  (0xE0 set / 0x60 clear)
    //   Digi:       bit 7 = H-bit  (0x60 = not yet repeated; 0xE0 = already repeated)
    // Default stays at 0xE0 to preserve behaviour of the existing built
    // binary; callers that WANT proper digi behaviour pass 0x60 for digis.
    static QByteArray encodeCall(const QString &callSsid, bool lastAddr,
                                 quint8 ssidBase = 0xE0);
    // Common UI-frame builder — addr chain + control/pid — then the
    // caller-supplied info payload (position, message, whatever).
    QByteArray buildUiFrame(const QString &srcSsid,
                            const QString &digiPath,
                            const QByteArray &info);
    QByteArray buildUiFrame(double lat, double lon,
                            const QString &srcSsid,
                            const QString &digiPath,
                            QChar symTable, QChar symCode,
                            const QString &comment);
    static QByteArray kissWrap(const QByteArray &ax25);

    // Called by onReadyRead — pulls a complete KISS frame out of m_rxBuf
    // (starts with FEND, ends with FEND, bytes in between are stuffed).
    // Returns true if a frame was extracted (and processed). Non-data
    // frames (frame type != 0) are dropped silently.
    bool tryExtractFrame();
    // Called with the unwrapped AX.25 payload (control/pid/info + addr
    // chain). Parses addresses + info and emits frameReceived.
    void processAx25(const QByteArray &ax25);
    // Decode one 7-byte AX.25 address block into "CALL-N" (or "CALL"
    // if SSID==0). Reads the C-bit / last-address bit into *lastAddr.
    static QString decodeCall(const QByteArray &addr, bool *lastAddr);

    QTcpSocket *m_sock;
    QTimer     *m_retryTimer;
    QString     m_status = "not connected";
    QByteArray  m_rxBuf;    // partial KISS-framed bytes from socket
    QString     m_host = "127.0.0.1";
    quint16     m_port = 8001;
};
