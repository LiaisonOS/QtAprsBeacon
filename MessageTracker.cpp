//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : MessageTracker — implementation.
//

#include "AprsFormat.h"
#include "MessageTracker.h"
#include <QRegularExpression>

MessageTracker::MessageTracker(TransportHub *tx, BeaconConfig *cfg, QObject *parent)
    : QObject(parent), m_tx(tx), m_cfg(cfg)
{
    connect(m_tx, &TransportHub::frameReceived,
            this, &MessageTracker::onFrameReceived);
}

QList<RecvMessage> MessageTracker::recentReceived(int max) const
{
    if (max <= 0 || max >= m_recv.size()) return m_recv;
    return m_recv.mid(0, max);
}

bool MessageTracker::parseMessageForUs(const QString &info,
                                       QString *text, QString *id) const
{
    // APRS message payload:  :ADDRESSEE:text{id
    // ADDRESSEE is 9 chars, space-padded. We match if addressee equals
    // our SSID (also padded to 9). We DO NOT accept ack payloads here
    // — those are filtered by the caller before this is reached.
    static const QRegularExpression rx(
        R"(^:([A-Z0-9\- ]{9}):([^{]*)(?:\{([A-Za-z0-9]{1,5})(?:\}[A-Za-z0-9]{0,2})?)?\s*$)");
    // (after the message number some programs add a closing brace and up to
    // two reply-ack characters - {AB} or {AB}CD - and a carriage return may
    // end the line: all accepted now. Requiring the text to end right after
    // the number dropped those messages without a trace.)
    auto m = rx.match(info);
    if (!m.hasMatch()) return false;
    QString addr = m.captured(1).trimmed();
    QString body = m.captured(2);
    QString msgid = m.captured(3);
    QString mycall = m_cfg->ssid().trimmed().toUpper();
    if (addr.compare(mycall, Qt::CaseInsensitive) != 0) return false;
    *text = body;
    *id   = msgid;
    return true;
}

void MessageTracker::recordSent(const QString &from, const QString &to,
                                const QString &id, const QString &text)
{
    SentMessage m;
    m.from = from.trimmed().toUpper();
    m.to   = to.trimmed().toUpper();
    m.id   = id.trimmed();
    m.text = text;
    m.sentAt = QDateTime::currentDateTime();
    m_sent.prepend(m);
    while (m_sent.size() > 100) m_sent.removeLast();
    emit listChanged();
}

QList<SentMessage> MessageTracker::recent(int max) const
{
    if (max <= 0 || max >= m_sent.size()) return m_sent;
    return m_sent.mid(0, max);
}

bool MessageTracker::parseAckPayload(const QString &info,
                                     QString *targetCall, QString *id)
{
    // APRS message ACK payload:
    //   :ADDRESSEE:ackNNNNN
    // where ADDRESSEE is exactly 9 chars (space-padded to the right).
    // We accept 1-5 char message ids. Case-insensitive on "ack".
    static const QRegularExpression rx(
        R"(^:([A-Z0-9\- ]{9}):ack([A-Za-z0-9]{1,5})\s*$)");
    auto m = rx.match(info);
    if (!m.hasMatch()) return false;
    *targetCall = m.captured(1).trimmed();
    *id         = m.captured(2);
    return true;
}

void MessageTracker::onFrameReceived(const QString &srcIn, const QString &dest,
                                     const QString &infoIn)
{
    (void) dest;
    // A reply or an ACK relayed by an i-gate comes wrapped as a third-party
    // packet:  }SENDER>DEST,path:the real text . The real sender and text are
    // inside - without unwrapping, a message to an internet station stayed on
    // "waiting" for ever.
    QString src = srcIn, info = infoIn;
    if (info.startsWith('}')) {
        QString s2, d2, p2, i2;
        if (AprsFormat::parseTnc2(info.mid(1), &s2, &d2, &p2, &i2) && !s2.isEmpty() && !i2.isEmpty()) {
            src = s2; info = i2;
        }
    }

    // ── ACK for one of our sent messages? ─────────────────────────────
    QString ackTo, ackId;
    if (parseAckPayload(info, &ackTo, &ackId)
        && !ackTo.isEmpty() && !ackId.isEmpty()) {
        for (auto &m : m_sent) {
            if (m.acked) continue;
            if (m.from.compare(ackTo, Qt::CaseInsensitive) != 0) continue;
            if (m.id != ackId) continue;
            m.acked   = true;
            m.ackedAt = QDateTime::currentDateTime();
            m.ackedBy = src;
            emit ackReceived(m.to, m.id);
            emit listChanged();
            return;
        }
        // ACK for a message we didn't send — ignore.
        return;
    }

    // ── Plain APRS message addressed to us? ───────────────────────────
    QString text, msgid;
    if (parseMessageForUs(info, &text, &msgid)) {
        const QString from = src.trimmed().toUpper();
        // A numbered message is ACKNOWLEDGED - every time it arrives, so the
        // sender stops retrying - and shown ONCE (digipeated copies, or RF and
        // internet both on, used to fill several rows).
        if (!msgid.isEmpty()) {
            m_tx->sendMessage(m_cfg->ssid(), from, m_cfg->digiPath(), "ack" + msgid, QString());
            for (const RecvMessage &old : m_recv)
                if (old.from == from && old.id == msgid && old.at.secsTo(QDateTime::currentDateTime()) < 3600)
                    return;
        }
        RecvMessage r;
        r.from = src.trimmed().toUpper();
        r.id   = msgid;
        r.text = text;
        r.at   = QDateTime::currentDateTime();
        m_recv.prepend(r);
        while (m_recv.size() > 100) m_recv.removeLast();
        emit messageReceived(r.from, r.id, r.text);
        emit listChanged();
    }
}
