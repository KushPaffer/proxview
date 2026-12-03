#include "backend.h"

#include <QClipboard>
#include <QFile>
#include <QJsonDocument>
#include <QGuiApplication>

Backend::Backend(const QString &configDirectory, QObject *parent)
    : QObject(parent), m_directory(configDirectory), m_poller(configDirectory) {
    connect(&m_poller, &Poller::finished, this, [this] {
        const Snapshot &s = m_poller.snapshot();
        if (s.node != m_data.value("node").toString())
            m_tempHistory.clear();
        m_data = toJson(s).toVariantMap();
        // The API keeps no temperatures, so the window remembers the last
        // ten minutes itself.
        if (s.cpuTemp >= 0) {
            m_tempHistory.append(s.cpuTemp);
            while (m_tempHistory.size() > 120)
                m_tempHistory.removeFirst();
        }
        emit updated();
        emit loadingChanged();
    });
    m_timer.setInterval(5000);
    connect(&m_timer, &QTimer::timeout, this, &Backend::refresh);
    m_timer.start();
    loadKey();
    refresh();
}

void Backend::refresh() {
    m_poller.fetch();
    emit loadingChanged();
}

void Backend::selectNode(const QString &name) {
    if (name == m_poller.selectedNode() || (name == m_poller.snapshot().homeNode && m_poller.selectedNode().isEmpty()))
        return;
    // The temperature history belongs to the node it was read from.
    m_tempHistory.clear();
    m_poller.selectNode(name);
    emit loadingChanged();
}

QString Backend::serverScript() const {
    return m_publicKey.isEmpty() ? QString() : Poller::serverSetupScript(m_publicKey);
}

void Backend::loadKey() {
    QFile pub(Config::keyPath(m_directory) + ".pub");
    const QString key = pub.open(QIODevice::ReadOnly) ? QString::fromUtf8(pub.readAll()).trimmed() : QString();
    if (key != m_publicKey) {
        m_publicKey = key;
        emit keyChanged();
    }
}

void Backend::probe(const QString &host, int port) {
    m_probing = true;
    m_probed.clear();
    m_probeError.clear();
    emit probeChanged();
    Poller::fetchFingerprint(host.trimmed(), port, this, [this](const QString &fp, const QString &error) {
        m_probing = false;
        m_probed = fp;
        m_probeError = error;
        emit probeChanged();
    });
}

QString Backend::save(const QString &host, int port, const QString &tokenId, const QString &secret,
                      const QString &fingerprint, bool sshEnabled) {
    Config c = m_poller.config();
    c.host = host.trimmed();
    c.port = port > 0 ? port : 8006;
    c.tokenId = tokenId.trimmed();
    if (!secret.trimmed().isEmpty())
        c.tokenSecret = secret.trimmed();
    c.fingerprint = fingerprint.trimmed().toUpper();
    c.sshEnabled = sshEnabled;
    if (c.host.isEmpty())
        return tr("Enter the server's address.");
    if (!c.tokenId.contains('!') || !c.tokenId.contains('@'))
        return tr("The token ID looks like root@pam!proxview.");
    if (c.tokenSecret.isEmpty())
        return tr("Enter the token's secret.");
    if (c.fingerprint.isEmpty())
        return tr("Fetch and confirm the certificate first.");
    QString error;
    if (!c.save(m_directory, &error))
        return error;
    m_poller.setConfig(c);
    m_tempHistory.clear();
    emit configChanged();
    refresh();
    return {};
}

QString Backend::setFahrenheit(bool on) {
    // Only this field changes in the file, so a connection saved meanwhile
    // (e.g. by proxview setup) isn't overwritten with the one cached here.
    // A file that exists but doesn't parse would load as an empty config;
    // saving that would wipe the token and fingerprint, so refuse instead.
    QFile file(m_directory + "/config.json");
    if (file.exists() && (!file.open(QIODevice::ReadOnly) || !QJsonDocument::fromJson(file.readAll()).isObject()))
        return tr("Could not read %1").arg(file.fileName());
    Config saved = Config::load(m_directory);
    saved.fahrenheit = on;
    QString error;
    if (!saved.save(m_directory, &error))
        return error;
    Config c = m_poller.config();
    c.fahrenheit = on;
    m_poller.setConfig(c);
    // Its own signal: configChanged would reset unsaved edits in the settings.
    emit fahrenheitChanged();
    return {};
}

QString Backend::prepareKey() {
    QString error;
    Poller::ensureKey(m_directory, &error);
    loadKey();
    return error;
}

void Backend::forgetHostKey() {
    QFile::remove(Config::knownHostsPath(m_directory));
    refresh();
}

void Backend::copy(const QString &text) {
    QGuiApplication::clipboard()->setText(text);
}
