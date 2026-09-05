//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : Persisted operator settings for QtAprsBeacon. Stored at
//           ~/.config/liaisonos/aprsbeacon.json.
//

#pragma once

#include <QObject>
#include <QString>

class BeaconConfig : public QObject
{
    Q_OBJECT
public:
    explicit BeaconConfig(QObject *parent = nullptr);

    void load();
    void save() const;

    enum class PosMode { Auto, Manual };

    // Getters
    QString ssid() const { return m_ssid; }               // e.g. "VA2OPS-1"
    QString digiPath() const { return m_digiPath; }       // e.g. "WIDE1-1,WIDE2-1"
    QString comment() const { return m_comment; }         // free text
    QChar   symbolTable() const { return m_symbolTable; } // '/' primary, '\\' alternate
    QChar   symbolCode() const { return m_symbolCode; }   // '>' car, etc.
    int     minDistanceM() const { return m_minDistanceM; }
    PosMode positionMode() const { return m_posMode; }    // Auto (gpsd) / Manual
    double  manualLat() const { return m_manualLat; }
    double  manualLon() const { return m_manualLon; }
    bool    haveManualPos() const { return m_haveManualPos; }
    QString lastMsgTo() const { return m_lastMsgTo; }     // remembered recipient
    int     currentMsgId() const { return m_msgCounter; } // pre-fill value

    // Setters — each triggers save() + emits changed()
    void setSsid(const QString &s);
    void setDigiPath(const QString &s);
    void setComment(const QString &s);
    void setSymbol(QChar table, QChar code);
    void setMinDistanceM(int m);
    void setPositionMode(PosMode m);
    void setManualPos(double lat, double lon);
    void setLastMsgTo(const QString &to);
    // Bump the message counter (advances 1 → 2 → … 99999 → 1). Called
    // after a successful send so the next Send-Message dialog opens with
    // a fresh id pre-filled.
    void bumpMsgId();

signals:
    void changed();

private:
    void ensureDir() const;

    QString m_path;
    QString m_ssid        = "N0CALL-2";
    QString m_digiPath    = "WIDE1-1,WIDE2-1";
    QString m_comment     = "LiaisonOS mobile";
    QChar   m_symbolTable = '/';
    QChar   m_symbolCode  = '>';    // car
    int     m_minDistanceM = 50;
    PosMode m_posMode     = PosMode::Auto;
    bool    m_haveManualPos = false;
    double  m_manualLat   = 0.0;
    double  m_manualLon   = 0.0;
    QString m_lastMsgTo;
    int     m_msgCounter = 1;   // starts at 1 (human-friendly, not epoch nonsense)
};
