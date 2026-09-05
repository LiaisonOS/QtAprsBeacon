//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : BeaconConfig — implementation.
//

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
    auto o = QJsonDocument::fromJson(f.readAll()).object();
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
    o["pos_mode"]       = (m_posMode == PosMode::Manual ? "manual" : "auto");
    if (m_haveManualPos) {
        o["manual_lat"] = m_manualLat;
        o["manual_lon"] = m_manualLon;
    }
    if (!m_lastMsgTo.isEmpty()) o["last_msg_to"] = m_lastMsgTo;
    o["msg_counter"] = m_msgCounter;
    QFile f(m_path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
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
