#include "poller.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

Poller::Poller(const QString &configDirectory, QObject *parent)
    : QObject(parent), m_directory(configDirectory) {
    m_config = Config::load(m_directory);
}

void Poller::setConfig(const Config &config) {
    const bool sameServer = config.host == m_config.host && config.port == m_config.port;
    m_config = config;
    if (!sameServer) {
        m_node.clear();
        m_rrd = QJsonArray();
        m_rrdAt = 0;
        m_nodeDetails = QJsonObject();
        m_remoteNodes.clear();
    }
}

QString Poller::formatFingerprint(const QByteArray &digest) {
    QStringList parts;
    for (const char byte : digest)
        parts << QString("%1").arg(quint8(byte), 2, 16, QChar('0')).toUpper();
    return parts.join(':');
}

void Poller::fetch() {
    if (m_pending > 0)
        return;
    m_building = Snapshot();
    m_building.configured = m_config.isComplete();
    m_building.agentConfigured = m_config.sshEnabled && QFile::exists(Config::keyPath(m_directory));
    if (!m_building.configured) {
        m_building.errorCode = "setup";
        m_pending = 1;
        QTimer::singleShot(0, this, &Poller::done);
        return;
    }

    // One count for the API chain, one for SSH; each part calls done() once.
    m_pending = 1 + (m_building.agentConfigured ? 1 : 0);
    if (m_building.agentConfigured)
        startAgent();
    if (m_node.isEmpty()) {
        // In a cluster every node answers for all of them; the one marked
        // local is the node at the address the user entered, the one to show.
        request("/cluster/status", [this](const QJsonValue &data) {
            for (const auto &entry : data.toArray()) {
                const QJsonObject o = entry.toObject();
                if (o.value("type").toString() == "node" && o.value("local").toInt() == 1)
                    m_node = o.value("name").toString();
            }
            if (!m_node.isEmpty()) {
                requestNodeData();
                return;
            }
            request("/nodes", [this](const QJsonValue &nodes) {
                const QJsonArray list = nodes.toArray();
                if (!list.isEmpty())
                    m_node = list.first().toObject().value("node").toString();
                if (m_node.isEmpty())
                    fail("permission", tr("The token can't see any node. Give it the PVEAuditor role on /."));
                else
                    requestNodeData();
            });
        });
    } else {
        requestNodeData();
    }
}

void Poller::requestNodeData() {
    m_building.node = m_node;
    const bool needRrd = QDateTime::currentSecsSinceEpoch() - m_rrdAt > 55;
    // The other nodes' CPU model and version hardly change: once a minute.
    const QStringList remotes = needRrd ? m_remoteNodes : QStringList();
    // The API chain counts as one; its parts share a counter of their own.
    auto parts = std::make_shared<int>(3 + (needRrd ? 1 : 0) + int(remotes.size()));
    auto cluster = std::make_shared<QJsonArray>();
    auto resources = std::make_shared<QJsonArray>();
    auto partDone = [this, parts, cluster, resources] {
        // After a failure, fail() has already ended the API chain.
        if (--*parts == 0 && m_building.errorCode.isEmpty()) {
            Parse::rrd(m_building, m_rrd);
            Parse::cluster(m_building, *cluster, *resources, m_nodeDetails);
            m_remoteNodes.clear();
            for (const auto &n : m_building.nodes)
                if (!n.toObject().value("local").toBool() && n.toObject().value("online").toBool())
                    m_remoteNodes << n.toObject().value("name").toString();
            m_building.online = m_building.errorCode.isEmpty();
            done();
        }
    };
    const QString node = "/nodes/" + QUrl::toPercentEncoding(m_node);
    request(node + "/status", [this, partDone](const QJsonValue &data) {
        Parse::nodeStatus(m_building, data.toObject());
        partDone();
    });
    request("/cluster/resources", [this, partDone, resources](const QJsonValue &data) {
        *resources = data.toArray();
        Parse::resources(m_building, *resources);
        partDone();
    });
    request("/cluster/status", [partDone, cluster](const QJsonValue &data) {
        *cluster = data.toArray();
        partDone();
    }, true);
    if (needRrd)
        request(node + "/rrddata?timeframe=hour&cf=AVERAGE", [this, partDone](const QJsonValue &data) {
            m_rrd = data.toArray();
            m_rrdAt = QDateTime::currentSecsSinceEpoch();
            partDone();
        });
    for (const QString &name : remotes)
        request("/nodes/" + QUrl::toPercentEncoding(name) + "/status", [this, partDone, name](const QJsonValue &data) {
            if (data.isObject())
                m_nodeDetails.insert(name, Parse::nodeDetails(data.toObject()));
            partDone();
        }, true);
}

