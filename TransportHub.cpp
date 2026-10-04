//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : TransportHub — implementation.
//

#include "TransportHub.h"
#include "BeaconConfig.h"
#include "KissTx.h"
#include "AprsIsClient.h"
#include "AprsFormat.h"

// "RF+IS" / "RF" / "IS" / "not sent" — which transports accepted a frame.
static QString destsTag(bool rfOk, bool isOk)
{
    if (rfOk && isOk) return "RF+IS";
    if (rfOk) return "RF";
    if (isOk) return "IS";
    return "not sent";
}

TransportHub::TransportHub(BeaconConfig *cfg, KissTx *rf, AprsIsClient *is,
                           QObject *parent)
    : QObject(parent)
    , m_cfg(cfg)
    , m_rf(rf)
    , m_is(is)
{
    // Merge both inbound streams into one for MessageTracker.
    connect(m_rf, &KissTx::frameReceived,       this, &TransportHub::frameReceived);
    connect(m_is, &AprsIsClient::frameReceived, this, &TransportHub::frameReceived);
    // Bubble connection-status changes up so the UI can refresh both labels.
    connect(m_rf, &KissTx::statusChanged,       this, &TransportHub::statusChanged);
    connect(m_is, &AprsIsClient::statusChanged, this, &TransportHub::statusChanged);
}

bool TransportHub::sendPositionBeacon(double lat, double lon,
                                      const QString &ssidCall,
                                      const QString &digiPath,
                                      QChar symTable, QChar symCode,
                                      const QString &comment)
{
    bool rfOk = false, isOk = false;
    if (m_cfg->rfEnabled())
        rfOk = m_rf->sendPositionBeacon(lat, lon, ssidCall, digiPath,
                                        symTable, symCode, comment);
    if (m_cfg->aprsisEnabled())
        isOk = m_is->sendPositionBeacon(lat, lon, ssidCall, digiPath,
                                        symTable, symCode, comment);
    emit txLogged(QString("beacon  %1  [%2]")
                      .arg(AprsFormat::positionInfo(lat, lon, symTable, symCode, comment),
                           destsTag(rfOk, isOk)));
    return rfOk || isOk;
}

bool TransportHub::sendMessage(const QString &fromSsidCall,
                               const QString &toCall,
                               const QString &digiPath,
                               const QString &text,
                               const QString &msgNo)
{
    bool rfOk = false, isOk = false;
    if (m_cfg->rfEnabled())
        rfOk = m_rf->sendMessage(fromSsidCall, toCall, digiPath, text, msgNo);
    if (m_cfg->aprsisEnabled())
        isOk = m_is->sendMessage(fromSsidCall, toCall, digiPath, text, msgNo);
    emit txLogged(QString("msg→%1  %2  [%3]")
                      .arg(toCall.trimmed().toUpper(),
                           AprsFormat::messageInfo(toCall, text, msgNo),
                           destsTag(rfOk, isOk)));
    return rfOk || isOk;
}
