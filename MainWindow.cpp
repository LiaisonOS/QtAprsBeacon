//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : MainWindow — implementation.
//

#include "MainWindow.h"
#include "CoordParser.h"
#include "MessageDialog.h"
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

MainWindow::MainWindow(bool touch, QWidget *parent)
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
        "QGroupBox { color: #ffa500; border: 1px solid #333; border-radius: 6px;"
        "            margin-top: 14px; padding-top: 14px; font-size: %1pt; "
        "            font-weight: bold; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 6px; }"
        "QLineEdit, QSpinBox, QComboBox { background: #1e1e1e; color: #e0e0e0;"
        "                                  border: 1px solid #333; border-radius: 6px;"
        "                                  padding: %2px 10px; font-size: %3pt; }"
        "QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled {"
        "    background: #161616; color: #555; border-color: #2a2a2a; }"
        "QComboBox QAbstractItemView { background: #1e1e1e; color: #e0e0e0;"
        "                              selection-background-color: #ffa500;"
        "                              selection-color: #000; }"
        "QRadioButton { color: #e0e0e0; font-size: %1pt; padding: 4px; }"
        "QRadioButton:checked { color: #40cc60; font-weight: bold; }"
        "QRadioButton::indicator { width: %4px; height: %4px; }"
        "QRadioButton::indicator:checked { background: #40cc60; "
        "                                   border: 2px solid #40cc60; "
        "                                   border-radius: %6px; }"
        "QRadioButton::indicator:unchecked { background: #1e1e1e; "
        "                                     border: 2px solid #555; "
        "                                     border-radius: %6px; }"
        "QListWidget { background: #0d0d0d; color: #e0e0e0; border: 1px solid #333;"
        "              border-radius: 6px; font-size: %5pt; }"
        "QListWidget::item { padding: 3px 8px; }"
    ).arg(labelPt).arg(inputPad).arg(inputPt)
     .arg(m_touch ? 22 : 14)
     .arg(m_touch ? 12 : 10)
     .arg(m_touch ? 11 : 7));      // %6 — indicator border-radius (half of size)

    m_cfg        = new BeaconConfig(this);
    m_gps        = new GpsClient(this);
    m_tx         = new KissTx(this);
    m_msgTracker = new MessageTracker(m_tx, m_cfg, this);
    m_engine     = new BeaconEngine(m_cfg, m_gps, m_tx, this);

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

    m_symbolBox   = new QComboBox();
    // Table + code as one string in itemData "table:code"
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
    cfgForm->addRow(tr("Comment:"),          m_commentEdit);
    cfgForm->addRow(tr("Min distance:"),     m_distSpin);

    // ── Position source ──────────────────────────────────────────────────
    m_posGpsBtn    = new QRadioButton(tr("GPS (auto via gpsd)"));
    m_posManualBtn = new QRadioButton(tr("Manual (enter coords)"));
    auto *posGrp = new QButtonGroup(this);
    posGrp->addButton(m_posGpsBtn);
    posGrp->addButton(m_posManualBtn);
    // Always default to GPS on startup regardless of the last-saved mode.
    // Operator intent per field-testing feedback: "prioritize the GPSd
    // when on start" — the common case is drive-around beaconing; Manual
    // is the exception used when GPS is unavailable. Force the mode + save
    // so the engine matches what the radio button shows.
    m_posGpsBtn->setChecked(true);
    m_cfg->setPositionMode(BeaconConfig::PosMode::Auto);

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
            "QPushButton { background: #2a2a2a; color: #ffa500; font-weight: bold;"
            "              border: 2px solid #ffa500; border-radius: 6px;"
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
        "QPushButton { background: #ffa500; color: #000; font-weight: bold; "
        "              border: none; border-radius: 6px; padding: 12px 26px; "
        "              font-size: 14pt; }"
        "QPushButton:hover { background: #ffb733; }");

    // Desktop: Send Message button opens modal dialog.
    // Touch: no dialog button — the inline "Messages" panel below the
    //        Start button carries the compose flow.
    QPushButton *msgBtn = nullptr;
    if (!m_touch) {
        msgBtn = new QPushButton(tr("✉  SEND MESSAGE"));
        msgBtn->setStyleSheet(
            "QPushButton { background: #2a2a2a; color: #ffa500; font-weight: bold; "
            "              border: 2px solid #ffa500; border-radius: 6px; "
            "              padding: 12px 26px; font-size: 14pt; }"
            "QPushButton:hover { background: #3a3a3a; }");
        connect(msgBtn, &QPushButton::clicked, this, &MainWindow::onSendMessage);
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
            "QTabBar::tab:selected { background: #ffa500; color: #000; font-weight: bold; }"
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
            "QPushButton { background: #ffa500; color: #000; font-weight: bold;"
            "              border: none; border-radius: 6px; padding: 12px 26px;"
            "              font-size: 14pt; min-height: 30px; min-width: 130px; }"
            "QPushButton:hover { background: #ffb733; }");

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
        title->setStyleSheet("color: #ffa500; font-size: 16pt; font-weight: bold;");
        topBar->addWidget(title);
        topBar->addStretch();
        if (lockBtn) {
            topBar->addWidget(lockBtn);
            topBar->addSpacing(8);
        }
        topBar->addWidget(closeBtn);
        root->addLayout(topBar);
    }

    root->addWidget(cfgGroup);   // hidden in touch mode above
    root->addWidget(posGroup);
    root->addWidget(liveGroup);
    root->addLayout(btnRow);
    if (msgTabs) root->addWidget(msgTabs, 1);   // touch: tabs fill screen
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
            "QMenuBar::item:selected { background: #ffa500; color: #000; }"
            "QMenu { background: #1e1e1e; color: #e0e0e0; border: 1px solid #333; }"
            "QMenu::item:selected { background: #ffa500; color: #000; }");
    }

    // ── Wiring ────────────────────────────────────────────────────────────
    connect(m_ssidEdit,    &QLineEdit::editingFinished, this, [this]() {
        m_cfg->setSsid(m_ssidEdit->text().trimmed().toUpper());
    });
    connect(m_pathEdit,    &QLineEdit::editingFinished, this, [this]() {
        m_cfg->setDigiPath(m_pathEdit->text().trimmed().toUpper());
    });
    connect(m_commentEdit, &QLineEdit::editingFinished, this, [this]() {
        m_cfg->setComment(m_commentEdit->text());
    });
    connect(m_distSpin,    QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int v) { m_cfg->setMinDistanceM(v); });
    connect(m_symbolBox,   QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
        QString code = m_symbolBox->currentData().toString();  // "/>"
        if (code.size() >= 2)
            m_cfg->setSymbol(code.at(0), code.at(1));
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
                "QPushButton { background: #ffa500; color: #000; font-weight: bold; "
                "              border: none; border-radius: 6px; padding: 12px 26px; "
                "              font-size: 14pt; }"
                "QPushButton:hover { background: #ffb733; }");
        }
        refreshLive();
    });
    connect(m_engine, &BeaconEngine::beaconFired,     this, &MainWindow::refreshLive);
    connect(m_engine, &BeaconEngine::distanceChanged, this, &MainWindow::refreshLive);
    connect(m_gps,    &GpsClient::statusChanged,      this, &MainWindow::refreshLive);
    connect(m_tx,     &KissTx::statusChanged,         this, &MainWindow::refreshLive);

    // 1s tick so "N seconds ago" stays fresh even when nothing else changes
    m_uiTick = new QTimer(this);
    m_uiTick->setInterval(1000);
    connect(m_uiTick, &QTimer::timeout, this, &MainWindow::refreshLive);
    m_uiTick->start();

    refreshLive();
    // Initial enable state — Manual widgets disabled because we default
    // to GPS mode at startup. onPosModeToggled maintains this on any
    // radio-button change thereafter.
    m_manualEdit->setEnabled(false);
    m_manualSetBtn->setEnabled(false);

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
            m_gpsLbl->setStyleSheet("color: #ffa500;");   // orange = operator-set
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
        m_gpsLbl->setStyleSheet("color: #40cc60;");
    } else {
        m_gpsLbl->setText(tr("GPS: %1 — waiting for fix").arg(m_gps->status()));
        m_gpsLbl->setStyleSheet("color: #ff6060;");
    }

    // KISS
    m_kissLbl->setText(tr("KISS: %1").arg(m_tx->status()));
    m_kissLbl->setStyleSheet(m_tx->isConnected()
        ? "color: #40cc60;" : "color: #ff6060;");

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
    m_manualParsedLbl->setStyleSheet("color: #40cc60; font-size: 9pt;");
    m_cfg->setManualPos(lat, lon);
    // Set is an unambiguous "use these coords" instruction — force the
    // app into Manual mode even if the operator forgot to click the
    // Manual radio button first. Otherwise start() would take the GPS
    // else-branch and silently do nothing when there's no fix.
    m_cfg->setPositionMode(BeaconConfig::PosMode::Manual);
    m_posManualBtn->setChecked(true);
    // If in Manual mode AND running, this triggers a beacon (or updates
    // reference point). If not running, just stored for next Start.
    m_engine->setManualPosition(lat, lon);
    refreshLive();
}

