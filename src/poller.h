#pragma once

#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <functional>

#include "config.h"
#include "snapshot.h"

class QNetworkReply;

// Fetches one Snapshot: the Proxmox API over HTTPS with the read-only token,
// and the stats script over SSH with ProxView's own key, both in parallel.
class Poller : public QObject {
    Q_OBJECT

public:
    explicit Poller(const QString &configDirectory, QObject *parent = nullptr);

    void setConfig(const Config &config);
    const Config &config() const { return m_config; }
    QString configDirectory() const { return m_directory; }

    // Starts a fetch unless one is running; finished() follows either way.
    void fetch();
    bool busy() const { return m_pending > 0; }
    const Snapshot &snapshot() const { return m_snapshot; }

    // The server's certificate fingerprint (SHA-256, AB:CD:…), fetched
    // without trusting it, so the user can compare it with the web UI.
    static void fetchFingerprint(const QString &host, int port, QObject *context,
                                 std::function<void(QString fingerprint, QString error)> done);
    static QString formatFingerprint(const QByteArray &digest);

    // Creates ProxView's SSH key when there is none; returns the public key.
    static QString ensureKey(const QString &configDirectory, QString *error);
    // The block to paste into the Proxmox shell as root.
    static QString serverSetupScript(const QString &publicKey);
    // The read-only script itself, as installed on the server.
    static QString statsScript();

signals:
    void finished();

private:
    // optional: a failed answer hands null to handle instead of failing the
    // whole snapshot (another node of the cluster may be down).
    void request(const QString &path, std::function<void(const QJsonValue &)> handle, bool optional = false);
    void requestNodeData();
    void startAgent();
    void done();
    void fail(const QString &code, const QString &message);

    QString m_directory;
    Config m_config;
    QNetworkAccessManager m_network;
    QString m_node;
    Snapshot m_building, m_snapshot;
    int m_pending = 0;
    QJsonArray m_rrd;
    QJsonObject m_nodeDetails;   // per remote node: CPU model, PVE version
    QStringList m_remoteNodes;   // the other online nodes, from the last poll
    qint64 m_rrdAt = 0;
    QPointer<QProcess> m_ssh;
};
