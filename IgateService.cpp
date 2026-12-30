//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : IgateService — implementation.
//

#include "IgateService.h"
#include "AprsFormat.h"
#include "BeaconConfig.h"
#include "KissTx.h"
#include "AprsIsClient.h"

static const int DEDUP_SECS = 30;

IgateService::IgateService(BeaconConfig *cfg, KissTx *rf, AprsIsClient *is,
                           QObject *parent)
    : QObject(parent)
    , m_cfg(cfg)
    , m_rf(rf)
    , m_is(is)
{
    connect(m_rf, &KissTx::packetReceived,       this, &IgateService::onRfPacket);
    connect(m_is, &AprsIsClient::packetReceived, this, &IgateService::onIsPacket);
}

QString IgateService::myCall() const
{
    return m_cfg->ssid().trimmed().toUpper();
}

bool IgateService::heardOnRf(const QString &call) const
{
    auto it = m_heardRf.constFind(call.toUpper());
    if (it == m_heardRf.constEnd()) return false;
    const int winSec = m_cfg->igateHeardMinutes() * 60;
    return it.value().secsTo(QDateTime::currentDateTime()) <= winSec;
}

int IgateService::heardLocalCount() const
{
    const QDateTime now = QDateTime::currentDateTime();
    const int winSec = m_cfg->igateHeardMinutes() * 60;
    int n = 0;
    for (auto it = m_heardRf.constBegin(); it != m_heardRf.constEnd(); ++it)
        if (it.value().secsTo(now) <= winSec) ++n;
    return n;
}

bool IgateService::seenRecently(const QString &key)
{
    const QDateTime now = QDateTime::currentDateTime();
    // Prune stale entries so the map can't grow unbounded.
    for (auto it = m_dedup.begin(); it != m_dedup.end(); ) {
        if (it.value().secsTo(now) > DEDUP_SECS) it = m_dedup.erase(it);
        else ++it;
    }
    auto found = m_dedup.constFind(key);
    if (found != m_dedup.constEnd()) return true;  // duplicate within window
    m_dedup.insert(key, now);
    return false;
}

// ── RF → IS ─────────────────────────────────────────────────────────────────
void IgateService::onRfPacket(const QString &src, const QString &dest,
                              const QString &path, const QString &info)
{
    // Always remember who we heard on RF — this feeds the TX-gate's
    // "recently heard local" test (and the UI's heard-local count).
    if (!src.isEmpty()) {
        m_heardRf.insert(src.toUpper(), QDateTime::currentDateTime());
        emit activity();
    }

    if (!m_cfg->igateEnabled()) return;
    if (!m_is->canSend())       return;      // connected AND verified: else the server drops it
    if (src.compare(myCall(), Qt::CaseInsensitive) == 0) return;  // not our own
    if (AprsFormat::isThirdParty(info)) return;                   // no 3rd-party
    // Honour gating exclusions.
    if (AprsFormat::pathContainsAny(path,
            {"TCPIP", "TCPXX", "NOGATE", "RFONLY"})) return;
    if (seenRecently(src + ">" + info)) return;

    // Build the qAR-forwarded line: SRC>DEST,<heard-path>,qAR,MYCALL:info
    QString gpath = "qAR," + myCall();
    if (!path.isEmpty()) gpath = path + "," + gpath;
    // What goes to the internet is ONE line. A line break inside the heard
    // text would start a second line there - a packet under any callsign,
    // sent with OUR login. The text is cut at the first line break.
    QString safe = info;
    for (int i = 0; i < safe.size(); ++i)
        if (safe.at(i) == '\r' || safe.at(i) == '\n') { safe.truncate(i); break; }
    safe.remove(QChar(0));
    if (safe.isEmpty()) return;
    const QString line = AprsFormat::buildTnc2(src, dest, gpath, safe);
    if (m_is->sendRaw(line)) {
        ++m_gatedUp;
        emit logged("GATE RF->IS  " + line);
        emit activity();
    }
}

// ── IS → RF ─────────────────────────────────────────────────────────────────
void IgateService::onIsPacket(const QString &src, const QString &dest,
                              const QString &path, const QString &info)
{
    if (!m_cfg->igateEnabled() || !m_cfg->igateTxEnabled()) return;
    // Packets marked not to be gated to RF are held back.
    if (AprsFormat::pathContainsAny(path, {"TCPXX", "NOGATE", "RFONLY"})) return;
    // A sender who is himself heard here on RF needs no gate: his message is
    // already on the air locally.
    if (heardOnRf(src)) return;

    // Only messages/ACKs are eligible for gating to RF.
    const QString addressee = AprsFormat::messageAddressee(info);
    if (addressee.isEmpty()) return;
    if (AprsFormat::isThirdParty(info)) return;

    // Never gate our own packets, nor a message addressed to us (that's for
    // MessageTracker to surface, not for RF).
    if (src.compare(myCall(), Qt::CaseInsensitive) == 0) return;
    if (addressee.compare(myCall(), Qt::CaseInsensitive) == 0) return;

    // The flood guard: only gate to RF if the addressee was recently heard here.
    if (!heardOnRf(addressee)) return;

    if (!m_cfg->rfEnabled() || !m_rf->isConnected()) return;
    if (seenRecently("IS:" + src + ">" + info)) return;

    // Third-party format: MYCALL>APRS,<pathToRf>:}SRC>DEST,TCPIP,MYCALL*:info
    const QString inner = AprsFormat::buildTnc2(src, dest,
                              "TCPIP," + myCall() + "*", info);
    const QString tpInfo = "}" + inner;
    if (m_rf->sendInfo(myCall(), m_cfg->igatePathToRf(), tpInfo)) {
        ++m_gatedDown;
        emit logged(QString("GATE IS->RF  %1 -> %2  %3").arg(src, addressee, info));
        emit activity();
    }
}
