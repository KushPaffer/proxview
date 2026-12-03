#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "poller.h"

// The window's state: the latest snapshot, a short temperature history,
// and the setup steps (certificate, token, SSH key).
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap data READ data NOTIFY updated)
    Q_PROPERTY(QVariantList tempHistory READ tempHistory NOTIFY updated)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool configured READ configured NOTIFY configChanged)
    Q_PROPERTY(QString host READ host NOTIFY configChanged)
    Q_PROPERTY(int port READ port NOTIFY configChanged)
    Q_PROPERTY(QString tokenId READ tokenId NOTIFY configChanged)
    Q_PROPERTY(bool hasSecret READ hasSecret NOTIFY configChanged)
    Q_PROPERTY(QString fingerprint READ fingerprint NOTIFY configChanged)
    Q_PROPERTY(bool sshEnabled READ sshEnabled NOTIFY configChanged)
    Q_PROPERTY(bool fahrenheit READ fahrenheit NOTIFY fahrenheitChanged)
    Q_PROPERTY(QString publicKey READ publicKey NOTIFY keyChanged)
    Q_PROPERTY(QString serverScript READ serverScript NOTIFY keyChanged)
    Q_PROPERTY(QString probedFingerprint READ probedFingerprint NOTIFY probeChanged)
    Q_PROPERTY(QString probeError READ probeError NOTIFY probeChanged)
    Q_PROPERTY(bool probing READ probing NOTIFY probeChanged)

public:
    explicit Backend(const QString &configDirectory, QObject *parent = nullptr);

    QVariantMap data() const { return m_data; }
    QVariantList tempHistory() const { return m_tempHistory; }
    bool loading() const { return m_poller.busy(); }
    bool configured() const { return m_poller.config().isComplete(); }
    QString host() const { return m_poller.config().host; }
    int port() const { return m_poller.config().port; }
    QString tokenId() const { return m_poller.config().tokenId; }
    bool hasSecret() const { return !m_poller.config().tokenSecret.isEmpty(); }
    QString fingerprint() const { return m_poller.config().fingerprint; }
    bool sshEnabled() const { return m_poller.config().sshEnabled; }
    bool fahrenheit() const { return m_poller.config().fahrenheit; }
    QString publicKey() const { return m_publicKey; }
    QString serverScript() const;
    QString probedFingerprint() const { return m_probed; }
    QString probeError() const { return m_probeError; }
    bool probing() const { return m_probing; }

    Q_INVOKABLE void refresh();
    // Shows another node of the cluster; its own name or "" goes back to
    // the node at the address.
    Q_INVOKABLE void selectNode(const QString &name);
    // Fetches the certificate fingerprint for the user to confirm.
    Q_INVOKABLE void probe(const QString &host, int port);
    // Saves the connection; an empty secret keeps the stored one. Returns an
    // error message, or an empty string.
    Q_INVOKABLE QString save(const QString &host, int port, const QString &tokenId, const QString &secret,
                             const QString &fingerprint, bool sshEnabled);
    // Switches the temperature display; applies at once and touches nothing
    // else (not the saved connection, not unsaved edits in the settings), so
    // it needs no certificate check. Returns an error or "".
    Q_INVOKABLE QString setFahrenheit(bool on);
    // Creates the SSH key if needed, so the setup block can be shown.
    Q_INVOKABLE QString prepareKey();
    // Forgets the server's SSH host key, e.g. after reinstalling Proxmox.
    Q_INVOKABLE void forgetHostKey();
    Q_INVOKABLE void copy(const QString &text);

signals:
    void updated();
    void loadingChanged();
    void configChanged();
    void fahrenheitChanged();
    void keyChanged();
    void probeChanged();

private:
    void loadKey();

    QString m_directory;
    Poller m_poller;
    QTimer m_timer;
    QVariantMap m_data;
    QVariantList m_tempHistory;
    QString m_publicKey;
    QString m_probed, m_probeError;
    bool m_probing = false;
};
