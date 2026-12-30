//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : MainWindow — implementation.
//

#include "Theme.h"
#include <QStandardPaths>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include "MainWindow.h"
#include "CoordParser.h"
#include "MessageDialog.h"
#include "AprsFormat.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QButtonGroup>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QDateTime>
#include <QProcess>
#include <QRegularExpression>
#include <QStatusBar>
#include <QFrame>
#include <QScroller>
#include <QScrollArea>

MainWindow::MainWindow(bool touch, const QString &kissHost,
                       quint16 kissPort, QWidget *parent)
    : QMainWindow(parent)
    , m_touch(touch)
{
    setWindowTitle(tr("QtAprsBeacon"));
    if (!m_touch) resize(560, 460);
    // Touch mode: bigger fonts + inputs so a thumb can hit them in a car.
    // Desktop mode: compact defaults.
    const int  labelPt = m_touch ? 14 : 10;
    const int  inputPt = m_touch ? 15 : 10;
    const int  inputPad = m_touch ? 10 : 4;
    setStyleSheet(QString(
        "QMainWindow, QWidget { background: #121212; color: #e0e0e0; }"
        "QLabel { color: #e0e0e0; font-size: %1pt; }"
        "QGroupBox { color: " + aprsTheme::accent() + "; border: 1px solid #333; border-radius: 6px;"
        "            margin-top: 14px; padding-top: 14px; font-size: %1pt; "
        "            font-weight: bold; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 6px; }"
        "QLineEdit, QSpinBox, QComboBox { background: #1e1e1e; color: #e0e0e0;"
        "                                  border: 1px solid #333; border-radius: 6px;"
        "                                  padding: %2px 10px; font-size: %3pt; }"
        "QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled {"
        "    background: #161616; color: #555; border-color: #2a2a2a; }"
        "QComboBox QAbstractItemView { background: #1e1e1e; color: #e0e0e0;"
        "                              selection-background-color: " + aprsTheme::accent() + ";"
        "                              selection-color: #000; }"
        "QRadioButton { color: #e0e0e0; font-size: %1pt; padding: 4px; }"
        "QRadioButton:checked { color: " + aprsTheme::accent() + "; font-weight: bold; }"
        "QRadioButton::indicator { width: %4px; height: %4px; }"
        "QRadioButton::indicator:checked { background: " + aprsTheme::accent() + "; "
        "                                   border: 2px solid " + aprsTheme::accent() + "; "
        "                                   border-radius: %6px; }"
        "QRadioButton::indicator:unchecked { background: #1e1e1e; "
        "                                     border: 2px solid #555; "
        "                                     border-radius: %6px; }"
        // Checkboxes need their own indicator styling or they render as a
        // near-black box on the black background (invisible until hovered).
        "QCheckBox { color: #e0e0e0; font-size: %1pt; padding: 4px; }"
        "QCheckBox:checked { color: " + aprsTheme::accent() + "; font-weight: bold; }"
        "QCheckBox::indicator { width: %4px; height: %4px; }"
        "QCheckBox::indicator:checked { background: " + aprsTheme::accent() + "; "
        "                               border: 2px solid " + aprsTheme::accent() + "; border-radius: 3px; }"
        "QCheckBox::indicator:unchecked { background: #1e1e1e; "
        "                                 border: 2px solid #888; border-radius: 3px; }"
        "QListWidget { background: #0d0d0d; color: #e0e0e0; border: 1px solid #333;"
        "              border-radius: 6px; font-size: %5pt; }"
        "QListWidget::item { padding: 3px 8px; }"
    ).arg(labelPt).arg(inputPad).arg(inputPt)
     .arg(m_touch ? 22 : 14)
     .arg(m_touch ? 12 : 10)
     .arg(m_touch ? 11 : 7));      // %6 — indicator border-radius (half of size)

    m_cfg        = new BeaconConfig(this);
    m_gps        = new GpsClient(this);
    m_rf         = new KissTx(this);
    m_rf->setEndpoint(kissHost, kissPort);   // per-rig KISS port from the pool
    m_is         = new AprsIsClient(m_cfg, this);
    m_hub        = new TransportHub(m_cfg, m_rf, m_is, this);
    m_igate      = new IgateService(m_cfg, m_rf, m_is, this);
    m_msgTracker = new MessageTracker(m_hub, m_cfg, this);
    m_engine     = new BeaconEngine(m_cfg, m_gps, m_hub, this);

    // ── Settings ──────────────────────────────────────────────────────────
    m_ssidEdit    = new QLineEdit(m_cfg->ssid());
    m_ssidEdit->setPlaceholderText("VA2OPS-9");

    m_pathEdit    = new QLineEdit(m_cfg->digiPath());
    m_pathEdit->setPlaceholderText("WIDE1-1,WIDE2-1");

    m_commentEdit = new QLineEdit(m_cfg->comment());
    m_commentEdit->setPlaceholderText("Comment (< 43 chars)");
    m_commentEdit->setMaxLength(43);

    m_distSpin    = new QSpinBox();
    m_distSpin->setRange(5, 5000);
    m_distSpin->setSuffix(tr(" m"));
    m_distSpin->setValue(m_cfg->minDistanceM());
    m_distSpin->setSingleStep(10);

    m_intervalSpin = new QSpinBox();
    m_intervalSpin->setRange(0, 1440);
    m_intervalSpin->setSuffix(tr(" min"));
    m_intervalSpin->setSpecialValueText(tr("off (distance only)"));  // shown at 0
    m_intervalSpin->setValue(m_cfg->beaconIntervalMin());
    m_intervalSpin->setSingleStep(1);

    m_symbolBox   = new QComboBox();
    // Table + code as one string in itemData "table:code"
    m_symbolBox->addItem("House VHF (-)",       "/-");
    m_symbolBox->addItem("Digipeater (#)",      "/#");
    // I-gate + EOC are APRS *overlay* symbols: the first char is an overlay
    // letter (not a table id), the second is the base symbol code.
    //   I-gate = 'I' over the diamond ('&')   → "I&"
    //   EOC    = 'E' over the diamond ('&')   → "E&"
    m_symbolBox->addItem("I-gate (I\\&)",       "I&");
    m_symbolBox->addItem("EOC (E\\&)",          "E&");
    m_symbolBox->addItem("Car (>)",             "/>");
    m_symbolBox->addItem("Person (['])",        "/[");
    m_symbolBox->addItem("Jeep/4x4 (j)",        "/j");
    m_symbolBox->addItem("Truck (u)",           "/u");
    m_symbolBox->addItem("Motorcycle (<)",      "/<");
    m_symbolBox->addItem("Bicycle (b)",         "/b");
    m_symbolBox->addItem("Boat (Y)",            "/Y");
    m_symbolBox->addItem("Ambulance (a)",       "/a");
    // Select current
    QString cur = QString(m_cfg->symbolTable()) + m_cfg->symbolCode();
    int idx = m_symbolBox->findData(cur);
    if (idx >= 0) m_symbolBox->setCurrentIndex(idx);

    auto *cfgGroup = new QGroupBox(tr("Beacon settings"));
    auto *cfgForm  = new QFormLayout(cfgGroup);
    cfgForm->setSpacing(8);
    cfgForm->addRow(tr("SSID (call-ssid):"), m_ssidEdit);
    cfgForm->addRow(tr("Digi path:"),        m_pathEdit);
    cfgForm->addRow(tr("Symbol:"),           m_symbolBox);
    cfgForm->addRow(tr("Min distance:"),     m_distSpin);
    cfgForm->addRow(tr("Beacon interval:"),  m_intervalSpin);

    // Beacon comment gets its OWN always-visible group (shown in both desktop
    // and touch layouts) — it's the field operators most want to change, since
    // it's the text that appears next to the station on the map / aprs.fi.
    auto *commentGroup = new QGroupBox(tr("Beacon comment (shown on the map / aprs.fi)"));
    auto *commentLay   = new QVBoxLayout(commentGroup);
    commentLay->addWidget(m_commentEdit);

    // ── Transports: RF enable + APRS-IS (internet) ──────────────────────────
    m_rfEnable = new QCheckBox(tr("Enable RF (Direwolf / KISS)"));
    m_rfEnable->setChecked(m_cfg->rfEnabled());

    m_aprsisEnable = new QCheckBox(tr("Enable APRS-IS (internet)"));
    m_aprsisEnable->setChecked(m_cfg->aprsisEnabled());
    m_aprsisServer = new QLineEdit(m_cfg->aprsisServer());
    m_aprsisServer->setPlaceholderText("rotate.aprs2.net");
    m_aprsisPort = new QSpinBox();
    m_aprsisPort->setRange(1, 65535);
    m_aprsisPort->setValue(m_cfg->aprsisPort());
    m_aprsisPass = new QLineEdit(m_cfg->aprsisPasscode() >= 0
                                 ? QString::number(m_cfg->aprsisPasscode()) : QString());
    m_aprsisPass->setPlaceholderText(tr("auto from callsign"));
    m_aprsisFilter = new QLineEdit(m_cfg->aprsisFilter());
    m_aprsisFilter->setPlaceholderText("m/50");
    m_aprsisLbl = new QLabel(tr("APRS-IS: —"));
    m_aprsisLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_aprsisLbl->setMinimumWidth(0);
    m_aprsisLbl->setWordWrap(true);

    auto *isGroup = new QGroupBox(tr("Transports"));
    auto *isForm  = new QFormLayout(isGroup);
    isForm->setSpacing(8);
    isForm->addRow(m_rfEnable);
    isForm->addRow(m_aprsisEnable);
    isForm->addRow(tr("APRS-IS server:"), m_aprsisServer);
    isForm->addRow(tr("Port:"),           m_aprsisPort);
    isForm->addRow(tr("Passcode:"),       m_aprsisPass);
    isForm->addRow(tr("Filter:"),         m_aprsisFilter);
    isForm->addRow(m_aprsisLbl);

    // ── I-gate (RF ↔ internet bridging) ─────────────────────────────────────
    m_igateRx = new QCheckBox(tr("Gate RF → APRS-IS (forward heard packets)"));
    m_igateRx->setChecked(m_cfg->igateEnabled());
    m_igateTx = new QCheckBox(tr("Gate APRS-IS → RF messages (locally-heard only)"));
    m_igateTx->setChecked(m_cfg->igateTxEnabled());
    m_igateHeard = new QSpinBox();
    m_igateHeard->setRange(1, 1440);
    m_igateHeard->setSuffix(tr(" min"));
    m_igateHeard->setValue(m_cfg->igateHeardMinutes());
    m_igatePath = new QLineEdit(m_cfg->igatePathToRf());
    m_igatePath->setPlaceholderText("WIDE1-1");
    m_igateLbl = new QLabel(tr("I-gate: idle"));
    m_igateLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_igateLbl->setMinimumWidth(0);
    m_igateLbl->setWordWrap(true);

    auto *igGroup = new QGroupBox(tr("I-gate"));
    auto *igForm  = new QFormLayout(igGroup);
    igForm->setSpacing(8);
    igForm->addRow(m_igateRx);
    igForm->addRow(m_igateTx);
    igForm->addRow(tr("Heard window:"), m_igateHeard);
    igForm->addRow(tr("Path to RF:"),   m_igatePath);
    igForm->addRow(m_igateLbl);

    // ── Position source ──────────────────────────────────────────────────
    m_posGpsBtn    = new QRadioButton(tr("GPS (auto via gpsd)"));
    m_posManualBtn = new QRadioButton(tr("Manual (enter coords)"));
    auto *posGrp = new QButtonGroup(this);
    posGrp->addButton(m_posGpsBtn);
    posGrp->addButton(m_posManualBtn);
    // Startup mode: REMEMBER the operator's last choice. A fixed home / i-gate
    // station saved in Manual should boot straight into its saved position (no
    // GPS, no clicking). We only honour Manual if a manual position was actually
    // saved — otherwise fall back to GPS so we never sit in Manual with no
    // coordinates. (Setting the radio here does not rewrite cfg, so the saved
    // mode survives; onPosModeToggled isn't wired yet at this point.)
    const bool startManual =
        (m_cfg->positionMode() == BeaconConfig::PosMode::Manual) && m_cfg->haveManualPos();
    if (startManual) {
        m_posManualBtn->setChecked(true);
    } else {
        m_posGpsBtn->setChecked(true);
        m_cfg->setPositionMode(BeaconConfig::PosMode::Auto);  // normalise a stale/empty Manual
    }

    m_manualEdit = new QLineEdit();
    m_manualEdit->setPlaceholderText(
        "18T 0612859 UTM 5038899   |   45.5017, -73.5673   |   ...");
    if (m_cfg->haveManualPos()) {
        m_manualEdit->setText(QString("%1, %2")
            .arg(QString::number(m_cfg->manualLat(), 'f', 5))
            .arg(QString::number(m_cfg->manualLon(), 'f', 5)));
    }

    m_manualSetBtn = new QPushButton(tr("Set"));
    // Touch mode gets a fatter Set button (matching the STARTBUTTON /
    // SEND treatment); desktop keeps it compact.
    if (m_touch) {
        m_manualSetBtn->setStyleSheet(
            "QPushButton { background: #2a2a2a; color: " + aprsTheme::accent() + "; font-weight: bold;"
            "              border: 2px solid " + aprsTheme::accent() + "; border-radius: 6px;"
            "              padding: 10px 26px; font-size: 13pt; min-width: 90px; }"
            "QPushButton:hover:enabled { background: #3a3a3a; }"
            "QPushButton:disabled { color: #555; border-color: #333; }");
    } else {
        m_manualSetBtn->setStyleSheet(
            "QPushButton { background: #2a2a2a; color: #e0e0e0; border: 1px solid #444;"
            "              border-radius: 4px; padding: 4px 14px; }"
            "QPushButton:hover:enabled { background: #3a3a3a; }"
            "QPushButton:disabled { color: #555; border-color: #333; }");
    }

    m_manualParsedLbl = new QLabel("");
    m_manualParsedLbl->setStyleSheet("color: #888; font-size: 9pt;");
    m_manualParsedLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_manualParsedLbl->setMinimumWidth(0);

    auto *manualRow = new QHBoxLayout();
    manualRow->addWidget(m_manualEdit, 1);
    manualRow->addWidget(m_manualSetBtn);

    auto *posGroup = new QGroupBox(tr("Position source"));
    auto *posLayout = new QVBoxLayout(posGroup);
    posLayout->setSpacing(4);
    auto *posBtnRow = new QHBoxLayout();
    posBtnRow->addWidget(m_posGpsBtn);
    posBtnRow->addWidget(m_posManualBtn);
    posBtnRow->addStretch();
    posLayout->addLayout(posBtnRow);
    posLayout->addLayout(manualRow);
    posLayout->addWidget(m_manualParsedLbl);

    // ── Live status ───────────────────────────────────────────────────────
    m_gpsLbl    = new QLabel(tr("GPS: —"));
    m_lastTxLbl = new QLabel(tr("Last beacon: never"));
    m_sinceLbl  = new QLabel(tr("Since: —"));
    m_kissLbl   = new QLabel(tr("KISS: —"));
    m_countLbl  = new QLabel(tr("Beacons sent: 0"));
    for (auto *l : {m_gpsLbl, m_lastTxLbl, m_sinceLbl, m_kissLbl, m_countLbl}) {
        l->setStyleSheet("padding: 2px 0;");
        l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        l->setMinimumWidth(0);
    }

    auto *liveGroup = new QGroupBox(tr("Live"));
    auto *liveVBox  = new QVBoxLayout(liveGroup);
    liveVBox->setSpacing(4);
    liveVBox->addWidget(m_gpsLbl);
    liveVBox->addWidget(m_kissLbl);
    liveVBox->addWidget(m_lastTxLbl);
    liveVBox->addWidget(m_sinceLbl);
    liveVBox->addWidget(m_countLbl);

    // ── Start/Stop ────────────────────────────────────────────────────────
    m_startBtn = new QPushButton(tr("▶  START BEACONING"));
    m_startBtn->setStyleSheet(
        "QPushButton { background: " + aprsTheme::accent() + "; color: #000; font-weight: bold; "
        "              border: none; border-radius: 6px; padding: 12px 26px; "
        "              font-size: 14pt; }"
        "QPushButton:hover { background: " + aprsTheme::accent() + "; }");

    // Desktop: Send Message button opens modal dialog.
    // Touch: no dialog button — the inline "Messages" panel below the
    //        Start button carries the compose flow.
    QPushButton *msgBtn = nullptr;
    if (!m_touch) {
        msgBtn = new QPushButton(tr("✉  SEND MESSAGE"));
        msgBtn->setStyleSheet(
            "QPushButton { background: #2a2a2a; color: " + aprsTheme::accent() + "; font-weight: bold; "
            "              border: 2px solid " + aprsTheme::accent() + "; border-radius: 6px; "
            "              padding: 12px 26px; font-size: 14pt; }"
            "QPushButton:hover { background: #3a3a3a; }");
        connect(msgBtn, &QPushButton::clicked, this, &MainWindow::onSendMessage);
        // A message FOR this station used to arrive unseen on this layout.
        // Now: a desktop notice, and the button counts what is unread.
        msgBtn->setObjectName("msgBtn");
        connect(m_msgTracker, &MessageTracker::messageReceived, this,
                [this, msgBtn](const QString &from, const QString &, const QString &text) {
            const int n = msgBtn->property("unread").toInt() + 1;
            msgBtn->setProperty("unread", n);
            msgBtn->setText(tr("✉  MESSAGES (%1 new)").arg(n));
            statusBar()->showMessage(tr("Message from %1: %2").arg(from, text), 30000);
            QProcess::startDetached("notify-send", {"-i", "mail-unread",
                tr("APRS message from %1").arg(from), text});
        });
    }

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    if (msgBtn) {
        btnRow->addWidget(msgBtn);
        btnRow->addSpacing(20);
    }
    btnRow->addWidget(m_startBtn);
    btnRow->addStretch();

    // ── Tabbed messages panel (touch mode only) ──────────────────────────
    // Tab 1 "Send"   : single-line compose (To / Text / # / SEND) + status
    // Tab 2 "History": merged list of sent (with ACK) + received messages
    //                  for this session only. Not persisted.
    QTabWidget *msgTabs = nullptr;
    if (m_touch) {
        msgTabs = new QTabWidget();
        msgTabs->setStyleSheet(
            "QTabWidget::pane { border: 1px solid #333; border-radius: 6px; }"
            "QTabBar::tab { background: #1e1e1e; color: #e0e0e0; padding: 10px 22px;"
            "               font-size: 13pt; border-top-left-radius: 6px;"
            "               border-top-right-radius: 6px; }"
            "QTabBar::tab:selected { background: " + aprsTheme::accent() + "; color: #000; font-weight: bold; }"
        );

        // ── Send tab ──────────────────────────────────────────────────────
        auto *sendTab = new QWidget();
        auto *sendV = new QVBoxLayout(sendTab);
        sendV->setSpacing(10);

        m_msgTo = new QLineEdit(m_cfg->lastMsgTo());
        m_msgTo->setPlaceholderText("VE2ABC-1");
        m_msgTo->setFixedWidth(180);

        m_msgText = new QLineEdit();
        m_msgText->setPlaceholderText(tr("message (67 chars max)"));
        m_msgText->setMaxLength(67);

        m_msgId = new QLineEdit(QString::number(m_cfg->currentMsgId()));
        m_msgId->setMaxLength(5);
        m_msgId->setFixedWidth(80);
        m_msgId->setAlignment(Qt::AlignCenter);

        m_msgCount = new QLabel("0/67");
        m_msgCount->setStyleSheet("color: #888; font-size: 11pt;");

        m_msgSendBtn = new QPushButton(tr("✉ SEND"));
        m_msgSendBtn->setStyleSheet(
            "QPushButton { background: " + aprsTheme::accent() + "; color: #000; font-weight: bold;"
            "              border: none; border-radius: 6px; padding: 12px 26px;"
            "              font-size: 14pt; min-height: 30px; min-width: 130px; }"
            "QPushButton:hover { background: " + aprsTheme::accent() + "; }");

        // ── One-line form: [To] [Text] [#] [SEND] ────────────────────────
        auto *row = new QHBoxLayout();
        row->setSpacing(8);
        row->addWidget(new QLabel(tr("To:")));
        row->addWidget(m_msgTo);
        row->addSpacing(6);
        row->addWidget(m_msgText, 1);   // takes remaining width
        row->addSpacing(6);
        row->addWidget(new QLabel(tr("#")));
        row->addWidget(m_msgId);
        row->addSpacing(6);
        row->addWidget(m_msgSendBtn);

        m_msgStatus = new QLabel("");
        m_msgStatus->setStyleSheet("color: #888; font-size: 12pt;");
        m_msgStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        m_msgStatus->setMinimumWidth(0);
        m_msgStatus->setWordWrap(true);

        sendV->addLayout(row);
        auto *countRow = new QHBoxLayout();
        countRow->addStretch();
        countRow->addWidget(m_msgCount);
        sendV->addLayout(countRow);
        sendV->addWidget(m_msgStatus);
        sendV->addStretch();

        // ── History tab ──────────────────────────────────────────────────
        auto *histTab = new QWidget();
        auto *histV = new QVBoxLayout(histTab);
        auto *histLbl = new QLabel(tr(
            "This session only.  ↑ = sent (✓ ACKed / … waiting).  ↓ = received."));
        histLbl->setStyleSheet("color: #888; font-size: 10pt;");
        histLbl->setWordWrap(true);
        histLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        histLbl->setMinimumWidth(0);
        m_msgHistory = new QListWidget();
        m_msgHistory->setSelectionMode(QAbstractItemView::NoSelection);
        histV->addWidget(histLbl);
        histV->addWidget(m_msgHistory, 1);

        msgTabs->addTab(sendTab, tr("Send APRS message"));
        msgTabs->addTab(histTab, tr("History (session)"));

        connect(m_msgSendBtn, &QPushButton::clicked,
                this, &MainWindow::onInlineSendClicked);
        connect(m_msgText,    &QLineEdit::returnPressed,
                this, &MainWindow::onInlineSendClicked);
        connect(m_msgText,    &QLineEdit::textChanged,
                this, &MainWindow::onInlineTextChanged);
        connect(m_msgTracker, &MessageTracker::listChanged,
                this, &MainWindow::onTrackerChanged);
        connect(m_msgTracker, &MessageTracker::ackReceived,
                this, &MainWindow::onAckReceived);
    }

    // In touch mode: hide beacon-settings from main view (they're set
    // once, rarely tweaked in the field) so the message panel gets
    // enough vertical room to be usable. Also add big Lock + Close
    // buttons top-right — full-screen hides window decorations so the
    // operator has no other way to exit, and locking is essential when
    // the tablet lives in a chest rig (prevents pocket-taps).
    QPushButton *closeBtn = nullptr;
    QPushButton *lockBtn  = nullptr;
    if (m_touch) {
        cfgGroup->hide();
        isGroup->hide();
        igGroup->hide();

        lockBtn = new QPushButton(tr("🌙  Sleep"));
        lockBtn->setStyleSheet(
            "QPushButton { background: #2a2a4a; color: #b0b0ff; font-weight: bold;"
            "              border: 1px solid #4a4a7a; border-radius: 6px;"
            "              padding: 10px 22px; font-size: 13pt; }"
            "QPushButton:hover { background: #3a3a5a; }");
        connect(lockBtn, &QPushButton::clicked, this, &MainWindow::onLockScreen);

        closeBtn = new QPushButton(tr("✕  Close"));
        closeBtn->setStyleSheet(
            "QPushButton { background: #4a1a1a; color: #ffb0b0; font-weight: bold;"
            "              border: 1px solid #7a2a2a; border-radius: 6px;"
            "              padding: 10px 22px; font-size: 13pt; }"
            "QPushButton:hover { background: #5a2a2a; }");
        connect(closeBtn, &QPushButton::clicked, this, &QMainWindow::close);
    }

    auto *central = new QWidget();
    auto *root    = new QVBoxLayout(central);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(10);

    if (m_touch && closeBtn) {
        // Top bar: title left, Lock + Close right.
        auto *topBar = new QHBoxLayout();
        auto *title = new QLabel(tr("QtAprsBeacon"));
        title->setStyleSheet("color: " + aprsTheme::accent() + "; font-size: 16pt; font-weight: bold;");
        topBar->addWidget(title);
        topBar->addStretch();
        if (lockBtn) {
            topBar->addWidget(lockBtn);
            topBar->addSpacing(8);
        }
        topBar->addWidget(closeBtn);
        root->addLayout(topBar);
    }
    // Small screens: the middle of the window scrolls; the top bar (touch)
    // and the Start/Stop/Send row stay pinned, so they are always reachable.
    auto *scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    const int sbw = m_touch ? 22 : 12;
    scroll->setStyleSheet(QString(
        "QScrollArea { background: #121212; }"
        "QScrollBar:vertical { background: #1a1a1a; width: %1px; margin: 0; }"
        "QScrollBar::handle:vertical { background: #444; border-radius: %2px; min-height: 40px; }"
        "QScrollBar::handle:vertical:hover { background: " + aprsTheme::accent() + "; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }")
        .arg(sbw).arg(sbw / 2));
    auto *body  = new QWidget();
    auto *bodyV = new QVBoxLayout(body);
    bodyV->setContentsMargins(0, 0, m_touch ? 6 : 4, 0);   // room for the scrollbar
    bodyV->setSpacing(10);
    scroll->setWidget(body);
    if (m_touch)   // drag the content with a finger
        QScroller::grabGesture(scroll->viewport(), QScroller::LeftMouseButtonGesture);

    if (m_touch) {
        // Touch: flat full-screen — comment on top, config groups hidden
        // (set once via desktop), message tabs fill the remaining height.
        bodyV->addWidget(commentGroup);
        bodyV->addWidget(cfgGroup);   // hidden above
        bodyV->addWidget(isGroup);    // hidden above
        bodyV->addWidget(igGroup);    // hidden above
        bodyV->addWidget(posGroup);
        bodyV->addWidget(liveGroup);
        if (msgTabs) bodyV->addWidget(msgTabs, 1);
        root->addWidget(scroll, 1);
        root->addLayout(btnRow);      // pinned below the scroll
    } else {
        // Desktop: tuck the tall config groups into tabs so the window stays
        // compact (no scrolling). Live status + action buttons stay pinned
        // below the tabs, visible no matter which tab is selected.
        auto *tabs = new QTabWidget();
        tabs->setStyleSheet(
            "QTabWidget::pane { border: 1px solid #333; border-radius: 6px; top: -1px; }"
            "QTabBar::tab { background: #1e1e1e; color: #e0e0e0; padding: 6px 16px; "
            "               border: 1px solid #333; border-bottom: none; "
            "               border-top-left-radius: 6px; border-top-right-radius: 6px; }"
            "QTabBar::tab:selected { background: " + aprsTheme::accent() + "; color: #000; font-weight: bold; }");

        auto *beaconTab = new QWidget();
        auto *bv = new QVBoxLayout(beaconTab);
        bv->setContentsMargins(8, 10, 8, 8);
        bv->addWidget(commentGroup);
        bv->addWidget(cfgGroup);
        bv->addWidget(posGroup);
        bv->addStretch();

        auto *netTab = new QWidget();
        auto *nv = new QVBoxLayout(netTab);
        nv->setContentsMargins(8, 10, 8, 8);
        nv->addWidget(isGroup);
        nv->addWidget(igGroup);
        nv->addStretch();

        // Monitor tab: a live, read-only console of everything going in/out —
        // TX (our beacons/messages), RX (heard on RF + APRS-IS), and i-gate
        // relays. Populated even when the tab isn't in front.
        auto *monTab = new QWidget();
        auto *mv = new QVBoxLayout(monTab);
        mv->setContentsMargins(8, 10, 8, 8);
        m_monitor = new QPlainTextEdit();
        m_monitor->setReadOnly(true);
        m_monitor->setMaximumBlockCount(1000);   // cap memory; oldest lines drop
        m_monitor->setStyleSheet(
            "QPlainTextEdit { background: #0d0d0d; color: " + aprsTheme::accent() + "; "
            "                 border: 1px solid #333; border-radius: 6px; "
            "                 font-family: 'DejaVu Sans Mono', monospace; font-size: 9pt; }");
        auto *monHint = new QLabel(tr("Live traffic — TX (sent) · RX (heard) · GATE (relayed). Newest at bottom."));
        monHint->setStyleSheet("color: #888; font-size: 9pt;");
        monHint->setWordWrap(true);
        mv->addWidget(monHint);
        mv->addWidget(m_monitor, 1);

        tabs->addTab(beaconTab, tr("Beacon"));
        tabs->addTab(netTab,    tr("APRS-IS / I-gate"));
        tabs->addTab(monTab,    tr("Monitor"));

        // Feed the monitor from every traffic source.
        connect(m_rf, &KissTx::packetReceived, this,
                [this](const QString &s, const QString &d, const QString &p, const QString &i) {
            appendMonitor("RX RF  " + AprsFormat::buildTnc2(s, d, p, i));
        });
        connect(m_is, &AprsIsClient::packetReceived, this,
                [this](const QString &s, const QString &d, const QString &p, const QString &i) {
            appendMonitor("RX IS  " + AprsFormat::buildTnc2(s, d, p, i));
        });
        connect(m_hub, &TransportHub::txLogged, this,
                [this](const QString &line) { appendMonitor("TX  " + line); });
        connect(m_igate, &IgateService::logged, this,
                [this](const QString &line) { appendMonitor(line); });

        bodyV->addWidget(tabs, 1);
        bodyV->addWidget(liveGroup);
        root->addWidget(scroll, 1);
        root->addLayout(btnRow);      // Start/Stop + Send — always visible (pinned)
    }
    setCentralWidget(central);

    // ── Menu bar — Tools > Send APRS Message… ─────────────────────────────
    // Skip entirely in touch mode: the inline compose form is the entry
    // point, and a menu bar wastes a whole row of screen height.
    if (!m_touch) {
        QMenu *toolsMenu = menuBar()->addMenu(tr("&Tools"));
        QAction *sendMsg = toolsMenu->addAction(tr("Send APRS Message…"));
        sendMsg->setShortcut(QKeySequence("Ctrl+M"));
        connect(sendMsg, &QAction::triggered, this, &MainWindow::onSendMessage);
        menuBar()->setStyleSheet(
            "QMenuBar { background: #1e1e1e; color: #e0e0e0; }"
            "QMenuBar::item:selected { background: " + aprsTheme::accent() + "; color: #000; }"
            "QMenu { background: #1e1e1e; color: #e0e0e0; border: 1px solid #333; }"
            "QMenu::item:selected { background: " + aprsTheme::accent() + "; color: #000; }");
    }

    // ── Wiring ────────────────────────────────────────────────────────────
    connect(m_ssidEdit,    &QLineEdit::editingFinished, this, [this]() {
        const QString typed = m_ssidEdit->text().trimmed().toUpper();
        if (typed == m_cfg->ssid()) {
            // Back to the callsign in use: the refusal mark goes away.
            m_ssidEdit->setStyleSheet(QString());
            m_ssidEdit->setToolTip(QString());
            statusBar()->showMessage(tr("Callsign is %1.").arg(typed), 8000);
            return;
        }
        QString why;
        if (!AprsFormat::callsignOk(typed, &why)) {
            // Refused, said why, old one kept. (It was saved as typed, then
            // cut or padded in silence when the packet was built.)
            m_ssidEdit->setStyleSheet("border: 2px solid #ff6060;");
            m_ssidEdit->setToolTip(tr("Not saved: %1.").arg(why));
            statusBar()->showMessage(tr("Callsign NOT saved: %1. Still using %2.")
                                         .arg(why, m_cfg->ssid()), 15000);
            return;
        }
        m_ssidEdit->setStyleSheet(QString());
        m_ssidEdit->setToolTip(QString());
        m_cfg->setSsid(typed);
        // APRS-IS is logged in under the OLD callsign: log in again, else the
        // server goes on tagging our packets with it.
        m_is->reconnect();
        statusBar()->showMessage(tr("Callsign is now %1.").arg(typed), 8000);
    });
    connect(m_pathEdit,    &QLineEdit::editingFinished, this, [this]() {
        m_cfg->setDigiPath(m_pathEdit->text().trimmed().toUpper());
    });
    connect(m_commentEdit, &QLineEdit::editingFinished, this, [this]() {
        m_cfg->setComment(m_commentEdit->text());
    });
    connect(m_distSpin,    QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int v) { m_cfg->setMinDistanceM(v); });
    connect(m_intervalSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int v) { m_cfg->setBeaconIntervalMin(v); m_engine->rearmIntervalTimer(); });
    connect(m_symbolBox,   QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
        QString code = m_symbolBox->currentData().toString();  // "/>"
        if (code.size() >= 2)
            m_cfg->setSymbol(code.at(0), code.at(1));
    });

    // Transports + APRS-IS + i-gate. Anything that changes the APRS-IS login
    // target/params calls reconnect() so the change takes effect live.
    connect(m_rfEnable, &QCheckBox::toggled, this, [this](bool on) {
        m_cfg->setRfEnabled(on); refreshLive();
    });
    connect(m_aprsisEnable, &QCheckBox::toggled, this, [this](bool on) {
        m_cfg->setAprsisEnabled(on); m_is->reconnect(); refreshLive();
    });
    connect(m_aprsisServer, &QLineEdit::editingFinished, this, [this]() {
        m_cfg->setAprsisServer(m_aprsisServer->text().trimmed()); m_is->reconnect();
    });
    m_aprsisPort->setKeyboardTracking(false);
    connect(m_aprsisPort, &QSpinBox::editingFinished, this, [this]() {
        const int v = m_aprsisPort->value();
        if (v == m_cfg->aprsisPort()) return;
        m_cfg->setAprsisPort(v); m_is->reconnect();
    });
    connect(m_aprsisPass, &QLineEdit::editingFinished, this, [this]() {
        const QString t = m_aprsisPass->text().trimmed();
        bool ok = false; int code = t.toInt(&ok);
        m_cfg->setAprsisPasscode((t.isEmpty() || !ok) ? -1 : code);
        m_is->reconnect();
    });
    connect(m_aprsisFilter, &QLineEdit::editingFinished, this, [this]() {
        m_cfg->setAprsisFilter(m_aprsisFilter->text().trimmed()); m_is->reconnect();
    });
    connect(m_igateRx, &QCheckBox::toggled, this, [this](bool on) {
        m_cfg->setIgateEnabled(on); refreshLive();
    });
    connect(m_igateTx, &QCheckBox::toggled, this, [this](bool on) {
        m_cfg->setIgateTxEnabled(on); refreshLive();
    });
    connect(m_igateHeard, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        m_cfg->setIgateHeardMinutes(v);
    });
    connect(m_igatePath, &QLineEdit::editingFinished, this, [this]() {
        m_cfg->setIgatePathToRf(m_igatePath->text().trimmed().toUpper());
    });

    connect(m_startBtn,    &QPushButton::clicked, this, &MainWindow::onStartStopClicked);
    connect(m_posGpsBtn,   &QRadioButton::toggled, this, &MainWindow::onPosModeToggled);
    connect(m_posManualBtn,&QRadioButton::toggled, this, &MainWindow::onPosModeToggled);
    connect(m_manualSetBtn,&QPushButton::clicked,  this, &MainWindow::onManualSetClicked);
    connect(m_manualEdit,  &QLineEdit::returnPressed, this, &MainWindow::onManualSetClicked);

    connect(m_engine, &BeaconEngine::runningChanged, this, [this](bool r) {
        if (r) {
            m_startBtn->setText(tr("⏸  STOP"));
            m_startBtn->setStyleSheet(
                "QPushButton { background: #4a4a4a; color: #fff; font-weight: bold; "
                "              border: none; border-radius: 6px; padding: 12px 26px; "
                "              font-size: 14pt; }"
                "QPushButton:hover { background: #5a5a5a; }");
        } else {
            m_startBtn->setText(tr("▶  START BEACONING"));
            m_startBtn->setStyleSheet(
                "QPushButton { background: " + aprsTheme::accent() + "; color: #000; font-weight: bold; "
                "              border: none; border-radius: 6px; padding: 12px 26px; "
                "              font-size: 14pt; }"
                "QPushButton:hover { background: " + aprsTheme::accent() + "; }");
        }
        refreshLive();
    });
    connect(m_engine, &BeaconEngine::beaconFired,     this, &MainWindow::refreshLive);
    connect(m_engine, &BeaconEngine::distanceChanged, this, &MainWindow::refreshLive);
    connect(m_gps,    &GpsClient::statusChanged,      this, &MainWindow::refreshLive);
    connect(m_hub,    &TransportHub::statusChanged,   this, &MainWindow::refreshLive);
    connect(m_igate,  &IgateService::activity,        this, &MainWindow::refreshLive);

    // 1s tick so "N seconds ago" stays fresh even when nothing else changes
    m_uiTick = new QTimer(this);
    m_uiTick->setInterval(1000);
    connect(m_uiTick, &QTimer::timeout, this, &MainWindow::refreshLive);
    m_uiTick->start();

    refreshLive();
    // Initial enable state — match the startup mode chosen above (Manual
    // widgets enabled only when we booted into a saved Manual position).
    // onPosModeToggled maintains this on any radio-button change thereafter.
    m_manualEdit->setEnabled(startManual);
    m_manualSetBtn->setEnabled(startManual);

    if (m_touch) {
        onInlineTextChanged("");
        onTrackerChanged();   // populate history list once
        showFullScreen();
    }
}

