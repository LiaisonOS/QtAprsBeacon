//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : APRS text-message compose + ACK-status dialog. Touch-sized
//           for use in a car or on foot. Live-updates when the recipient
//           replies with an APRS ack payload (via MessageTracker).
//

#pragma once

#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QListWidget>
#include "BeaconConfig.h"
#include "TransportHub.h"
#include "MessageTracker.h"

class MessageDialog : public QDialog
{
    Q_OBJECT
public:
    MessageDialog(BeaconConfig *cfg, TransportHub *tx, MessageTracker *tracker,
                  QWidget *parent = nullptr);

private slots:
    void onSendClicked();
    void onTextChanged(const QString &t);
    void onTrackerChanged();
    void onAckReceived(const QString &to, const QString &id);

private:
    void refreshHistory();

    BeaconConfig   *m_cfg;
    TransportHub   *m_tx;
    MessageTracker *m_tracker;

    QLineEdit      *m_toEdit;
    QLineEdit      *m_textEdit;
    QLineEdit      *m_msgIdEdit;
    QLabel         *m_countLbl;
    QLabel         *m_statusLbl;
    QPushButton    *m_sendBtn;
    QListWidget    *m_history;

    // Track the last-sent id/to so the ACK status line can highlight it
    // when a matching ack arrives.
    QString         m_lastSentTo;
    QString         m_lastSentId;
};
