//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : KissTx — implementation.
//
//           AX.25 UI frame layout:
//             dest_addr   (7 bytes)
//             src_addr    (7 bytes)
//             digi_addrs  (0..8 * 7 bytes)
//             control     0x03  (UI frame)
//             pid         0xF0  (no L3 protocol)
//             info        APRS position payload
//
//           Address byte encoding: each of the 6 callsign chars is
//           shifted left by 1 bit. The 7th byte is the SSID byte:
//             bit 7   = C-bit (always 1 in most modern usage)
//             bit 6-5 = reserved (11)
//             bit 4-1 = SSID (0..15)
//             bit 0   = last-address bit (1 = end of addr chain)
//           So SSID byte value = 0xE0 | (ssid << 1) | last.
//           (Note some references use 0x60 without the C-bit set;
//           either works for APRS, but 0xE0 is more common today.)
//
//           KISS framing wraps the AX.25 bytes with:
//             FEND (0xC0) — start
//             frame-type byte 0x00 (data on port 0)
//             AX.25 bytes with byte stuffing:
//               0xC0 -> 0xDB 0xDC (FESC TFEND)
//               0xDB -> 0xDB 0xDD (FESC TFESC)
//             FEND (0xC0) — end
//

#include "KissTx.h"
#include "AprsFormat.h"
#include <QDateTime>
#include <QStringList>
#include <QtGlobal>
#include <cmath>

static const quint8 FEND  = 0xC0;
static const quint8 FESC  = 0xDB;
static const quint8 TFEND = 0xDC;
static const quint8 TFESC = 0xDD;

KissTx::KissTx(QObject *parent) : QObject(parent)
{
    m_sock = new QTcpSocket(this);
    connect(m_sock, &QTcpSocket::connected,     this, &KissTx::onConnected);
    connect(m_sock, &QTcpSocket::disconnected,  this, &KissTx::onDisconnected);
    connect(m_sock, &QTcpSocket::errorOccurred, this, &KissTx::onSocketError);
    connect(m_sock, &QTcpSocket::readyRead,     this, &KissTx::onReadyRead);

    m_retryTimer = new QTimer(this);
    m_retryTimer->setInterval(5000);
    connect(m_retryTimer, &QTimer::timeout, this, &KissTx::retryConnect);
    m_retryTimer->start();

    // The first connection is made AFTER the owner has had the chance to say
    // which TNC this is (setEndpoint). Connecting here, at once, dialled the
    // default 127.0.0.1:8001 first - and when another radio's Direwolf was
    // listening there, the beacons were transmitted on THAT radio.
    QTimer::singleShot(0, this, &KissTx::retryConnect);
}

void KissTx::setEndpoint(const QString &host, quint16 port)
{
    if (host == m_host && port == m_port) return;
    m_host = host; m_port = port;
    // Never stay on, or keep dialling, the previous TNC: drop it and go to
    // the one named now.
    m_sock->abort();
    m_rxBuf.clear();
    retryConnect();
}

bool KissTx::isConnected() const
{
    return m_sock->state() == QTcpSocket::ConnectedState;
}

void KissTx::setStatus(const QString &s)
{
    if (m_status == s) return;
    m_status = s;
    emit statusChanged(s);
}

void KissTx::retryConnect()
{
    if (m_sock->state() == QTcpSocket::ConnectedState) return;
    if (m_sock->state() != QTcpSocket::UnconnectedState) m_sock->abort();
    m_sock->connectToHost(m_host, m_port);
}

void KissTx::onConnected()    { setStatus("KISS connected"); }
void KissTx::onDisconnected()
{
    // What was half received belongs to the link that just ended: kept, its
    // left-over frame marker shifted the pairing and RF receive went deaf.
    m_rxBuf.clear();
    setStatus("KISS disconnected — will retry");
}
void KissTx::onSocketError()  { setStatus(QString("KISS: %1").arg(m_sock->errorString())); }

QByteArray KissTx::encodeCall(const QString &callSsid, bool lastAddr,
                               quint8 ssidBase)
{
    // Split "VA2OPS-1" into ("VA2OPS", 1). SSID 0 if omitted.
    QString base = callSsid;
    int ssid = 0;
    int dash = callSsid.indexOf('-');
    if (dash >= 0) {
        base = callSsid.left(dash);
        ssid = callSsid.mid(dash + 1).toInt();
    }
    base = base.toUpper();
    if (base.size() > 6) base = base.left(6);
    while (base.size() < 6) base.append(' ');
    if (ssid < 0)  ssid = 0;
    if (ssid > 15) ssid = 15;

    QByteArray out;
    out.reserve(7);
    for (int i = 0; i < 6; ++i) {
        out.append(static_cast<char>(static_cast<quint8>(base.at(i).toLatin1()) << 1));
    }
    // SSID byte: <base> | (ssid << 1) | last
    quint8 s = ssidBase | static_cast<quint8>(ssid << 1) | (lastAddr ? 0x01 : 0x00);
    out.append(static_cast<char>(s));
    return out;
}

