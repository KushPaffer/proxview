#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

// Everything ProxView knows about the server at one moment: the Proxmox API
// part (always) and the stats script's part (when the SSH key is set up).
// Parsing and judging live here, apart from the network, so tests can feed
// recorded answers straight in.
struct Snapshot {
    bool configured = false;
    bool online = false;
    QString errorCode;   // setup, unreachable, auth, permission, certificate
    QString error;       // the detail, for the window
    qint64 fetchedAt = 0;

    QString node;
    double cpu = -1;     // 0…1 over all cores
    int cpus = 0;
    QString cpuModel;
    double load[3] = {-1, -1, -1};
    qint64 memUsed = 0, memTotal = 0, swapUsed = 0, swapTotal = 0, rootUsed = 0, rootTotal = 0;
    qint64 uptime = 0;
    QString pveVersion, kernel;
    QJsonArray guests, storages;
    QJsonObject history;  // cpu, memory (percent), netIn, netOut (bytes/s), one point a minute
    double netIn = -1, netOut = -1, iowait = -1;

    bool agentConfigured = false;
    bool agentOk = false;
    QString agentError;
    QString hostname;
    QJsonArray temps, fans, gpus, services;
    QJsonArray sensorGroups;  // temps per device: kind, number, average, max, sensors
    double cpuTemp = -1;
    QString cpuTempSensor;
};

namespace Parse {
// GET /nodes/{node}/status
void nodeStatus(Snapshot &s, const QJsonObject &data);
// GET /cluster/resources: guests and storage of this node
void resources(Snapshot &s, const QJsonArray &data);
// GET /nodes/{node}/rrddata?timeframe=hour
void rrd(Snapshot &s, const QJsonArray &data);
// The output of proxview-stats on the server, tab-separated lines.
void agent(Snapshot &s, const QByteArray &output);
}

// ok, busy, critical, down, or setup, with the reasons behind it.
struct Health {
    QString level = "ok";
    QJsonArray reasons;  // {code, level, value?, name?}
};
Health evaluate(const Snapshot &s);

// The snapshot for the window, the CLI, and the bar, health included.
QJsonObject toJson(const Snapshot &s);
