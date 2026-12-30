//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : MessageDialog — implementation. Touch-sized (7" screen,
//           gloved fingers). Live ACK status via MessageTracker.
//

#include "Theme.h"
#include "MessageDialog.h"
#include <QScrollArea>
#include <QScroller>
#include <QFrame>
#include <QScreen>
#include <QGuiApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QDateTime>
#include <QRegularExpression>

MessageDialog::MessageDialog(BeaconConfig *cfg, TransportHub *tx,
                             MessageTracker *tracker, QWidget *parent)
    : QDialog(parent)
    , m_cfg(cfg)
    , m_tx(tx)
    , m_tracker(tracker)
{
    setWindowTitle(tr("Send APRS Message"));
    setModal(true);
    // Fits any screen: the form + history scroll, the buttons stay pinned
    // (see the layout below); the opening size follows the screen.
    setMinimumSize(520, 320);

    setStyleSheet(
        "QDialog { background: #1a1a1a; color: #e0e0e0; }"
        "QLabel  { color: #e0e0e0; font-size: 14pt; }"
        "QLineEdit { background: #1e1e1e; color: #e0e0e0; border: 1px solid #333;"
        "            border-radius: 6px; padding: 10px 12px; font-size: 15pt;"
        "            min-height: 30px; }"
        "QListWidget { background: #0d0d0d; color: #e0e0e0; border: 1px solid #333;"
        "              border-radius: 6px; font-size: 12pt; }"
        "QListWidget::item { padding: 4px 8px; }"
    );

    m_toEdit = new QLineEdit(m_cfg->lastMsgTo());
    m_toEdit->setPlaceholderText("VE2ABC-1");

    m_textEdit = new QLineEdit();
    m_textEdit->setPlaceholderText(tr("your message (67 chars max)"));
    m_textEdit->setMaxLength(67);

    m_msgIdEdit = new QLineEdit();
    m_msgIdEdit->setMaxLength(5);

    m_countLbl = new QLabel(tr("0/67"));
    m_countLbl->setStyleSheet("color: #888; font-size: 11pt;");
    m_countLbl->setAlignment(Qt::AlignRight);

    m_statusLbl = new QLabel("");
    m_statusLbl->setStyleSheet("color: #888; font-size: 13pt;");
    m_statusLbl->setWordWrap(true);
    m_statusLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_statusLbl->setMinimumWidth(0);

    // Bigger label font for touch — inline QLabel in the form
    auto *fromLbl = new QLabel(m_cfg->ssid());
    fromLbl->setStyleSheet("color: " + aprsTheme::accent() + "; font-size: 15pt; font-weight: bold;");

    auto *form = new QFormLayout();
    form->setSpacing(12);
    form->setLabelAlignment(Qt::AlignRight);
    form->addRow(tr("From:"),   fromLbl);
    form->addRow(tr("To:"),     m_toEdit);
    form->addRow(tr("Text:"),   m_textEdit);
    form->addRow(tr("Msg #:"),  m_msgIdEdit);
    form->addRow(QString(),     m_countLbl);

    // ── Big touch buttons ─────────────────────────────────────────────────
    m_sendBtn      = new QPushButton(tr("✉  SEND"));
    auto *closeBtn = new QPushButton(tr("Close"));
    const QString sendStyle =
        "QPushButton { background: " + aprsTheme::accent() + "; color: #000; font-weight: bold;"
        "              border: none; border-radius: 6px; padding: 16px 32px;"
        "              font-size: 16pt; min-height: 40px; }"
        "QPushButton:hover { background: " + aprsTheme::accent() + "; }"
        "QPushButton:disabled { background: #444; color: #777; }";
    const QString closeStyle =
        "QPushButton { background: #333; color: white; border: none;"
        "              border-radius: 6px; padding: 16px 32px;"
        "              font-size: 16pt; min-height: 40px; }"
        "QPushButton:hover { background: #444; }";
    m_sendBtn->setStyleSheet(sendStyle);
    closeBtn->setStyleSheet(closeStyle);

    auto *btnRow = new QHBoxLayout();
    btnRow->addWidget(closeBtn);
    btnRow->addStretch();
    btnRow->addWidget(m_sendBtn);

    // ── History with ACK status ───────────────────────────────────────────
    m_history = new QListWidget();
    m_history->setMinimumHeight(140);
    m_history->setSelectionMode(QAbstractItemView::NoSelection);

    auto *historyLbl = new QLabel(tr("Recent sent (✓ = ACKed):"));
    historyLbl->setStyleSheet("color: " + aprsTheme::accent() + "; font-size: 12pt; font-weight: bold;");

    // Form, status and history scroll; Close / Send stay pinned at the
    // bottom, so SEND is always reachable on a small or scaled screen.
    auto *body  = new QWidget();
    body->setStyleSheet("background: #1a1a1a;");
    auto *bodyV = new QVBoxLayout(body);
    bodyV->setContentsMargins(0, 0, 6, 0);
    bodyV->setSpacing(14);
    bodyV->addLayout(form);
    bodyV->addWidget(m_statusLbl);
    bodyV->addSpacing(6);
    bodyV->addWidget(historyLbl);
    bodyV->addWidget(m_history, 1);
    auto *scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(
        "QScrollArea { background: #1a1a1a; }"
        "QScrollBar:vertical { background: #1a1a1a; width: 16px; margin: 0; }"
        "QScrollBar::handle:vertical { background: #444; border-radius: 8px; min-height: 40px; }"
        "QScrollBar::handle:vertical:hover { background: " + aprsTheme::accent() + "; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }");
    scroll->setWidget(body);
    QScroller::grabGesture(scroll->viewport(), QScroller::LeftMouseButtonGesture);   // finger drag

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 16);
    layout->setSpacing(12);
    layout->addWidget(scroll, 1);
    layout->addLayout(btnRow);        // pinned

    // ── Wiring ────────────────────────────────────────────────────────────
    connect(m_textEdit, &QLineEdit::textChanged,
            this, &MessageDialog::onTextChanged);
    connect(m_sendBtn,  &QPushButton::clicked,
            this, &MessageDialog::onSendClicked);
    connect(closeBtn,   &QPushButton::clicked, this, &QDialog::reject);

    // Live-update on any tracker change (record OR ack)
    connect(m_tracker, &MessageTracker::listChanged,
            this, &MessageDialog::onTrackerChanged);
    connect(m_tracker, &MessageTracker::ackReceived,
            this, &MessageDialog::onAckReceived);

    // Initial pre-fill from persistent msg counter (starts at 1)
    m_msgIdEdit->setText(QString::number(m_cfg->currentMsgId()));

    // Open at a size that fits the screen it is on (title bar + panel left
    // out): the full form when there is room, scrolling when there is not.
    if (QScreen *sc = parent ? parent->screen() : QGuiApplication::primaryScreen()) {
        const QRect av = sc->availableGeometry();
        resize(qMin(760, av.width() - 40), qMin(sizeHint().height(), av.height() - 60));
    }

    onTextChanged(m_textEdit->text());
    refreshHistory();
}

