//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : BeaconConfig — implementation.
//

#include <QJsonParseError>
#include <QProcess>
#include <QSaveFile>
#include "BeaconConfig.h"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

// Read the operator callsign from LiaisonOS's canonical user config
// (~/.config/liaisonos/user.json → "callsign"). Returns empty string if
// the file is missing or the field isn't set — caller falls back to a
// safe placeholder in that case.
static QString readUserCallsign()
{
    QString path = QStandardPaths::writableLocation(
        QStandardPaths::GenericConfigLocation) + "/liaisonos/user.json";
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    auto o = QJsonDocument::fromJson(f.readAll()).object();
    return o.value("callsign").toString().trimmed().toUpper();
}

BeaconConfig::BeaconConfig(QObject *parent) : QObject(parent)
{
    QString base = QStandardPaths::writableLocation(
        QStandardPaths::GenericConfigLocation);
    m_path = base + "/liaisonos/aprsbeacon.json";
    load();
}

void BeaconConfig::ensureDir() const
{
    QDir().mkpath(QFileInfo(m_path).absolutePath());
}

void BeaconConfig::load()
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) {
        // First launch — pre-seed SSID from user.json's callsign so the
        // operator doesn't have to retype what LiaisonOS already knows.
        // Default SSID suffix "-2" (rather than "-9 mobile") since the
        // operator picks their own use case; -2 is a safe generic value
        // that won't clash with common assignments (-9 mobile, -1 primary).
        QString call = readUserCallsign();
        if (!call.isEmpty()) m_ssid = call + "-2";
        return;
    }
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
        // The settings file is there but cannot be read (a save cut short by a
        // power loss). It is NOT taken for "all defaults": the callsign comes
        // from the LiaisonOS profile again, and the operator is told - on the
        // touch layout the callsign box is hidden, and the station could have
        // beaconed as N0CALL-2 unnoticed.
        QString call = readUserCallsign();
        if (!call.isEmpty()) m_ssid = call + "-2";
        QProcess::startDetached("notify-send", {"-u", "critical", "-i", "dialog-warning",
            "LiaisonOS APRS Beacon",
            "The APRS Beacon settings file could not be read (" + perr.errorString() + "). "
            "Default settings are in use" + (call.isEmpty() ? QString(".") : " with callsign " + m_ssid + ".")
            + " Check the callsign, passcode and position before starting."});
        return;
    }
    auto o = doc.object();
    if (o.contains("ssid"))       m_ssid       = o.value("ssid").toString();
    if (o.contains("digi_path"))  m_digiPath   = o.value("digi_path").toString();
    if (o.contains("comment"))    m_comment    = o.value("comment").toString();
    if (o.contains("sym_table"))  m_symbolTable = o.value("sym_table").toString(QStringLiteral("/")).at(0);
    if (o.contains("sym_code"))   m_symbolCode  = o.value("sym_code").toString(QStringLiteral(">")).at(0);
    if (o.contains("min_distance_m")) {
        int d = o.value("min_distance_m").toInt(50);
        if (d < 5) d = 5;
        m_minDistanceM = d;
    }
    if (o.contains("beacon_interval_min")) {
        int v = o.value("beacon_interval_min").toInt(30);
        if (v < 0)    v = 0;
        if (v > 1440) v = 1440;
        m_beaconIntervalMin = v;
    }
    if (o.contains("pos_mode"))
        m_posMode = (o.value("pos_mode").toString() == "manual")
                    ? PosMode::Manual : PosMode::Auto;
    if (o.contains("manual_lat") && o.contains("manual_lon")) {
        m_manualLat = o.value("manual_lat").toDouble();
        m_manualLon = o.value("manual_lon").toDouble();
        m_haveManualPos = true;
    }
    if (o.contains("last_msg_to")) m_lastMsgTo = o.value("last_msg_to").toString();
    if (o.contains("msg_counter")) {
        int v = o.value("msg_counter").toInt(1);
        if (v < 1)     v = 1;
        if (v > 99999) v = 1;
        m_msgCounter = v;
    }
    // Transports + i-gate — absent keys keep the RF-only defaults above, so an
    // existing aprsbeacon.json behaves exactly as before the upgrade.
    if (o.contains("rf_enabled"))      m_rfEnabled      = o.value("rf_enabled").toBool(true);
    if (o.contains("aprsis_enabled"))  m_aprsisEnabled  = o.value("aprsis_enabled").toBool(false);
    if (o.contains("aprsis_server"))   m_aprsisServer   = o.value("aprsis_server").toString(m_aprsisServer);
    if (o.contains("aprsis_port")) {
        int p = o.value("aprsis_port").toInt(14580);
        if (p > 0 && p < 65536) m_aprsisPort = p;
    }
    if (o.contains("aprsis_passcode")) m_aprsisPasscode = o.value("aprsis_passcode").toInt(-1);
    if (o.contains("aprsis_filter"))   m_aprsisFilter   = o.value("aprsis_filter").toString(m_aprsisFilter);
    if (o.contains("igate_enabled"))   m_igateEnabled   = o.value("igate_enabled").toBool(false);
    if (o.contains("igate_tx_enabled")) m_igateTxEnabled = o.value("igate_tx_enabled").toBool(false);
    if (o.contains("igate_heard_minutes")) {
        int m = o.value("igate_heard_minutes").toInt(30);
        if (m < 1)    m = 1;
        if (m > 1440) m = 1440;
        m_igateHeardMinutes = m;
    }
    if (o.contains("igate_path_to_rf")) m_igatePathToRf = o.value("igate_path_to_rf").toString(m_igatePathToRf);
}