void MainWindow::onStartStopClicked()
{
    if (m_engine->isRunning()) m_engine->stop();
    else                       m_engine->start();
}

void MainWindow::refreshLive()
{
    // GPS / position source
    if (m_cfg->positionMode() == BeaconConfig::PosMode::Manual) {
        if (m_cfg->haveManualPos()) {
            m_gpsLbl->setText(tr("Manual: %1° %2, %3° %4")
                .arg(std::fabs(m_cfg->manualLat()), 0, 'f', 5)
                .arg(m_cfg->manualLat() >= 0 ? "N" : "S")
                .arg(std::fabs(m_cfg->manualLon()), 0, 'f', 5)
                .arg(m_cfg->manualLon() >= 0 ? "E" : "W"));
            m_gpsLbl->setStyleSheet("color: " + aprsTheme::accent() + ";");   // orange = operator-set
        } else {
            m_gpsLbl->setText(tr("Manual: not set yet — enter coords above"));
            m_gpsLbl->setStyleSheet("color: #ff6060;");
        }
    } else if (m_gps->hasFix()) {
        qint64 age = (QDateTime::currentMSecsSinceEpoch()
                      - m_gps->lastFixMsecSinceEpoch()) / 1000;
        m_gpsLbl->setText(tr("GPS: %1  %2 N, %3 W  (updated %4s ago)")
            .arg(m_gps->status())
            .arg(QString::number(m_gps->lat(), 'f', 5))
            .arg(QString::number(-m_gps->lon(), 'f', 5))   // display W as positive
            .arg(age));
        m_gpsLbl->setStyleSheet("color: " + aprsTheme::accent() + ";");
    } else {
        m_gpsLbl->setText(tr("GPS: %1 — waiting for fix").arg(m_gps->status()));
        m_gpsLbl->setStyleSheet("color: #ff6060;");
    }

    // Transports — RF (KISS) always shown in Live; APRS-IS + i-gate status
    // live in their config groups (hidden in touch mode, harmless to update).
    m_kissLbl->setText(tr("RF (KISS): %1").arg(m_rf->status()));
    m_kissLbl->setStyleSheet((m_cfg->rfEnabled() && m_rf->isConnected())
        ? "color: " + aprsTheme::accent() + ";" : "color: #ff6060;");
    if (m_aprsisLbl) {
        if (!m_cfg->aprsisEnabled()) {
            m_aprsisLbl->setText(tr("APRS-IS: off"));
            m_aprsisLbl->setStyleSheet("color: #888;");
        } else {
            m_aprsisLbl->setText(tr("APRS-IS: %1").arg(m_is->status()));
            m_aprsisLbl->setStyleSheet(m_is->isConnected()
                ? "color: " + aprsTheme::accent() + ";" : "color: #ff6060;");
        }
    }
    if (m_igateLbl) {
        if (!m_cfg->igateEnabled()) {
            m_igateLbl->setText(tr("I-gate: off"));
            m_igateLbl->setStyleSheet("color: #888;");
        } else {
            m_igateLbl->setText(tr("I-gate: ↑%1 to internet · ↓%2 to RF · %3 heard local%4")
                .arg(m_igate->gatedUp())
                .arg(m_igate->gatedDown())
                .arg(m_igate->heardLocalCount())
                .arg(m_cfg->igateTxEnabled() ? QString() : tr("  (RX only)")));
            m_igateLbl->setStyleSheet("color: " + aprsTheme::accent() + ";");
        }
    }

    // Last-beacon
    if (m_engine->haveEverBeaconed()) {
        qint64 ago = (QDateTime::currentMSecsSinceEpoch()
                      - m_engine->lastBeaconMsecSinceEpoch()) / 1000;
        m_lastTxLbl->setText(tr("Last beacon: %1 N, %2 W  (%3s ago)")
            .arg(QString::number(m_engine->lastBeaconLat(), 'f', 5))
            .arg(QString::number(-m_engine->lastBeaconLon(), 'f', 5))
            .arg(ago));
    } else {
        m_lastTxLbl->setText(tr("Last beacon: never"));
    }

    // Since / distance-to-next
    double moved = m_engine->distanceSinceLastM();
    int    thresh = m_cfg->minDistanceM();
    if (m_engine->haveEverBeaconed()) {
        m_sinceLbl->setText(tr("Moved: %1 m  →  next beacon in %2 m")
            .arg(QString::number(moved, 'f', 1))
            .arg(std::max(0.0, thresh - moved), 0, 'f', 1));
    } else {
        m_sinceLbl->setText(tr("Moved: — (no reference yet)"));
    }

    // Count
    m_countLbl->setText(tr("Beacons sent: %1").arg(m_engine->beaconCount()));
}