void Poller::request(const QString &path, std::function<void(const QJsonValue &)> handle, bool optional) {
    QUrl url;
    url.setScheme("https");
    url.setHost(m_config.host);
    url.setPort(m_config.port);
    const QString full = "/api2/json" + path;
    url.setPath(full.section('?', 0, 0));
    if (full.contains('?'))
        url.setQuery(full.section('?', 1));

    QNetworkRequest req(url);
    req.setRawHeader("Authorization",
                     ("PVEAPIToken=" + m_config.tokenId + "=" + m_config.tokenSecret).toUtf8());
    req.setTransferTimeout(6000);
    // Proxmox signs its own certificate, so no CA vouches for it. Instead of
    // trusting any certificate, ProxView trusts exactly the one the user
    // confirmed: verification is off and the fingerprint is checked once the
    // handshake is done, before the token is ever sent.
    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
    req.setSslConfiguration(ssl);

    QNetworkReply *reply = m_network.get(req);
    const QString pinned = m_config.fingerprint;
    auto matches = [pinned](QNetworkReply *r) {
        const QSslCertificate cert = r->sslConfiguration().peerCertificate();
        return !cert.isNull() && formatFingerprint(cert.digest(QCryptographicHash::Sha256)) == pinned;
    };
    // Checked once the handshake is done, before the request goes out. A
    // reply that reuses an already checked connection may carry no
    // certificate of its own; one that carries a certificate must match.
    auto verified = std::make_shared<bool>(false);
    auto mismatch = std::make_shared<bool>(false);
    connect(reply, &QNetworkReply::encrypted, reply, [reply, matches, verified, mismatch] {
        if (matches(reply)) {
            *verified = true;
        } else {
            *mismatch = true;
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, handle, matches, verified, mismatch, optional] {
        reply->deleteLater();
        if (!m_building.errorCode.isEmpty())  // an earlier part already failed
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool carriesCertificate = !reply->sslConfiguration().peerCertificate().isNull();
        if (*mismatch || (carriesCertificate && !*verified && !matches(reply))) {
            fail("certificate", tr("The server's certificate changed. If you renewed it, confirm the new one in the settings."));
            return;
        }
        if (optional && (status >= 400 || reply->error() != QNetworkReply::NoError)) {
            handle(QJsonValue());
            return;
        }
        if (status == 401) {
            fail("auth", tr("Proxmox rejected the API token. Check the token ID and secret."));
            return;
        }
        if (status == 403) {
            fail("permission", tr("The token may not read this. Give it the PVEAuditor role on /."));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            fail("unreachable", reply->errorString());
            return;
        }
        handle(QJsonDocument::fromJson(reply->readAll()).object().value("data"));
    });
}

void Poller::fail(const QString &code, const QString &message) {
    if (m_building.errorCode.isEmpty()) {
        m_building.errorCode = code;
        m_building.error = message;
        m_building.online = false;
        done();  // the API chain ends here; later replies are ignored
    }
}

void Poller::startAgent() {
    auto *ssh = new QProcess(this);
    m_ssh = ssh;
    QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty())
        runtime = QDir::tempPath();
    // The user's own ssh config stays out of it (-F /dev/null), the host key
    // is pinned in ProxView's own known_hosts on first contact, and one
    // shared connection carries the polls, so the server's auth log doesn't
    // fill with a login every few seconds.
    ssh->setProgram("ssh");
    ssh->setArguments({
        "-F", "/dev/null", "-T",
        "-i", Config::keyPath(m_directory),
        "-p", QString::number(m_config.sshPort),
        "-o", "BatchMode=yes",
        "-o", "IdentitiesOnly=yes",
        "-o", "IdentityAgent=none",
        "-o", "UserKnownHostsFile=" + Config::knownHostsPath(m_directory),
        "-o", "GlobalKnownHostsFile=/dev/null",
        "-o", "StrictHostKeyChecking=accept-new",
        "-o", "ConnectTimeout=5",
        "-o", "ServerAliveInterval=15",
        "-o", "ControlMaster=auto",
        "-o", "ControlPath=" + runtime + "/proxview-ssh-%C",
        "-o", "ControlPersist=90",
        "-o", "LogLevel=ERROR",
        m_config.sshUser + "@" + m_config.host,
    });
    auto *timeout = new QTimer(ssh);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, ssh, &QProcess::kill);
    connect(ssh, &QProcess::errorOccurred, this, [this, ssh](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        m_building.agentError = tr("ssh is not installed");
        ssh->deleteLater();
        done();
    });
    connect(ssh, &QProcess::finished, this, [this, ssh](int code, QProcess::ExitStatus status) {
        ssh->deleteLater();
        const QString err = QString::fromUtf8(ssh->readAllStandardError()).trimmed();
        if (status != QProcess::NormalExit) {
            m_building.agentError = tr("The SSH connection timed out");
        } else if (code != 0) {
            if (err.contains("Permission denied"))
                m_building.agentError = tr("The server doesn't accept ProxView's key yet. Run the setup block on the Proxmox shell.");
            else if (err.contains("REMOTE HOST IDENTIFICATION HAS CHANGED") || err.contains("Host key verification failed"))
                m_building.agentError = tr("The server's SSH host key changed. If you reinstalled it, forget the old host key in the settings.");
            else
                m_building.agentError = err.isEmpty() ? tr("ssh exited with code %1").arg(code) : err.section('\n', -1);
        } else {
            Parse::agent(m_building, ssh->readAllStandardOutput());
        }
        done();
    });
    ssh->start();
    ssh->closeWriteChannel();
    timeout->start(10000);
}

