//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : Tracks outgoing APRS messages awaiting ACK. Subscribes to
//           KissTx::frameReceived; when an inbound frame from CALL-X
//           addressed to MYCALL has info ":MYCALL   :ackNNNNN", we mark
//           the matching sent-message as ACKed and emit ackReceived so
//           any open MessageDialog can live-update.
//
//           No retry logic — operator's spec is fire-and-forget. If they
//           want to retry, they open the dialog and re-send.
//

#pragma once

#include <QObject>
#include <QString>
#include <QDateTime>
#include <QList>
#include "TransportHub.h"
#include "BeaconConfig.h"

struct SentMessage {
    QString    from;     // our SSID, e.g. "VA2OPS-2"
    QString    to;       // recipient, e.g. "VE2ABC-1"
    QString    id;       // "1", "42", …  (empty = no ACK expected)
    QString    text;     // for display
    QDateTime  sentAt;
    bool       acked = false;
    QDateTime  ackedAt;
    QString    ackedBy;  // may differ from `to` (some clients ACK from bare call)
};

struct RecvMessage {
    QString    from;     // sender, e.g. "VE2ABC-1"
    QString    id;       // may be empty (no msg-id sent)
    QString    text;
    QDateTime  at;
};

class MessageTracker : public QObject
{
    Q_OBJECT
public:
    // Constructor takes cfg so we can filter inbound messages addressed
    // to our own SSID (:MYCALL   :text{id) rather than displaying every
    // APRS message on the channel.
    MessageTracker(TransportHub *tx, BeaconConfig *cfg, QObject *parent = nullptr);

    // Called by MessageDialog right after a successful KissTx::sendMessage.
    // Adds the message to the pending list.
    void recordSent(const QString &from, const QString &to,
                    const QString &id, const QString &text);

    // Read-only accessors for UI — most recent first.
    QList<SentMessage> recent(int max = 10) const;
    QList<RecvMessage> recentReceived(int max = 10) const;

signals:
    void ackReceived(const QString &to, const QString &id);
    void messageReceived(const QString &from, const QString &id,
                         const QString &text);
    void listChanged();   // fired on any record/ack/receive — UI refreshes

private slots:
    void onFrameReceived(const QString &src, const QString &dest,
                         const QString &info);

private:
    static bool parseAckPayload(const QString &info,
                                QString *targetCall, QString *id);
    // Try to parse info as an APRS message payload addressed to us.
    // Format:  :ADDRESSEE:text{id       (id optional)
    // Returns true iff addressee matches m_cfg->ssid() (padded).
    bool parseMessageForUs(const QString &info,
                           QString *text, QString *id) const;

    TransportHub      *m_tx;
    BeaconConfig      *m_cfg;
    QList<SentMessage> m_sent;    // capped to 100 entries
    QList<RecvMessage> m_recv;    // capped to 100 entries
};