void MainWindow::onSendMessage()
{
    MessageDialog dlg(m_cfg, m_tx, m_msgTracker, this);
    dlg.exec();
}

// ── Touch-mode inline message compose ────────────────────────────────────

void MainWindow::onInlineTextChanged(const QString &t)
{
    if (!m_msgCount) return;
    m_msgCount->setText(QString("%1/67").arg(t.size()));
    m_msgCount->setStyleSheet(t.size() > 60
        ? "color: #ffa500; font-size: 11pt;"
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
    if (!m_tx->sendMessage(m_cfg->ssid(), to, m_cfg->digiPath(), tx, id)) {
        m_msgStatus->setText(tr("Send failed: %1").arg(m_tx->status()));
        m_msgStatus->setStyleSheet("color: #ff6060; font-size: 12pt;");
        return;
    }
    m_msgTracker->recordSent(m_cfg->ssid(), to, id, tx);
    m_lastMsgSentTo = to;
    m_lastMsgSentId = id;

    m_msgStatus->setText(id.isEmpty()
        ? tr("Sent to %1 (no ACK expected)").arg(to)
        : tr("Sent to %1  #%2 — waiting for ACK…").arg(to).arg(id));
    m_msgStatus->setStyleSheet("color: #40cc60; font-size: 12pt;");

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
        r.color = m.acked ? QColor("#40cc60") : QColor("#e0e0e0");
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
        row.color = QColor("#ffb050");   // orange = inbound message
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
            "color: #40cc60; font-size: 12pt; font-weight: bold;");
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
