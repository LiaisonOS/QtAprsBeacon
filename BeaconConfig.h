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
    // Periodic (time-based) beacon interval in minutes; 0 = distance-only.
    // Keeps a stationary station alive on the map (aprs.fi expires silent ones).
    int     beaconIntervalMin() const { return m_beaconIntervalMin; }
    PosMode positionMode() const { return m_posMode; }    // Auto (gpsd) / Manual
    double  manualLat() const { return m_manualLat; }
    double  manualLon() const { return m_manualLon; }
    bool    haveManualPos() const { return m_haveManualPos; }
    QString lastMsgTo() const { return m_lastMsgTo; }     // remembered recipient
    int     currentMsgId() const { return m_msgCounter; } // pre-fill value

    // Transports + i-gate (all default to the pre-2.4.4 RF-only behaviour).
    bool    rfEnabled() const { return m_rfEnabled; }         // RF via Direwolf/KISS
    bool    aprsisEnabled() const { return m_aprsisEnabled; } // internet via APRS-IS
    QString aprsisServer() const { return m_aprsisServer; }   // host
    int     aprsisPort() const { return m_aprsisPort; }
    // Configured passcode, or -1 meaning "derive it from the callsign".
    int     aprsisPasscode() const { return m_aprsisPasscode; }
    QString aprsisFilter() const { return m_aprsisFilter; }
    bool    igateEnabled() const { return m_igateEnabled; }     // RF→IS forwarding
    bool    igateTxEnabled() const { return m_igateTxEnabled; } // IS→RF msg gating
    int     igateHeardMinutes() const { return m_igateHeardMinutes; }
    QString igatePathToRf() const { return m_igatePathToRf; }

    // Setters — each triggers save() + emits changed()
    void setSsid(const QString &s);
    void setDigiPath(const QString &s);
    void setComment(const QString &s);
    void setSymbol(QChar table, QChar code);
    void setMinDistanceM(int m);
    void setBeaconIntervalMin(int minutes);
    void setPositionMode(PosMode m);
    void setManualPos(double lat, double lon);
    void setLastMsgTo(const QString &to);
    // Bump the message counter (advances 1 → 2 → … 99999 → 1). Called
    // after a successful send so the next Send-Message dialog opens with
    // a fresh id pre-filled.
    void bumpMsgId();

    void setRfEnabled(bool on);
    void setAprsisEnabled(bool on);
    void setAprsisServer(const QString &host);
    void setAprsisPort(int port);
    void setAprsisPasscode(int code);        // -1 = auto-derive
    void setAprsisFilter(const QString &f);
    void setIgateEnabled(bool on);
    void setIgateTxEnabled(bool on);
    void setIgateHeardMinutes(int minutes);
    void setIgatePathToRf(const QString &p);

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
    int     m_beaconIntervalMin = 30;   // periodic beacon; 0 = distance-only
    PosMode m_posMode     = PosMode::Auto;
    bool    m_haveManualPos = false;
    double  m_manualLat   = 0.0;
    double  m_manualLon   = 0.0;
    QString m_lastMsgTo;
    int     m_msgCounter = 1;   // starts at 1 (human-friendly, not epoch nonsense)

    // Transports + i-gate. Defaults reproduce the original RF-only station.
    bool    m_rfEnabled        = true;
    bool    m_aprsisEnabled    = false;
    QString m_aprsisServer     = "rotate.aprs2.net";
    int     m_aprsisPort       = 14580;
    int     m_aprsisPasscode   = -1;       // -1 = derive from callsign
    QString m_aprsisFilter     = "m/50";   // stations within 50 km of me
    bool    m_igateEnabled     = false;    // forward RF → APRS-IS
    bool    m_igateTxEnabled   = false;    // gate APRS-IS messages → RF (flood risk)
    int     m_igateHeardMinutes = 30;      // "recently heard on RF" window
    QString m_igatePathToRf    = "WIDE1-1";
};