void MainWindow::appendMonitor(const QString &line)
{
    if (!m_monitor) return;   // only exists in the desktop layout
    m_monitor->appendPlainText(
        QDateTime::currentDateTime().toString("HH:mm:ss ") + line);
}

// The operator's own position from the LiaisonOS profile
// (~/.config/liaisonos/user.json: "latitude" / "longitude"). False if the
// profile holds none.
static bool profilePosition(double &lat, double &lon)
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
            + "/liaisonos/user.json");
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    auto num = [&o](const char *key, double &out) {
        const QJsonValue v = o.value(key);
        bool ok = false;
        out = v.isString() ? v.toString().trimmed().toDouble(&ok) : (ok = v.isDouble(), v.toDouble());
        return ok;
    };
    if (!num("latitude", lat) || !num("longitude", lon)) return false;
    if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) return false;
    return !(lat == 0.0 && lon == 0.0);          // 0,0 = never set
}

void MainWindow::onPosModeToggled()
{
    bool manual = m_posManualBtn->isChecked();
    BeaconConfig::PosMode m = manual
        ? BeaconConfig::PosMode::Manual
        : BeaconConfig::PosMode::Auto;
    m_cfg->setPositionMode(m);
    // Grey out the manual coord input + Set button when in GPS mode —
    // makes it visually clear which entry path is active. Operator can't
    // accidentally type into a field that won't affect anything.
    m_manualEdit->setEnabled(manual);
    m_manualSetBtn->setEnabled(manual);
    // Switching to Manual: pre-fill the coordinate box with the LAST GPS
    // position we recorded, so a station sitting on a good fix can just flip to
    // Manual, hit Set, and unplug the GPS. Only fill when the box is empty, so
    // a previously-saved home position (pre-filled at startup) isn't clobbered.
    if (manual && m_manualEdit->text().trimmed().isEmpty()
        && m_gps->lastFixMsecSinceEpoch() > 0) {
        m_manualEdit->setText(QString("%1, %2")
            .arg(QString::number(m_gps->lat(), 'f', 5))
            .arg(QString::number(m_gps->lon(), 'f', 5)));
        m_manualParsedLbl->setText(tr("Filled from last GPS fix — click Set to save it"));
        m_manualParsedLbl->setStyleSheet("color: #888; font-size: 9pt;");
    }
    // No GPS fix to offer and nothing typed yet: take the position already in
    // the operator's profile, and USE it - no copying, no pasting, no extra
    // click. It can still be changed by typing another one and pressing Set.
    else if (manual && m_manualEdit->text().trimmed().isEmpty()) {
        double lat = 0.0, lon = 0.0;
        if (profilePosition(lat, lon)) {
            m_manualEdit->setText(QString("%1, %2")
                .arg(QString::number(lat, 'f', 5))
                .arg(QString::number(lon, 'f', 5)));
            m_cfg->setManualPos(lat, lon);
            m_engine->beaconManualNow();
            m_manualParsedLbl->setText(tr("Taken from your profile position: %1° %2, %3° %4")
                .arg(std::fabs(lat), 0, 'f', 5).arg(lat >= 0 ? "N" : "S")
                .arg(std::fabs(lon), 0, 'f', 5).arg(lon >= 0 ? "E" : "W"));
            m_manualParsedLbl->setStyleSheet("color: " + aprsTheme::accent() + "; font-size: 9pt;");
        } else {
            m_manualParsedLbl->setText(tr("No position in your profile yet — type one and click Set"));
            m_manualParsedLbl->setStyleSheet("color: #888; font-size: 9pt;");
        }
    }
    refreshLive();
}

