//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : Fan-out for THIS station's own traffic. Owns the two transports
//           (RF = KissTx, internet = AprsIsClient) and sends the operator's
//           beacons/messages over every transport that is enabled + connected,
//           so "both at once" gives redundancy. Presents the same send surface
//           KissTx used to, so BeaconEngine / MessageDialog / MessageTracker
//           barely change. Inbound frames from either transport are merged into
//           one frameReceived stream for MessageTracker.
//
//           NOTE: this handles the operator's OWN packets. Relaying OTHER
//           stations' packets (the i-gate) lives in IgateService.
//

#pragma once

#include <QObject>
#include <QString>

class BeaconConfig;
class KissTx;
class AprsIsClient;

class TransportHub : public QObject
{
    Q_OBJECT
public:
    TransportHub(BeaconConfig *cfg, KissTx *rf, AprsIsClient *is,
                 QObject *parent = nullptr);

    // Fan out to every enabled + connected transport. Returns true if at
    // least one transport accepted the frame.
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

    KissTx       *rf() const { return m_rf; }
    AprsIsClient *is() const { return m_is; }

signals:
    // Merged inbound stream (RF + internet) for MessageTracker.
    void frameReceived(const QString &src, const QString &dest,
                       const QString &info);
    // Any transport's connection status changed — UI should refresh.
    void statusChanged();
    // Human-readable line describing something we just transmitted (for the
    // Monitor tab). Includes which transports accepted it.
    void txLogged(const QString &line);

private:
    BeaconConfig *m_cfg;
    KissTx       *m_rf;
    AprsIsClient *m_is;
};