void MessageDialog::onTextChanged(const QString &t)
{
    m_countLbl->setText(QString("%1/67").arg(t.size()));
    m_countLbl->setStyleSheet(t.size() > 60
        ? "color: " + aprsTheme::accent() + "; font-size: 11pt;" : "color: #888; font-size: 11pt;");
}

void MessageDialog::onSendClicked()
{
    QString to = m_toEdit->text().trimmed().toUpper();
    QString tx = m_textEdit->text();
    QString id = m_msgIdEdit->text().trimmed();

    if (to.isEmpty()) {
        m_statusLbl->setText(tr("Enter a recipient callsign."));
        m_statusLbl->setStyleSheet("color: #ff6060; font-size: 13pt;");
        m_toEdit->setFocus();
        return;
    }
    if (tx.isEmpty()) {
        m_statusLbl->setText(tr("Enter some message text."));
        m_statusLbl->setStyleSheet("color: #ff6060; font-size: 13pt;");
        m_textEdit->setFocus();
        return;
    }
    // The address field on the air holds 9 characters. A longer one was cut
    // in silence and the message went to somebody else's address.
    static const QRegularExpression rx("^[A-Z0-9-]{1,9}$");
    if (!rx.match(to).hasMatch()) {
        m_statusLbl->setText(tr("NOT sent: the recipient must be 1 to 9 letters, digits or dash."));
        m_statusLbl->setStyleSheet("color: #ff6060; font-size: 13pt;");
        m_toEdit->setFocus();
        return;
    }

    if (!m_tx->sendMessage(m_cfg->ssid(), to,
                           m_cfg->digiPath(), tx, id)) {
        m_statusLbl->setText(tr("Send failed — no transport connected "
                                "(check RF / APRS-IS status)"));
        m_statusLbl->setStyleSheet("color: #ff6060; font-size: 13pt;");
        return;
    }
    // Register with tracker so incoming ACKs can be matched.
    m_tracker->recordSent(m_cfg->ssid(), to, id, tx);
    m_lastSentTo = to;
    m_lastSentId = id;

    m_statusLbl->setText(id.isEmpty()
        ? tr("Sent to %1 (no ACK expected — msg # blank)").arg(to)
        : tr("Sent to %1 (msg #%2) — waiting for ACK…").arg(to).arg(id));
    m_statusLbl->setStyleSheet("color: " + aprsTheme::accent() + "; font-size: 13pt;");

    // Update persistent state
    m_cfg->setLastMsgTo(to);
    m_cfg->bumpMsgId();
    m_textEdit->clear();
    onTextChanged("");
    m_msgIdEdit->setText(QString::number(m_cfg->currentMsgId()));
    m_textEdit->setFocus();
    refreshHistory();
}