QByteArray KissTx::buildUiFrame(const QString &srcSsid,
                                const QString &digiPath,
                                const QByteArray &info)
{
    // Split digi path into a list. Empty entries filtered. Max 8 hops
    // per AX.25 spec.
    QStringList digis;
    for (const QString &s : digiPath.split(',', Qt::SkipEmptyParts)) {
        QString t = s.trimmed();
        if (!t.isEmpty()) digis << t;
    }
    while (digis.size() > 8) digis.removeLast();

    QByteArray frame;
    // dest — APRS software addresses. Not last if we have src/digis after.
    frame.append(encodeCall("APRS", false));
    // src — LAST only if no digis follow
    frame.append(encodeCall(srcSsid, digis.isEmpty()));
    for (int i = 0; i < digis.size(); ++i) {
        bool last = (i == digis.size() - 1);
        // 0x60: the "has been repeated" bit is CLEAR on a path we send. With
        // it set (the old 0xE0) every digipeater took the hop as already
        // used, and our packets were never repeated.
        frame.append(encodeCall(digis[i], last, 0x60));
    }
    // Control + PID
    frame.append(static_cast<char>(0x03));  // UI
    frame.append(static_cast<char>(0xF0));  // no L3 protocol
    // Info: caller's payload verbatim
    frame.append(info);
    return frame;
}

QByteArray KissTx::buildUiFrame(double lat, double lon,
                                const QString &srcSsid,
                                const QString &digiPath,
                                QChar symTable, QChar symCode,
                                const QString &comment)
{
    QString info = AprsFormat::positionInfo(lat, lon, symTable, symCode, comment);
    return buildUiFrame(srcSsid, digiPath, AprsFormat::textToWire(info));
}

QByteArray KissTx::kissWrap(const QByteArray &ax25)
{
    QByteArray out;
    out.reserve(ax25.size() + 8);
    out.append(static_cast<char>(FEND));
    out.append(static_cast<char>(0x00));  // frame type 0 = data on port 0
    for (char c : ax25) {
        quint8 b = static_cast<quint8>(c);
        if (b == FEND) {
            out.append(static_cast<char>(FESC));
            out.append(static_cast<char>(TFEND));
        } else if (b == FESC) {
            out.append(static_cast<char>(FESC));
            out.append(static_cast<char>(TFESC));
        } else {
            out.append(c);
        }
    }
    out.append(static_cast<char>(FEND));
    return out;
}

bool KissTx::sendPositionBeacon(double lat, double lon,
                                const QString &ssidCall,
                                const QString &digiPath,
                                QChar symTable, QChar symCode,
                                const QString &comment)
{
    if (!isConnected()) {
        setStatus("KISS not connected — beacon skipped");
        // Kick a reconnect so next beacon has a chance
        retryConnect();
        return false;
    }
    QByteArray ax25 = buildUiFrame(lat, lon, ssidCall, digiPath,
                                    symTable, symCode, comment);
    QByteArray wire = kissWrap(ax25);
    qint64 n = m_sock->write(wire);
    if (n <= 0) {
        setStatus(QString("KISS write failed: %1").arg(m_sock->errorString()));
        return false;
    }
    m_sock->flush();
    emit beaconSent(static_cast<int>(n));
    return true;
}

bool KissTx::sendInfo(const QString &fromSsidCall,
                      const QString &digiPath,
                      const QString &info)
{
    {
        QString why;
        if (!AprsFormat::callsignOk(fromSsidCall, &why)) {
            setStatus("NOT sent: " + why + " — set your callsign first");
            return false;
        }
    }
    if (!isConnected()) {
        setStatus("KISS not connected — packet skipped");
        retryConnect();
        return false;
    }
    QByteArray ax25 = buildUiFrame(fromSsidCall, digiPath, AprsFormat::textToWire(info));
    QByteArray wire = kissWrap(ax25);
    qint64 n = m_sock->write(wire);
    if (n <= 0) {
        setStatus(QString("KISS write failed: %1").arg(m_sock->errorString()));
        return false;
    }
    m_sock->flush();
    emit beaconSent(static_cast<int>(n));
    return true;
}

// ── Receive path ──────────────────────────────────────────────────────
//
// Direwolf sends every AX.25 frame it decodes back over the same KISS
// TCP socket, framed the same way we write. We buffer incoming bytes,
// carve out FEND-delimited frames, unstuff, decode the AX.25 header,
// and emit frameReceived so MessageTracker can look for :ack payloads.
//
void KissTx::onReadyRead()
{
    m_rxBuf.append(m_sock->readAll());
    // Keep pulling frames until buffer no longer contains a complete one.
    while (tryExtractFrame()) { /* loop */ }
}