void MainWindow::onManualSetClicked()
{
    double lat = 0.0, lon = 0.0;
    QString err;
    if (!CoordParser::parse(m_manualEdit->text(), lat, lon, err)) {
        m_manualParsedLbl->setText(tr("Parse error: %1").arg(err));
        m_manualParsedLbl->setStyleSheet("color: #ff6060; font-size: 9pt;");
        return;
    }
    m_manualParsedLbl->setText(tr("Parsed: %1° %2, %3° %4")
        .arg(std::fabs(lat), 0, 'f', 5)
        .arg(lat >= 0 ? "N" : "S")
        .arg(std::fabs(lon), 0, 'f', 5)
        .arg(lon >= 0 ? "E" : "W"));
    m_manualParsedLbl->setStyleSheet("color: " + aprsTheme::accent() + "; font-size: 9pt;");
    m_cfg->setManualPos(lat, lon);
    // Set is an unambiguous "use these coords" instruction — force the
    // app into Manual mode even if the operator forgot to click the
    // Manual radio button first. Otherwise start() would take the GPS
    // else-branch and silently do nothing when there's no fix.
    m_cfg->setPositionMode(BeaconConfig::PosMode::Manual);
    m_posManualBtn->setChecked(true);
    // Running: the new position goes out now (and again until one beacon
    // gets through). Not running: stored for the next Start.
    m_engine->beaconManualNow();
    refreshLive();
}