void MessageDialog::onTrackerChanged()
{
    refreshHistory();
}

void MessageDialog::onAckReceived(const QString &to, const QString &id)
{
    if (to == m_lastSentTo && id == m_lastSentId) {
        m_statusLbl->setText(tr("✓ ACKed by %1 (msg #%2)")
                                .arg(to).arg(id));
        m_statusLbl->setStyleSheet("color: " + aprsTheme::accent() + "; font-size: 13pt; font-weight: bold;");
    }
    refreshHistory();
}

void MessageDialog::refreshHistory()
{
    m_history->clear();
    for (const SentMessage &m : m_tracker->recent(10)) {
        QString mark = m.acked ? "✓" : "…";
        QString when = m.sentAt.toString("HH:mm:ss");
        QString ackNote;
        if (m.acked) {
            ackNote = QString("  ✓ %1").arg(m.ackedAt.toString("HH:mm:ss"));
        }
        QString line = QString("%1 %2  → %3  #%4  \"%5\"%6")
            .arg(mark)
            .arg(when)
            .arg(m.to)
            .arg(m.id.isEmpty() ? "-" : m.id)
            .arg(m.text.left(30))
            .arg(ackNote);
        auto *item = new QListWidgetItem(line);
        if (m.acked)
            item->setForeground(QColor(aprsTheme::accent()));
        else
            item->setForeground(QColor("#e0e0e0"));
        m_history->addItem(item);
    }
    for (const RecvMessage &r : m_tracker->recentReceived(10)) {
        auto *item = new QListWidgetItem(QString("↓ %1  ← %2  #%3  \"%4\"")
            .arg(r.at.toString("HH:mm:ss")).arg(r.from)
            .arg(r.id.isEmpty() ? "-" : r.id).arg(r.text));
        item->setForeground(QColor(aprsTheme::accent()));
        m_history->insertItem(0, item);
    }
}
