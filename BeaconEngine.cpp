//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : BeaconEngine — implementation.
//

#include "BeaconEngine.h"
#include <QDateTime>
#include <cmath>

BeaconEngine::BeaconEngine(BeaconConfig *cfg, GpsClient *gps, TransportHub *tx,
                           QObject *parent)
    : QObject(parent)
    , m_cfg(cfg)
    , m_gps(gps)
    , m_tx(tx)
{
    connect(m_gps, &GpsClient::positionUpdate,
            this, &BeaconEngine::onPosition);

    // Periodic (time-based) beacon — the heartbeat that keeps a stationary
    // station on the map. Distance triggers still fire independently.
    m_intervalTimer = new QTimer(this);
    connect(m_intervalTimer, &QTimer::timeout, this, &BeaconEngine::onIntervalTick);

    // A FIRST beacon that could not go out (modem and APRS-IS both down at
    // Start) is tried again every 15 s until one goes - it used to wait for
    // the interval timer, or for ever with the interval off.
    m_retryTimer = new QTimer(this);
    m_retryTimer->setInterval(15000);
    connect(m_retryTimer, &QTimer::timeout, this, [this]() {
        if (!m_running || m_haveLast) { m_retryTimer->stop(); return; }
        if (m_cfg->positionMode() == BeaconConfig::PosMode::Manual) beaconManualNow();
        else if (m_gps->hasFix()) { if (sendNow(m_gps->lat(), m_gps->lon())) m_retryTimer->stop(); }
    });
}

bool BeaconEngine::sendNow(double lat, double lon)
{
    if (!m_tx->sendPositionBeacon(lat, lon, m_cfg->ssid(), m_cfg->digiPath(),
                                  m_cfg->symbolTable(), m_cfg->symbolCode(), m_cfg->comment()))
        return false;
    m_lastLat = lat; m_lastLon = lon;
    m_haveLast = true;
    m_lastBeaconMs = QDateTime::currentMSecsSinceEpoch();
    ++m_beaconCount;
    emit beaconFired();
    return true;
}

void BeaconEngine::beaconManualNow()
{
    emit distanceChanged();
    if (!m_running || !m_cfg->haveManualPos()) return;
    if (sendNow(m_cfg->manualLat(), m_cfg->manualLon())) {
        if (m_retryTimer) m_retryTimer->stop();
    } else if (m_retryTimer && !m_retryTimer->isActive()) {
        m_retryTimer->start();
    }
}

void BeaconEngine::start()
{
    if (m_running) return;
    m_running = true;
    emit runningChanged(true);

    // Fire an INITIAL beacon if we have a position — either a live GPS
    // fix (Auto mode) or an operator-set fixed point (Manual mode). This
    // establishes the reference point for distance-triggered logic and
    // announces our position to the net immediately.
    if (m_cfg->positionMode() == BeaconConfig::PosMode::Manual) {
        // Start ALWAYS announces a fixed station. (It went through the
        // distance test against the last beacon - 0 m after Stop - and
        // nothing was sent.)
        m_haveLast = false;
        beaconManualNow();
    } else if (m_gps->hasFix()) {
        if (m_tx->sendPositionBeacon(m_gps->lat(), m_gps->lon(),
                                     m_cfg->ssid(), m_cfg->digiPath(),
                                     m_cfg->symbolTable(), m_cfg->symbolCode(),
                                     m_cfg->comment())) {
            m_lastLat = m_gps->lat();
            m_lastLon = m_gps->lon();
            m_haveLast = true;
            m_lastBeaconMs = QDateTime::currentMSecsSinceEpoch();
            ++m_beaconCount;
            emit beaconFired();
        }
    }

    // Start the periodic heartbeat so a stationary station keeps beaconing.
    rearmIntervalTimer();
}

void BeaconEngine::stop()
{
    if (!m_running) return;
    m_running = false;
    if (m_intervalTimer) m_intervalTimer->stop();
    if (m_retryTimer) m_retryTimer->stop();
    emit runningChanged(false);
    // No final "leaving the air" beacon — APRS convention doesn't require it.
    // Deliberately keep m_lastLat/m_lastLon so the "since" display remains
    // meaningful if the operator restarts.
}

double BeaconEngine::distanceSinceLastM() const
{
    if (!m_haveLast || !m_gps->hasFix()) return 0.0;
    return haversineM(m_lastLat, m_lastLon, m_gps->lat(), m_gps->lon());
}