void Poller::done() {
    if (m_pending <= 0 || --m_pending > 0)
        return;
    m_building.fetchedAt = QDateTime::currentMSecsSinceEpoch();
    if (!m_building.agentConfigured)
        m_building.agentError.clear();
    m_snapshot = m_building;
    emit finished();
}

void Poller::fetchFingerprint(const QString &host, int port, QObject *context,
                              std::function<void(QString, QString)> done) {
    auto *socket = new QSslSocket(context);
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    auto finished = std::make_shared<bool>(false);
    auto finish = [socket, done, finished](const QString &fp, const QString &error) {
        if (*finished)
            return;
        *finished = true;
        socket->abort();
        socket->deleteLater();
        done(fp, error);
    };
    QObject::connect(socket, &QSslSocket::encrypted, socket, [socket, finish] {
        finish(formatFingerprint(socket->peerCertificate().digest(QCryptographicHash::Sha256)), {});
    });
    QObject::connect(socket, &QAbstractSocket::errorOccurred, socket, [socket, finish](QAbstractSocket::SocketError) {
        finish({}, socket->errorString());
    });
    QTimer::singleShot(6000, socket, [finish] { finish({}, QObject::tr("No answer within 6 seconds")); });
    socket->connectToHostEncrypted(host, quint16(port));
}