void BeaconConfig::save() const
{
    ensureDir();
    QJsonObject o;
    o["ssid"]           = m_ssid;
    o["digi_path"]      = m_digiPath;
    o["comment"]        = m_comment;
    o["sym_table"]      = QString(m_symbolTable);
    o["sym_code"]       = QString(m_symbolCode);
    o["min_distance_m"] = m_minDistanceM;
    o["beacon_interval_min"] = m_beaconIntervalMin;
    o["pos_mode"]       = (m_posMode == PosMode::Manual ? "manual" : "auto");
    if (m_haveManualPos) {
        o["manual_lat"] = m_manualLat;
        o["manual_lon"] = m_manualLon;
    }
    if (!m_lastMsgTo.isEmpty()) o["last_msg_to"] = m_lastMsgTo;
    o["msg_counter"] = m_msgCounter;
    o["rf_enabled"]          = m_rfEnabled;
    o["aprsis_enabled"]      = m_aprsisEnabled;
    o["aprsis_server"]       = m_aprsisServer;
    o["aprsis_port"]         = m_aprsisPort;
    o["aprsis_passcode"]     = m_aprsisPasscode;
    o["aprsis_filter"]       = m_aprsisFilter;
    o["igate_enabled"]       = m_igateEnabled;
    o["igate_tx_enabled"]    = m_igateTxEnabled;
    o["igate_heard_minutes"] = m_igateHeardMinutes;
    o["igate_path_to_rf"]    = m_igatePathToRf;
    // Whole file or nothing: written beside and swapped in. (Written in place,
    // a power loss in mid-write left an empty file - and all settings gone.)
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly)) { qWarning("APRS Beacon settings NOT saved: %s", qPrintable(f.errorString())); return; }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    if (!f.commit()) qWarning("APRS Beacon settings NOT saved: %s", qPrintable(f.errorString()));
}

void BeaconConfig::setSsid(const QString &s)
{ if (m_ssid == s) return; m_ssid = s; save(); emit changed(); }

void BeaconConfig::setDigiPath(const QString &s)
{ if (m_digiPath == s) return; m_digiPath = s; save(); emit changed(); }

void BeaconConfig::setComment(const QString &s)
{ if (m_comment == s) return; m_comment = s; save(); emit changed(); }

void BeaconConfig::setSymbol(QChar table, QChar code)
{
    if (m_symbolTable == table && m_symbolCode == code) return;
    m_symbolTable = table; m_symbolCode = code;
    save(); emit changed();
}

void BeaconConfig::setMinDistanceM(int m)
{
    if (m < 5) m = 5;
    if (m_minDistanceM == m) return;
    m_minDistanceM = m; save(); emit changed();
}

void BeaconConfig::setBeaconIntervalMin(int minutes)
{
    if (minutes < 0)    minutes = 0;
    if (minutes > 1440) minutes = 1440;
    if (m_beaconIntervalMin == minutes) return;
    m_beaconIntervalMin = minutes;
    save();
    emit changed();
}

void BeaconConfig::setPositionMode(PosMode m)
{
    if (m_posMode == m) return;
    m_posMode = m; save(); emit changed();
}

void BeaconConfig::setManualPos(double lat, double lon)
{
    m_manualLat = lat; m_manualLon = lon; m_haveManualPos = true;
    save(); emit changed();
}

void BeaconConfig::setLastMsgTo(const QString &to)
{
    QString up = to.trimmed().toUpper();
    if (m_lastMsgTo == up) return;
    m_lastMsgTo = up; save(); emit changed();
}

void BeaconConfig::bumpMsgId()
{
    ++m_msgCounter;
    if (m_msgCounter > 99999) m_msgCounter = 1;
    save();
    emit changed();
}

void BeaconConfig::setRfEnabled(bool on)
{ if (m_rfEnabled == on) return; m_rfEnabled = on; save(); emit changed(); }

void BeaconConfig::setAprsisEnabled(bool on)
{ if (m_aprsisEnabled == on) return; m_aprsisEnabled = on; save(); emit changed(); }

void BeaconConfig::setAprsisServer(const QString &host)
{ QString h = host.trimmed(); if (m_aprsisServer == h || h.isEmpty()) return; m_aprsisServer = h; save(); emit changed(); }

void BeaconConfig::setAprsisPort(int port)
{ if (port <= 0 || port >= 65536 || m_aprsisPort == port) return; m_aprsisPort = port; save(); emit changed(); }

void BeaconConfig::setAprsisPasscode(int code)
{ if (m_aprsisPasscode == code) return; m_aprsisPasscode = code; save(); emit changed(); }

void BeaconConfig::setAprsisFilter(const QString &f)
{ QString v = f.trimmed(); if (m_aprsisFilter == v) return; m_aprsisFilter = v; save(); emit changed(); }

void BeaconConfig::setIgateEnabled(bool on)
{ if (m_igateEnabled == on) return; m_igateEnabled = on; save(); emit changed(); }

void BeaconConfig::setIgateTxEnabled(bool on)
{ if (m_igateTxEnabled == on) return; m_igateTxEnabled = on; save(); emit changed(); }

void BeaconConfig::setIgateHeardMinutes(int minutes)
{
    if (minutes < 1)    minutes = 1;
    if (minutes > 1440) minutes = 1440;
    if (m_igateHeardMinutes == minutes) return;
    m_igateHeardMinutes = minutes;
    save();
    emit changed();
}

void BeaconConfig::setIgatePathToRf(const QString &p)
{ QString v = p.trimmed().toUpper(); if (m_igatePathToRf == v) return; m_igatePathToRf = v; save(); emit changed(); }
