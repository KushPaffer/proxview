#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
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

    QString node;        // the node shown: the one at the address, or the one picked
    QString homeNode;    // the node at the address the user entered
    double cpu = -1;     // 0…1 over all cores
    int cpus = 0;
    QString cpuModel;
    double load[3] = {-1, -1, -1};
    qint64 memUsed = 0, memTotal = 0, swapUsed = 0, swapTotal = 0, rootUsed = 0, rootTotal = 0;
    qint64 uptime = 0;
    QString pveVersion, kernel;
    QJsonArray guests, storages;
    int guestsTotal = 0;  // guests the node has; guests holds at most Parse::kMaxGuests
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
    QString hardware;     // the machine's maker and model, from DMI
    bool agentOutdated = false;  // the server runs a stats script from before DMI
    // Every UPS the server's NUT or apcupsd reports: name, source, model,
    // status flags, charge, runtime, load, voltages, and every raw variable.
    QJsonArray upses;
    bool upsOutdated = false;    // NUT or apcupsd runs, but the script predates UPS lines

    // The cluster around the node: empty name for a standalone node, which
    // still lists itself as the one node.
    QString clusterName;
    bool quorate = true;
    int nodesTotal = 0;   // members the server listed; nodes holds at most Parse::kMaxNodes
    QJsonArray nodes;     // name, local (at the address), shown, online, ip, cpuPercent, mem…, guests, cpuModel, hardware
};

namespace Parse {
// The most cluster members ProxView lists. Proxmox clusters stay far below
// it; a server that claims more only gets this many shown and polled.
constexpr int kMaxNodes = 64;
// Everything else the server lists is capped the same way, while reading:
// far above what a real node has, far below what could hurt.
constexpr int kMaxGuests = 2000;
constexpr int kMaxStorages = 256;
constexpr int kMaxRrdPoints = 1440;
constexpr int kMaxAgentLines = 20000;
constexpr int kMaxAgentLineBytes = 4096;
constexpr int kMaxSensors = 512;
constexpr int kMaxGpus = 16;
constexpr int kMaxUpses = 16;
constexpr int kMaxUpsVars = 2048;
constexpr int kMaxServices = 4000;
// GET /nodes/{node}/status
void nodeStatus(Snapshot &s, const QJsonObject &data);
// GET /cluster/resources: guests and storage of this node
void resources(Snapshot &s, const QJsonArray &data);
// GET /nodes/{node}/rrddata?timeframe=hour
void rrd(Snapshot &s, const QJsonArray &data);
// GET /cluster/status and /cluster/resources together: every node of the
// cluster, with what the API knows about each. details holds, per remote
// node name, what nodeDetails() made of its /nodes/{node}/status.
void cluster(Snapshot &s, const QJsonArray &status, const QJsonArray &resources, const QJsonObject &details);
QJsonObject nodeDetails(const QJsonObject &status);
// The machine's maker and model from DMI fields, without placeholders.
QString hardwareName(const QHash<QString, QString> &dmi);
// The output of proxview-stats on the server, tab-separated lines.
void agent(Snapshot &s, const QByteArray &output);
// One UPS from its NUT variables (upsc), or apcupsd's fields mapped to them.
QJsonObject ups(const QString &name, const QString &source, const QMap<QString, QString> &vars);
QMap<QString, QString> apcToNut(const QMap<QString, QString> &apc);
}

// ok, busy, critical, down, or setup, with the reasons behind it.
struct Health {
    QString level = "ok";
    QJsonArray reasons;  // {code, level, value?, name?}
};
Health evaluate(const Snapshot &s);

// The snapshot for the window, the CLI, and the bar, health included.
QJsonObject toJson(const Snapshot &s);
