//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : GPS position source. Connects to gpsd on localhost:2947,
//           enables JSON streaming, parses TPV messages for lat/lon/fix.
//           Handles disconnect/reconnect transparently so a gpsd bounce
//           doesn't stop the beacon service — position just goes stale
//           and BeaconEngine sees hasFix=false until we're back.
//

#pragma once

#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <QString>

class GpsClient : public QObject
{
    Q_OBJECT
public:
    explicit GpsClient(QObject *parent = nullptr);

    // Read-only accessors — main window uses these for the status display.
    bool    hasFix() const { return m_hasFix; }
    double  lat() const { return m_lat; }
    double  lon() const { return m_lon; }
    qint64  lastFixMsecSinceEpoch() const { return m_lastFixMs; }
    QString status() const { return m_status; }

signals:
    void positionUpdate(double lat, double lon, bool hasFix);
    void statusChanged(const QString &msg);

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onSocketError();
    void retryConnect();

private:
    void setStatus(const QString &s);
    void parseLine(const QByteArray &line);

    QTcpSocket *m_sock;
    QTimer     *m_retryTimer;
    QTimer     *m_staleTimer = nullptr;   // a fix nobody refreshes is not a fix

    bool    m_hasFix = false;
    double  m_lat = 0.0;
    double  m_lon = 0.0;
    qint64  m_lastFixMs = 0;
    QString m_status = "not connected";
    QByteArray m_buf;   // partial line accumulator
};