void BeaconEngine::onPosition(double lat, double lon, bool hasFix)
{
    // Ignore gpsd updates when operator is in Manual mode — manual
    // position wins entirely, no rain of stale GPS coords in the
    // background triggering surprise beacons.
    if (m_cfg->positionMode() == BeaconConfig::PosMode::Manual) return;

    // Even when stopped, we emit distanceChanged so the UI can show
    // "you would beacon now if running" style feedback.
    emit distanceChanged();
    if (!m_running) return;
    if (!hasFix)   return;   // lost fix — no beacon (Q4 answer)

    if (!m_haveLast) {
        // Running but never beaconed (e.g. GPS came up after start).
        // Fire the initial beacon now.
        if (m_tx->sendPositionBeacon(lat, lon,
                                     m_cfg->ssid(), m_cfg->digiPath(),
                                     m_cfg->symbolTable(), m_cfg->symbolCode(),
                                     m_cfg->comment())) {
            m_lastLat = lat; m_lastLon = lon;
            m_haveLast = true;
            m_lastBeaconMs = QDateTime::currentMSecsSinceEpoch();
            ++m_beaconCount;
            emit beaconFired();
        }
        return;
    }

    double d = haversineM(m_lastLat, m_lastLon, lat, lon);
    if (d < m_cfg->minDistanceM()) return;
    // ...and never more often than every 30 s: at road speed the distance is
    // crossed every 2 to 4 seconds, which kept the transmitter keyed.
    if (QDateTime::currentMSecsSinceEpoch() - m_lastBeaconMs < qint64(kMinMoveBeaconSec) * 1000) return;

    // Distance threshold crossed → fire
    if (m_tx->sendPositionBeacon(lat, lon,
                                 m_cfg->ssid(), m_cfg->digiPath(),
                                 m_cfg->symbolTable(), m_cfg->symbolCode(),
                                 m_cfg->comment())) {
        m_lastLat = lat; m_lastLon = lon;
        m_lastBeaconMs = QDateTime::currentMSecsSinceEpoch();
        ++m_beaconCount;
        emit beaconFired();
    }
}

void BeaconEngine::setManualPosition(double lat, double lon)
{
    // Manual position — treat as a fresh fix regardless of GpsClient
    // state. If running: fire a beacon (initial or when distance from
    // last-beaconed >= threshold). If stopped: just store the position
    // so the UI can preview "distance since last beacon = X m".
    emit distanceChanged();
    if (!m_running) return;

    if (!m_haveLast) {
        if (m_tx->sendPositionBeacon(lat, lon,
                                     m_cfg->ssid(), m_cfg->digiPath(),
                                     m_cfg->symbolTable(), m_cfg->symbolCode(),
                                     m_cfg->comment())) {
            m_lastLat = lat; m_lastLon = lon;
            m_haveLast = true;
            m_lastBeaconMs = QDateTime::currentMSecsSinceEpoch();
            ++m_beaconCount;
            emit beaconFired();
        }
        return;
    }
    double d = haversineM(m_lastLat, m_lastLon, lat, lon);
    if (d < m_cfg->minDistanceM()) return;
    if (m_tx->sendPositionBeacon(lat, lon,
                                 m_cfg->ssid(), m_cfg->digiPath(),
                                 m_cfg->symbolTable(), m_cfg->symbolCode(),
                                 m_cfg->comment())) {
        m_lastLat = lat; m_lastLon = lon;
        m_lastBeaconMs = QDateTime::currentMSecsSinceEpoch();
        ++m_beaconCount;
        emit beaconFired();
    }
}

void BeaconEngine::rearmIntervalTimer()
{
    if (!m_intervalTimer) return;
    const int mins = m_cfg->beaconIntervalMin();
    if (m_running && mins > 0)
        m_intervalTimer->start(mins * 60 * 1000);
    else
        m_intervalTimer->stop();
}

void BeaconEngine::onIntervalTick()
{
    // Time-based beacon: re-announce our current position regardless of
    // movement, so a stationary station doesn't age off the map. Uses the
    // manual fixed position if set, otherwise the live GPS fix.
    if (!m_running) return;

    double lat, lon;
    if (m_cfg->positionMode() == BeaconConfig::PosMode::Manual) {
        if (!m_cfg->haveManualPos()) return;
        lat = m_cfg->manualLat();
        lon = m_cfg->manualLon();
    } else {
        if (!m_gps->hasFix()) return;   // no fix right now — skip this heartbeat
        lat = m_gps->lat();
        lon = m_gps->lon();
    }

    if (m_tx->sendPositionBeacon(lat, lon,
                                 m_cfg->ssid(), m_cfg->digiPath(),
                                 m_cfg->symbolTable(), m_cfg->symbolCode(),
                                 m_cfg->comment())) {
        m_lastLat = lat; m_lastLon = lon;
        m_haveLast = true;
        m_lastBeaconMs = QDateTime::currentMSecsSinceEpoch();
        ++m_beaconCount;
        emit beaconFired();
    }
}

double BeaconEngine::haversineM(double lat1, double lon1,
                                double lat2, double lon2)
{
    // Haversine — earth radius 6371 km, output in metres.
    const double R = 6371000.0;
    const double deg2rad = M_PI / 180.0;
    double dLat = (lat2 - lat1) * deg2rad;
    double dLon = (lon2 - lon1) * deg2rad;
    double a = std::sin(dLat / 2) * std::sin(dLat / 2)
             + std::cos(lat1 * deg2rad) * std::cos(lat2 * deg2rad)
             * std::sin(dLon / 2) * std::sin(dLon / 2);
    double c = 2 * std::atan2(std::sqrt(a), std::sqrt(1 - a));
    return R * c;
}
