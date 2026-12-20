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
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QTimer>
#include "BeaconConfig.h"
#include "GpsClient.h"
#include "KissTx.h"
#include "AprsIsClient.h"
#include "TransportHub.h"
#include "IgateService.h"
#include "BeaconEngine.h"
#include "MessageTracker.h"

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(bool touch = false,
                        const QString &kissHost = "127.0.0.1",
                        quint16 kissPort = 8001,
                        QWidget *parent = nullptr);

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
    void appendMonitor(const QString &line);   // add a timestamped line to the Monitor tab

private:
    bool             m_touch;
    BeaconConfig    *m_cfg;
    GpsClient       *m_gps;
    KissTx          *m_rf;      // RF transport (Direwolf/KISS)
    AprsIsClient    *m_is;      // internet transport (APRS-IS)
    TransportHub    *m_hub;     // fan-out for our own traffic
    IgateService    *m_igate;   // RF↔IS bridge for other stations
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
    QSpinBox      *m_intervalSpin;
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

    // Transport enables + APRS-IS / i-gate settings (config groups; hidden in
    // touch mode like the beacon settings, since they're set once).
    QCheckBox     *m_rfEnable      = nullptr;
    QCheckBox     *m_aprsisEnable  = nullptr;
    QLineEdit     *m_aprsisServer  = nullptr;
    QSpinBox      *m_aprsisPort    = nullptr;
    QLineEdit     *m_aprsisPass    = nullptr;   // blank = auto from callsign
    QLineEdit     *m_aprsisFilter  = nullptr;
    QLabel        *m_aprsisLbl     = nullptr;   // live connection status
    QCheckBox     *m_igateRx       = nullptr;
    QCheckBox     *m_igateTx       = nullptr;
    QSpinBox      *m_igateHeard    = nullptr;
    QLineEdit     *m_igatePath     = nullptr;
    QLabel        *m_igateLbl      = nullptr;   // live gate activity
    QPlainTextEdit *m_monitor      = nullptr;   // desktop Monitor tab (TX/RX/gate log)
};
