#include "config.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

QString Config::defaultDirectory() {
    const QString overridden = qEnvironmentVariable("PROXVIEW_CONFIG_DIR");
    if (!overridden.isEmpty())
        return overridden;
    const QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    return (base.isEmpty() ? QDir::homePath() + "/.config" : base) + "/proxview";
}

Config Config::load(const QString &directory) {
    Config config;
    QFile file(directory + "/config.json");
    if (!file.open(QIODevice::ReadOnly))
        return config;
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    config.host = o.value("host").toString().trimmed();
    config.port = o.value("port").toInt(8006);
    config.tokenId = o.value("tokenId").toString().trimmed();
    config.tokenSecret = o.value("tokenSecret").toString().trimmed();
    config.fingerprint = o.value("fingerprint").toString().trimmed().toUpper();
    config.sshEnabled = o.value("sshEnabled").toBool(false);
    config.sshUser = o.value("sshUser").toString("proxview");
    config.sshPort = o.value("sshPort").toInt(22);
    config.fahrenheit = o.value("fahrenheit").toBool(false);
    return config;
}

bool Config::save(const QString &directory, QString *error) const {
    // The directory is private first, so the secret is never readable by
    // others, not even for the moment between writing and renaming.
    if (!QDir().mkpath(directory)
        || !QFile::setPermissions(directory, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) {
        if (error)
            *error = QObject::tr("Could not create %1").arg(directory);
        return false;
    }
    const QJsonObject o{
        {"host", host}, {"port", port}, {"tokenId", tokenId}, {"tokenSecret", tokenSecret},
        {"fingerprint", fingerprint}, {"sshEnabled", sshEnabled}, {"sshUser", sshUser}, {"sshPort", sshPort},
        {"fahrenheit", fahrenheit},
    };
    QSaveFile file(directory + "/config.json");
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(o).toJson()) < 0 || !file.commit()) {
        if (error)
            *error = QObject::tr("Could not write %1").arg(file.fileName());
        return false;
    }
    QFile::setPermissions(directory + "/config.json", QFile::ReadOwner | QFile::WriteOwner);
    return true;
}
