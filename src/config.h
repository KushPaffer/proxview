#pragma once

#include <QString>

// Where the Proxmox server is and how ProxView may read it. Lives in
// ~/.config/proxview/config.json, readable only by the user, because it holds
// the API token's secret. The SSH key sits beside it.
struct Config {
    QString host;
    int port = 8006;
    QString tokenId;      // user@realm!name, e.g. root@pam!proxview
    QString tokenSecret;
    QString fingerprint;  // SHA-256 of the server certificate, AB:CD:…
    bool sshEnabled = false;
    QString sshUser = "proxview";
    int sshPort = 22;
    bool fahrenheit = false;  // display only; the server and the JSON stay in °C

    static double toFahrenheit(double celsius) { return celsius * 9 / 5 + 32; }

    bool isComplete() const {
        return !host.isEmpty() && !tokenId.isEmpty() && !tokenSecret.isEmpty() && !fingerprint.isEmpty();
    }

    // PROXVIEW_CONFIG_DIR overrides the directory, for tests.
    static QString defaultDirectory();
    static Config load(const QString &directory);
    bool save(const QString &directory, QString *error) const;

    static QString keyPath(const QString &directory) { return directory + "/id_ed25519"; }
    static QString knownHostsPath(const QString &directory) { return directory + "/known_hosts"; }
};
