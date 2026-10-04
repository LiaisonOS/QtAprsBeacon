//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : The i-gate bridge between RF (KissTx) and the internet
//           (AprsIsClient). Two directions, both governed by APRS etiquette:
//
//   RX-igate (RF → IS): every packet Direwolf decodes is forwarded up to
//     APRS-IS with a qAR construct — EXCEPT packets marked TCPIP/TCPXX/
//     NOGATE/RFONLY, third-party ('}') packets, our own transmissions, and
//     duplicates seen within 30 s.
//
//   TX-igate (IS → RF): an APRS-IS *message* (or ACK) is gated DOWN to RF only
//     when its addressee is a station we've heard on RF within the heard-window
//     — otherwise we'd flood the local channel with internet traffic. Sent as a
//     third-party packet. OFF by default (igate_tx_enabled).
//
//           This class handles OTHER stations' traffic; the operator's own
//           beacons/messages go through TransportHub.
//

#pragma once

#include <QObject>
#include <QHash>
#include <QDateTime>
#include <QString>

class BeaconConfig;
class KissTx;
class AprsIsClient;

class IgateService : public QObject
{
    Q_OBJECT
public:
    IgateService(BeaconConfig *cfg, KissTx *rf, AprsIsClient *is,
                 QObject *parent = nullptr);

    int gatedUp() const   { return m_gatedUp; }   // RF → IS count
    int gatedDown() const { return m_gatedDown; } // IS → RF count
    int heardLocalCount() const;                  // stations heard on RF in-window

signals:
    void activity();   // a counter or the heard table changed — UI may refresh
    void logged(const QString &line);   // a gate event with content, for the Monitor

private slots:
    void onRfPacket(const QString &src, const QString &dest,
                    const QString &path, const QString &info);
    void onIsPacket(const QString &src, const QString &dest,
                    const QString &path, const QString &info);

private:
    QString myCall() const;
    bool    heardOnRf(const QString &call) const;   // within heard-window
    bool    seenRecently(const QString &key);       // 30 s dedup (records key)

    BeaconConfig *m_cfg;
    KissTx       *m_rf;
    AprsIsClient *m_is;

    QHash<QString, QDateTime> m_heardRf;   // CALL-SSID → last heard on RF
    QHash<QString, QDateTime> m_dedup;     // packet key → last gated
    int m_gatedUp   = 0;
    int m_gatedDown = 0;
};