QString Poller::ensureKey(const QString &directory, QString *error) {
    const QString key = Config::keyPath(directory);
    if (!QFile::exists(key)) {
        QDir().mkpath(directory);
        QFile::setPermissions(directory, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const int code = QProcess::execute("ssh-keygen", {"-q", "-t", "ed25519", "-N", "",
                                                          "-C", "proxview@" + QSysInfo::machineHostName(), "-f", key});
        if (code != 0) {
            if (error)
                *error = tr("ssh-keygen failed (is openssh installed?)");
            return {};
        }
    }
    QFile pub(key + ".pub");
    if (!pub.open(QIODevice::ReadOnly)) {
        if (error)
            *error = tr("Could not read %1").arg(pub.fileName());
        return {};
    }
    return QString::fromUtf8(pub.readAll()).trimmed();
}

QString Poller::statsScript() {
    return QStringLiteral(R"SH(#!/bin/sh
# ProxView: prints this server's sensors, graphics load, UPS, and services
# as tab-separated lines. Read-only; the proxview SSH key can run nothing else.
export LC_ALL=C
printf 'host\t%s\n' "$(hostname)"
for f in sys_vendor product_name board_vendor board_name; do
  [ -r "/sys/class/dmi/id/$f" ] && printf 'dmi\t%s\t%s\n' "$f" "$(cat "/sys/class/dmi/id/$f" 2>/dev/null)"
done
for h in /sys/class/hwmon/hwmon*; do
  [ -d "$h" ] || continue
  chip=$(cat "$h/name" 2>/dev/null)
  for t in "$h"/temp*_input; do
    [ -r "$t" ] || continue
    v=$(cat "$t" 2>/dev/null) || continue
    l=$(cat "${t%_input}_label" 2>/dev/null) || l=$(basename "${t%_input}")
    printf 'temp\t%s\t%s\t%s\n' "$chip" "$l" "$v"
  done
  for f in "$h"/fan*_input; do
    [ -r "$f" ] || continue
    v=$(cat "$f" 2>/dev/null) || continue
    l=$(cat "${f%_input}_label" 2>/dev/null) || l=$(basename "${f%_input}")
    printf 'fan\t%s\t%s\t%s\n' "$chip" "$l" "$v"
  done
done
for c in /sys/class/drm/card[0-9]*; do
  case "${c##*/}" in *-*) continue ;; esac
  n=${c##*/}
  d="$c/device"
  [ -e "$d" ] || continue
  slot=$(basename "$(readlink -f "$d")")
  case "$slot" in *:*:*.*) ;; *) continue ;; esac
  printf 'gpu\t%s\tslot\t%s\n' "$n" "$slot"
  printf 'gpu\t%s\tdriver\t%s\n' "$n" "$(basename "$(readlink -f "$d/driver")" 2>/dev/null)"
  name=$(lspci -s "$slot" 2>/dev/null | sed 's/^[^ ]* [^:]*: //')
  [ -n "$name" ] && printf 'gpu\t%s\tname\t%s\n' "$n" "$name"
  [ -r "$d/gpu_busy_percent" ] && printf 'gpu\t%s\tbusy\t%s\n' "$n" "$(cat "$d/gpu_busy_percent" 2>/dev/null)"
  [ -r "$d/mem_info_vram_used" ] && printf 'gpu\t%s\tvram_used\t%s\n' "$n" "$(cat "$d/mem_info_vram_used" 2>/dev/null)"
  [ -r "$d/mem_info_vram_total" ] && printf 'gpu\t%s\tvram_total\t%s\n' "$n" "$(cat "$d/mem_info_vram_total" 2>/dev/null)"
  for p in "$c/gt_act_freq_mhz" "$c/gt/gt0/rps_act_freq_mhz"; do
    [ -r "$p" ] && { printf 'gpu\t%s\tfreq\t%s\n' "$n" "$(cat "$p")"; break; }
  done
  for p in "$c/gt_max_freq_mhz" "$c/gt/gt0/rps_max_freq_mhz"; do
    [ -r "$p" ] && { printf 'gpu\t%s\tfreq_max\t%s\n' "$n" "$(cat "$p")"; break; }
  done
done
if command -v nvidia-smi >/dev/null 2>&1; then
  nvidia-smi --query-gpu=index,name,utilization.gpu,memory.used,memory.total,temperature.gpu \
    --format=csv,noheader,nounits 2>/dev/null | tr ',' '\t' | sed 's/^/nvidia\t/'
fi
# Uninterruptible power supplies: every UPS that Network UPS Tools serves
# here, and apcupsd's if that runs instead. Both only read from the local
# daemon, which answers anyone on this machine.
if command -v upsc >/dev/null 2>&1; then
  for u in $(timeout 5 upsc -l 2>/dev/null); do
    timeout 5 upsc "$u" 2>/dev/null | while IFS= read -r line; do
      printf 'ups\t%s\t%s\t%s\n' "$u" "${line%%: *}" "${line#*: }"
    done
  done
fi
if command -v apcaccess >/dev/null 2>&1; then
  timeout 5 apcaccess status 2>/dev/null | while IFS= read -r line; do
    printf 'apc\t%s\t%s\n' "${line%%:*}" "${line#*: }"
  done
fi
systemctl list-units --type=service --all --no-legend --plain --no-pager --state=running,failed 2>/dev/null |
  while read -r unit load active sub desc; do
    printf 'svc\t%s\t%s\t%s\n' "$sub" "$unit" "$desc"
  done
)SH");
}

QString Poller::serverSetupScript(const QString &publicKey) {
    return QStringLiteral(
               "# ProxView: read-only access for the status app. Run as root in the Proxmox shell.\n"
               "id proxview >/dev/null 2>&1 || useradd --system --create-home --home-dir /var/lib/proxview --shell /bin/sh proxview\n"
               "usermod -p '*' proxview\n"
               "cat > /usr/local/bin/proxview-stats <<'PROXVIEW_EOF'\n%1PROXVIEW_EOF\n"
               "chmod 755 /usr/local/bin/proxview-stats\n"
               "install -d -m 700 -o proxview -g proxview /var/lib/proxview/.ssh\n"
               // Appended, not overwritten, so a second desktop running
               // ProxView doesn't lock out the first; running it twice is harmless.
               "KEY='restrict,command=\"/usr/local/bin/proxview-stats\" %2'\n"
               "touch /var/lib/proxview/.ssh/authorized_keys\n"
               "grep -qxF \"$KEY\" /var/lib/proxview/.ssh/authorized_keys || printf '%s\\n' \"$KEY\" >> /var/lib/proxview/.ssh/authorized_keys\n"
               "chown proxview:proxview /var/lib/proxview/.ssh/authorized_keys\n"
               "chmod 600 /var/lib/proxview/.ssh/authorized_keys\n"
               "echo 'ProxView is set up.'\n")
        .arg(statsScript(), publicKey);
}