void MainWindow::onSendMessage()
{
    if (auto *b = findChild<QPushButton *>("msgBtn")) {
        b->setProperty("unread", 0);
        b->setText(tr("✉  SEND MESSAGE"));
    }
    MessageDialog dlg(m_cfg, m_hub, m_msgTracker, this);
    dlg.exec();
}

// ── Touch-mode inline message compose ────────────────────────────────────

void MainWindow::onInlineTextChanged(const QString &t)
{
    if (!m_msgCount) return;
    m_msgCount->setText(QString("%1/67").arg(t.size()));
    m_msgCount->setStyleSheet(t.size() > 60
        ? "color: " + aprsTheme::accent() + "; font-size: 11pt;"
        : "color: #888; font-size: 11pt;");
}

void MainWindow::onInlineSendClicked()
{
    if (!m_msgTo) return;
    QString to = m_msgTo->text().trimmed().toUpper();
    QString tx = m_msgText->text();
    QString id = m_msgId->text().trimmed();
    if (to.isEmpty() || tx.isEmpty()) {
        m_msgStatus->setText(tr("Enter To + Text"));
        m_msgStatus->setStyleSheet("color: #ff6060; font-size: 12pt;");
        return;
    }
    {
        static const QRegularExpression okTo("^[A-Z0-9-]{1,9}$");
        if (!okTo.match(to).hasMatch()) {
            m_msgStatus->setText(tr("NOT sent: \"To\" must be 1 to 9 letters, digits or dash"));
            m_msgStatus->setStyleSheet("color: #ff6060; font-size: 12pt;");
            return;
        }
    }
    if (!m_hub->sendMessage(m_cfg->ssid(), to, m_cfg->digiPath(), tx, id)) {
        m_msgStatus->setText(tr("Send failed — no transport connected (RF: %1)")
                                 .arg(m_rf->status()));
        m_msgStatus->setStyleSheet("color: #ff6060; font-size: 12pt;");
        return;
    }
    m_msgTracker->recordSent(m_cfg->ssid(), to, id, tx);
    m_lastMsgSentTo = to;
    m_lastMsgSentId = id;

    m_msgStatus->setText(id.isEmpty()
        ? tr("Sent to %1 (no ACK expected)").arg(to)
        : tr("Sent to %1  #%2 — waiting for ACK…").arg(to).arg(id));
    m_msgStatus->setStyleSheet("color: " + aprsTheme::accent() + "; font-size: 12pt;");

    m_cfg->setLastMsgTo(to);
    m_cfg->bumpMsgId();
    m_msgText->clear();
    m_msgId->setText(QString::number(m_cfg->currentMsgId()));
    onInlineTextChanged("");
    m_msgText->setFocus();
}