bool KissTx::tryExtractFrame()
{
    // Find start FEND
    int s = m_rxBuf.indexOf(static_cast<char>(FEND));
    if (s < 0) { m_rxBuf.clear(); return false; }
    // Find end FEND (must be AFTER at least one byte of content)
    int e = m_rxBuf.indexOf(static_cast<char>(FEND), s + 1);
    if (e < 0) {
        // No complete frame yet; keep the tail (from s onward).
        if (s > 0) m_rxBuf.remove(0, s);
        return false;
    }
    // Extract [FEND ... FEND]. Body is between the two FENDs. The CLOSING
    // marker is left in the buffer: it also opens the next frame. (Removing
    // it paired the markers wrongly after one stray marker, and every later
    // frame was read as empty.)
    QByteArray body = m_rxBuf.mid(s + 1, e - s - 1);
    m_rxBuf.remove(0, e);
    // First byte is KISS frame-type. Only type 0 (data) matters here.
    if (body.isEmpty()) return true;
    quint8 ftype = static_cast<quint8>(body.at(0));
    if ((ftype & 0x0F) != 0x00) return true;   // skip non-data (e.g. TXDELAY set)
    body.remove(0, 1);
    // Unstuff: 0xDB 0xDC → 0xC0; 0xDB 0xDD → 0xDB
    QByteArray ax25;
    ax25.reserve(body.size());
    for (int i = 0; i < body.size(); ++i) {
        quint8 b = static_cast<quint8>(body.at(i));
        if (b == FESC && i + 1 < body.size()) {
            quint8 nx = static_cast<quint8>(body.at(i + 1));
            if      (nx == TFEND) { ax25.append(static_cast<char>(FEND)); ++i; }
            else if (nx == TFESC) { ax25.append(static_cast<char>(FESC)); ++i; }
            else                  { ax25.append(static_cast<char>(b)); }
        } else {
            ax25.append(static_cast<char>(b));
        }
    }
    processAx25(ax25);
    return true;
}

QString KissTx::decodeCall(const QByteArray &addr, bool *lastAddr)
{
    if (addr.size() != 7) { if (lastAddr) *lastAddr = true; return QString(); }
    QString base;
    for (int i = 0; i < 6; ++i) {
        char c = static_cast<char>(static_cast<quint8>(addr.at(i)) >> 1);
        if (c > ' ' && c < 0x7F) base.append(c);
    }
    quint8 ssidByte = static_cast<quint8>(addr.at(6));
    int    ssid    = (ssidByte >> 1) & 0x0F;
    if (lastAddr) *lastAddr = (ssidByte & 0x01) != 0;
    return ssid ? QString("%1-%2").arg(base).arg(ssid) : base;
}

void KissTx::processAx25(const QByteArray &ax25)
{
    // AX.25 UI frame minimum: 7 (dest) + 7 (src) + 1 (ctrl) + 1 (pid) = 16
    if (ax25.size() < 16) return;
    bool last = false;
    QString dest = decodeCall(ax25.mid(0, 7), &last);
    if (dest.isEmpty()) return;
    int off = 7;
    QString src = decodeCall(ax25.mid(off, 7), &last);
    if (src.isEmpty()) return;
    off += 7;
    // Collect digi addresses (up to 8 * 7 bytes). Mark hops that have already
    // been repeated (H-bit, 0x80 of the SSID byte) with a trailing '*' so the
    // i-gate can forward a correct path and honour used/NOGATE semantics.
    QStringList digis;
    int hops = 0;
    while (!last && hops < 8 && off + 7 <= ax25.size()) {
        const QByteArray blk = ax25.mid(off, 7);
        const QString call = decodeCall(blk, &last);
        const bool used = (static_cast<quint8>(blk.at(6)) & 0x80) != 0;
        if (!call.isEmpty()) digis << (used ? call + "*" : call);
        off += 7;
        ++hops;
    }
    // Now control + PID + info
    if (off + 2 > ax25.size()) return;
    quint8 ctrl = static_cast<quint8>(ax25.at(off));
    quint8 pid  = static_cast<quint8>(ax25.at(off + 1));
    if (ctrl != 0x03) return;   // only UI frames
    if (pid  != 0xF0) return;   // only "no L3" (APRS)
    QByteArray info = ax25.mid(off + 2);
    const QString infoStr = AprsFormat::textFromWire(info);
    const QString path = digis.join(',');
    emit packetReceived(src, dest, path, infoStr);
    emit frameReceived(src, dest, infoStr);
}

bool KissTx::sendMessage(const QString &fromSsidCall,
                         const QString &toCall,
                         const QString &digiPath,
                         const QString &text,
                         const QString &msgNo)
{
    {
        QString why;
        if (!AprsFormat::callsignOk(fromSsidCall, &why)) {
            setStatus("NOT sent: " + why + " — set your callsign first");
            return false;
        }
    }
    if (!isConnected()) {
        setStatus("KISS not connected — message skipped");
        retryConnect();
        return false;
    }
    // APRS message payload: :ADDRESSEE:text{msgno  (built by the shared helper
    // so an RF message and an APRS-IS message carry identical bytes).
    QString info = AprsFormat::messageInfo(toCall, text, msgNo);

    QByteArray ax25 = buildUiFrame(fromSsidCall, digiPath, AprsFormat::textToWire(info));
    QByteArray wire = kissWrap(ax25);
    qint64 n = m_sock->write(wire);
    if (n <= 0) {
        setStatus(QString("KISS write failed: %1").arg(m_sock->errorString()));
        return false;
    }
    m_sock->flush();
    emit beaconSent(static_cast<int>(n));   // reuse the "something went out" signal
    return true;
}
