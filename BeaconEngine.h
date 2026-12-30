//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : Distance-triggered beacon engine. Listens for GPS position
//           updates, maintains a last-beaconed reference point, and
//           fires KissTx when the operator has moved ≥ min-distance
//           since the last beacon. No timers — every trigger is a
//           direct consequence of a position change from the GPS.
//

#pragma once

#include <QObject>
#include <QTimer>
#include "BeaconConfig.h"
#include "GpsClient.h"
#include "TransportHub.h"

class BeaconEngine : public QObject
{
    Q_OBJECT
public:
    BeaconEngine(BeaconConfig *cfg, GpsClient *gps, TransportHub *tx,
                 QObject *parent = nullptr);

    bool    isRunning() const { return m_running; }
    double  distanceSinceLastM() const;   // 0 if never beaconed
    qint64  lastBeaconMsecSinceEpoch() const { return m_lastBeaconMs; }
    bool    haveEverBeaconed() const { return m_haveLast; }
    double  lastBeaconLat() const { return m_lastLat; }
    double  lastBeaconLon() const { return m_lastLon; }
    int     beaconCount() const { return m_beaconCount; }

public slots:
    void start();
    void stop();

    // Feed a manual position (from operator input). Behaves like a fresh
    // GPS TPV update — engine fires a beacon if running and distance
    // threshold satisfied. Also stores the position so distanceSinceLastM
    // remains meaningful when queried between updates.
    void setManualPosition(double lat, double lon);

    // (Re)start or stop the periodic beacon timer to match the current running
    // state and the configured interval. Call after the interval changes.
    void rearmIntervalTimer();

signals:
    void runningChanged(bool running);
    void beaconFired();     // just sent one — UI should refresh
    void distanceChanged(); // GPS moved; UI should refresh the "since" line

private slots:
    void onPosition(double lat, double lon, bool hasFix);
    void onIntervalTick();   // periodic (time-based) beacon

private:
    static double haversineM(double lat1, double lon1,
                             double lat2, double lon2);

    BeaconConfig  *m_cfg;
    GpsClient     *m_gps;
    TransportHub  *m_tx;

    QTimer *m_intervalTimer = nullptr;   // periodic beacon (fixed-station keepalive)
    QTimer *m_retryTimer    = nullptr;   // a first beacon that could not be sent is tried again
    bool    sendNow(double lat, double lon);   // one beacon, counted when it went out

public:
    // A fixed position, sent NOW whatever the distance from the last beacon
    // (Start, or switching to the saved fixed position while running).
    void beaconManualNow();
    // Least time between two beacons triggered by distance: a moving station
    // must not key the transmitter every few seconds.
    static constexpr int kMinMoveBeaconSec = 30;
private:

    bool    m_running = false;
    bool    m_haveLast = false;
    double  m_lastLat = 0.0;
    double  m_lastLon = 0.0;
    qint64  m_lastBeaconMs = 0;
    int     m_beaconCount = 0;
};