void MainWindow::onTrackerChanged()
{
    if (!m_msgHistory) return;
    m_msgHistory->clear();

    // Merge sent + received, sort by time descending. Session-only,
    // capped at ~20 rows so the list stays scannable at a glance.
    struct Row { QDateTime at; QString text; QColor color; };
    QList<Row> rows;

    for (const SentMessage &m : m_msgTracker->recent(20)) {
        Row r;
        r.at = m.sentAt;
        QString mark = m.acked ? "✓" : "…";
        QString ackNote = m.acked
            ? QString("  ✓ %1").arg(m.ackedAt.toString("HH:mm:ss"))
            : QString();
        r.text = QString("↑ %1 %2  → %3  #%4  \"%5\"%6")
                    .arg(mark)
                    .arg(m.sentAt.toString("HH:mm:ss"))
                    .arg(m.to)
                    .arg(m.id.isEmpty() ? "-" : m.id)
                    .arg(m.text.left(28))
                    .arg(ackNote);
        r.color = m.acked ? QColor(aprsTheme::accent()) : QColor("#e0e0e0");
        rows.append(r);
    }
    for (const RecvMessage &r : m_msgTracker->recentReceived(20)) {
        Row row;
        row.at = r.at;
        row.text = QString("↓ %1  ← %2  #%3  \"%4\"")
                    .arg(r.at.toString("HH:mm:ss"))
                    .arg(r.from)
                    .arg(r.id.isEmpty() ? "-" : r.id)
                    .arg(r.text.left(40));
        row.color = QColor(aprsTheme::accent());   // orange = inbound message
        rows.append(row);
    }
    // Sort by timestamp descending (newest first)
    std::sort(rows.begin(), rows.end(),
              [](const Row &a, const Row &b) { return a.at > b.at; });

    int shown = 0;
    for (const Row &r : rows) {
        if (shown >= 20) break;
        auto *item = new QListWidgetItem(r.text);
        item->setForeground(r.color);
        m_msgHistory->addItem(item);
        ++shown;
    }
}

