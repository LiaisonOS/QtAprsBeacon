//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : QtAprsBeacon main window — settings + live status + Start/Stop.
//

#pragma once

#include <QMainWindow>
#include <QLineEdit>
#include <QSpinBox>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QListWidget>
#include <QTabWidget>
#include <QTimer>
#include "BeaconConfig.h"
#include "GpsClient.h"
#include "KissTx.h"
#include "BeaconEngine.h"
#include "MessageTracker.h"

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(bool touch = false, QWidget *parent = nullptr);

private slots:
    void onStartStopClicked();
    void onPosModeToggled();
    void onManualSetClicked();
    void onSendMessage();          // desktop: opens modal dialog
    void onInlineSendClicked();    // touch: sends from inline form
    void onInlineTextChanged(const QString &t);
    void onTrackerChanged();
    void onAckReceived(const QString &to, const QString &id);
    void onLockScreen();           // touch: fire xflock4 / loginctl
    void refreshLive();

private:
    bool             m_touch;
    BeaconConfig    *m_cfg;
    GpsClient       *m_gps;
    KissTx          *m_tx;
    MessageTracker  *m_msgTracker;
    BeaconEngine    *m_engine;

    // Inline message compose widgets — only created / shown in touch mode.
    QLineEdit       *m_msgTo         = nullptr;
    QLineEdit       *m_msgText       = nullptr;
    QLineEdit       *m_msgId         = nullptr;
    QLabel          *m_msgCount      = nullptr;
    QLabel          *m_msgStatus     = nullptr;
    QPushButton     *m_msgSendBtn    = nullptr;
    QListWidget     *m_msgHistory    = nullptr;
    QString          m_lastMsgSentTo;
    QString          m_lastMsgSentId;

    QLineEdit     *m_ssidEdit;
    QLineEdit     *m_pathEdit;
    QLineEdit     *m_commentEdit;
    QSpinBox      *m_distSpin;
    QComboBox     *m_symbolBox;

    QRadioButton  *m_posGpsBtn;
    QRadioButton  *m_posManualBtn;
    QLineEdit     *m_manualEdit;
    QPushButton   *m_manualSetBtn;
    QLabel        *m_manualParsedLbl;

    QLabel        *m_gpsLbl;
    QLabel        *m_lastTxLbl;
    QLabel        *m_sinceLbl;
    QLabel        *m_kissLbl;
    QLabel        *m_countLbl;
    QPushButton   *m_startBtn;
    QTimer        *m_uiTick;
};