void MainWindow::onAckReceived(const QString &to, const QString &id)
{
    if (!m_msgStatus) return;
    if (to == m_lastMsgSentTo && id == m_lastMsgSentId) {
        m_msgStatus->setText(tr("✓ ACKed by %1  #%2").arg(to).arg(id));
        m_msgStatus->setStyleSheet(
            "color: " + aprsTheme::accent() + "; font-size: 12pt; font-weight: bold;");
    }
}

void MainWindow::onLockScreen()
{
    // "Sleep the display" — same behaviour as the OS idle-timer blanking
    // the screen. NOT a session lock: touching the screen wakes it back
    // up instantly, no unlock password prompt. Uses DPMS via xset which
    // is the standard X11 way to force the monitor into standby.
    //
    // Fallbacks kick in only if xset isn't on PATH or DPMS is disabled.
    struct Candidate { QString prog; QStringList args; };
    const QList<Candidate> sleepers = {
        // xset dpms force off — X11 standard, works on virtually every
        // Linux desktop with a real display. Instant screen blank; any
        // input wakes it. This is what the OS idle-timer does internally.
        { "xset", {"dpms", "force", "off"} },
        // vbetool as a fallback (older ThinkPads etc.). Same effect.
        { "vbetool", {"dpms", "off"} },
        // XDG screensaver activate — triggers whatever screensaver is
        // configured. May prompt for password on unlock depending on
        // the distro's screensaver settings — least preferred.
        { "xdg-screensaver", {"activate"} },
    };
    for (const auto &c : sleepers) {
        QProcess p;
        p.start(c.prog, c.args);
        if (!p.waitForStarted(500)) continue;
        if (!p.waitForFinished(2000)) { p.kill(); continue; }
        if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) {
            return;   // screen blanked
        }
    }
    if (m_msgStatus) {
        m_msgStatus->setText(tr("Sleep failed — DPMS not available. Try:"
                                " sudo apt install x11-xserver-utils"));
        m_msgStatus->setStyleSheet("color: #ff6060; font-size: 12pt;");
    }
}
