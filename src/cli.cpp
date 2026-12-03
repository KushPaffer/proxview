// Commands that need no display, so the bar widget, scripts, and agents can
// read the server. Follows Hype's src/cli.cpp.
#include "cli.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>
#include <cmath>

#include "config.h"
#include "poller.h"

namespace {

const char *kUsage =
    "Usage: proxview [open]                 open the window\n"
    "       proxview status [--json]        server load, temperatures, guests, health\n"
    "       proxview guests [--json]        VMs and containers\n"
    "       proxview services [--json]      running and failed services (needs the SSH key)\n"
    "       proxview setup --host <address> --token-id <user@realm!name> [--port 8006]\n"
    "                      [--fingerprint <sha256>] [--ssh]\n"
    "                                       reads the token secret from stdin\n"
    "       proxview server-script          the block to paste into the Proxmox shell\n"
    "       proxview bar install            add the status icon to the Omarchy bar\n"
    "       proxview skill install          install the agent skill for Claude Code\n";

int fail(const QString &message, bool json) {
    QTextStream err(stderr);
    if (json)
        err << QJsonDocument(QJsonObject{{"error", message}}).toJson(QJsonDocument::Compact) << "\n";
    else
        err << "proxview: " << message << "\n";
    return 1;
}

Snapshot fetchOnce() {
    Poller poller(Config::defaultDirectory());
    QEventLoop loop;
    QObject::connect(&poller, &Poller::finished, &loop, &QEventLoop::quit);
    poller.fetch();
    if (poller.busy())
        loop.exec();
    return poller.snapshot();
}

QString gib(double bytes) { return QString::number(bytes / 1073741824.0, 'f', 1) + " GiB"; }

QString duration(qint64 seconds) {
    const qint64 d = seconds / 86400, h = seconds % 86400 / 3600, m = seconds % 3600 / 60;
    return d > 0 ? QString("%1d %2h").arg(d).arg(h) : QString("%1h %2m").arg(h).arg(m);
}

// The bar widget reads this too, so a server that is down still prints its
// JSON on stdout; the exit code and stderr say that it failed.
int status(bool json) {
    const Snapshot s = fetchOnce();
    QTextStream out(stdout);
    QJsonObject o = toJson(s);
    const bool fahrenheit = Config::load(Config::defaultDirectory()).fahrenheit;
    const auto degrees = [fahrenheit](double celsius) {
        return fahrenheit ? Config::toFahrenheit(celsius) : celsius;
    };
    const QString unit = fahrenheit ? " °F" : " °C";
    if (json) {
        // Numbers stay °C for scripts; this says what the text view would show.
        o["temperatureUnit"] = fahrenheit ? "F" : "C";
        out << QJsonDocument(o).toJson(QJsonDocument::Compact) << "\n";
        out.flush();
        if (!s.online)
            return fail(s.configured ? s.error : "not set up, run proxview setup or open the window", true);
        return 0;
    }
    if (!s.configured)
        return fail("not set up, run proxview setup or open the window", false);
    if (!s.online)
        return fail(s.error, false);
    out << "Node      " << s.node << "  (PVE " << s.pveVersion << ", kernel " << s.kernel << ", up " << duration(s.uptime) << ")\n";
    if (!s.hardware.isEmpty())
        out << "Hardware  " << s.hardware << "\n";
    if (!s.clusterName.isEmpty())
        out << "Cluster   " << s.clusterName << (s.quorate ? "" : "  NO QUORUM") << "\n";
    if (s.nodes.size() > 1)
        for (const auto &value : s.nodes) {
            const QJsonObject n = value.toObject();
            out << "  " << QString("%1").arg(n["name"].toString(), -14)
                << (n["online"].toBool() ? QString("%1 % CPU  %2 of %3").arg(n["cpuPercent"].toDouble(), 5, 'f', 1)
                                                .arg(gib(qint64(n["memUsed"].toDouble())), gib(qint64(n["memTotal"].toDouble())))
                                         : QString("offline"))
                << (n["local"].toBool() ? "  (this one)" : "") << "\n";
        }
    out << "Health    " << o["health"].toObject()["level"].toString() << "\n"
        << "CPU       " << QString::number(s.cpu * 100, 'f', 1) << " % of " << s.cpus << " threads, load "
        << s.load[0] << " " << s.load[1] << " " << s.load[2] << "\n"
        << "Memory    " << gib(s.memUsed) << " of " << gib(s.memTotal) << "\n";
    if (s.cpuTemp >= 0)
        out << "CPU temp  " << QString::number(degrees(s.cpuTemp), 'f', 1) << unit << " (" << s.cpuTempSensor << ")\n";
    for (const auto &g : s.gpus) {
        const QJsonObject gpu = g.toObject();
        out << "GPU       " << gpu["name"].toString(gpu["driver"].toString());
        if (gpu["passthrough"].toBool())
            out << "  passed through to a VM";
        if (gpu["busy"].toDouble() >= 0)
            out << "  " << gpu["busy"].toDouble() << " % busy";
        if (gpu["temp"].toDouble() >= 0)
            out << "  " << degrees(gpu["temp"].toDouble()) << unit;
        out << "\n";
    }
    out << "Guests    " << o["vmsRunning"].toInt() << "/" << o["vms"].toInt() << " VMs, "
        << o["containersRunning"].toInt() << "/" << o["containers"].toInt() << " containers running\n";
    for (const auto &value : s.upses) {
        const QJsonObject u = value.toObject();
        out << "UPS       " << u["name"].toString() << ": " << u["charge"].toDouble() << " %, "
            << (u["onBattery"].toBool() ? "ON BATTERY" : "on mains");
        if (u["runtime"].toDouble() >= 0)
            out << ", " << duration(qint64(u["runtime"].toDouble())) << " runtime";
        if (u["load"].toDouble() >= 0)
            out << ", load " << u["load"].toDouble() << " %";
        out << "\n";
    }
    if (s.upsOutdated)
        out << "UPS       a UPS daemon runs, but the server's stats script is too old; re-run `proxview server-script` there\n";
    if (s.agentConfigured && !s.agentOk)
        out << "SSH       " << s.agentError << "\n";
    return 0;
}

int guests(bool json) {
    const Snapshot s = fetchOnce();
    if (!s.online)
        return fail(s.configured ? s.error : "not set up", json);
    QTextStream out(stdout);
    if (json) {
        out << QJsonDocument(s.guests).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    for (const auto &value : s.guests) {
        const QJsonObject g = value.toObject();
        out << QString("%1  %2  %3  %4  %5 % CPU  %6")
                   .arg(g["vmid"].toInt(), 5)
                   .arg(g["type"].toString() == "qemu" ? "VM " : "CT ")
                   .arg(g["name"].toString(), -24)
                   .arg(g["status"].toString(), -8)
                   .arg(g["cpu"].toDouble(), 5, 'f', 1)
                   .arg(gib(g["mem"].toDouble()) + " / " + gib(g["maxmem"].toDouble()))
            << "\n";
    }
    return 0;
}

int services(bool json) {
    const Snapshot s = fetchOnce();
    if (!s.agentConfigured)
        return fail("the SSH key is not set up, see proxview server-script", json);
    if (!s.agentOk)
        return fail(s.agentError, json);
    QTextStream out(stdout);
    if (json) {
        out << QJsonDocument(s.services).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    for (const auto &value : s.services) {
        const QJsonObject svc = value.toObject();
        out << QString("%1  %2  %3").arg(svc["state"].toString(), -8).arg(svc["unit"].toString(), -40)
                   .arg(svc["description"].toString())
            << "\n";
    }
    return 0;
}

int setup(const QStringList &args, bool json) {
    Config c = Config::load(Config::defaultDirectory());
    for (int i = 1; i < args.size(); ++i) {
        const QString a = args[i];
        if (a == "--ssh")
            c.sshEnabled = true;
        else if (a == "--host" && i + 1 < args.size())
            c.host = args[++i];
        else if (a == "--port" && i + 1 < args.size())
            c.port = args[++i].toInt();
        else if (a == "--token-id" && i + 1 < args.size())
            c.tokenId = args[++i];
        else if (a == "--fingerprint" && i + 1 < args.size())
            c.fingerprint = args[++i].toUpper();
        else
            return fail("unknown option " + a, json);
    }
    // The secret comes on stdin, so it never shows up in the process list
    // or the shell history.
    QTextStream in(stdin);
    const QString secret = in.readLine().trimmed();
    if (!secret.isEmpty())
        c.tokenSecret = secret;
    if (c.host.isEmpty() || c.tokenId.isEmpty() || c.tokenSecret.isEmpty())
        return fail("--host, --token-id, and a secret on stdin are needed", json);
    if (c.fingerprint.isEmpty()) {
        QEventLoop loop;
        QString error;
        Poller::fetchFingerprint(c.host, c.port, &loop, [&](const QString &fp, const QString &e) {
            c.fingerprint = fp;
            error = e;
            loop.quit();
        });
        loop.exec();
        if (c.fingerprint.isEmpty())
            return fail("could not fetch the certificate: " + error, json);
        QTextStream(stderr) << "proxview: trusting certificate " << c.fingerprint
                            << "\n          compare it under Node > System > Certificates\n";
    }
    QString error;
    if (!c.save(Config::defaultDirectory(), &error))
        return fail(error, json);
    return status(json);
}

int serverScript() {
    QString error;
    const QString key = Poller::ensureKey(Config::defaultDirectory(), &error);
    if (key.isEmpty())
        return fail(error, false);
    QTextStream(stdout) << Poller::serverSetupScript(key);
    return 0;
}

// Copies the bundled bar widget into Omarchy's plugin directory and puts it
// on the bar. The shell picks plugins up a moment after they appear, so the
// placement is retried for a few seconds.
int installBar() {
    const QString base = qEnvironmentVariable("XDG_CONFIG_HOME").isEmpty()
                             ? QDir::homePath() + "/.config" : qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString dir = base + "/omarchy/plugins/proxview";
    for (const QString &file : {"manifest.json", "BarWidget.qml", "i18n/en.json", "i18n/de.json"}) {
        QFile source(":/bar/" + file);
        const QString path = dir + "/" + file;
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile target(path);
        if (!source.open(QIODevice::ReadOnly) || !target.open(QIODevice::WriteOnly)
            || target.write(source.readAll()) < 0 || !target.commit())
            return fail("could not write " + path, false);
    }
    QTextStream out(stdout);
    out << "Installed the bar widget in " << dir << "\n";
    if (QStandardPaths::findExecutable("omarchy").isEmpty()) {
        out << "Omarchy isn't installed, so the widget wasn't put on a bar.\n";
        return 0;
    }
    for (int attempt = 0; attempt < 10; ++attempt) {
        QProcess put;
        put.start("omarchy", {"bar", "put", "kushpaffer.proxview"});
        put.waitForFinished(5000);
        if (put.exitCode() == 0) {
            out << QString::fromUtf8(put.readAllStandardOutput());
            out << "If an older version of the icon still shows, run omarchy-restart-shell.\n";
            return 0;
        }
        QThread::msleep(700);
    }
    return fail("Omarchy didn't pick up the widget; run omarchy bar put kushpaffer.proxview", false);
}

int installSkill() {
    QFile source(":/skill/SKILL.md");
    if (!source.open(QIODevice::ReadOnly))
        return fail("the bundled skill is missing", false);
    const QString dir = QDir::homePath() + "/.claude/skills/proxview";
    QDir().mkpath(dir);
    QSaveFile target(dir + "/SKILL.md");
    if (!target.open(QIODevice::WriteOnly) || target.write(source.readAll()) < 0 || !target.commit())
        return fail("could not write " + target.fileName(), false);
    QTextStream(stdout) << "Installed " << target.fileName() << "\n";
    return 0;
}

} // namespace

bool isGuiCommand(const QStringList &args) {
    return args.isEmpty() || args.first() == "open";
}

int runCli(QStringList args) {
    const bool json = args.removeAll("--json") > 0;
    const QString command = args.value(0);
    if (command == "status" && args.size() == 1)
        return status(json);
    if (command == "guests" && args.size() == 1)
        return guests(json);
    if (command == "services" && args.size() == 1)
        return services(json);
    if (command == "setup")
        return setup(args, json);
    if (command == "server-script" && args.size() == 1)
        return serverScript();
    if (command == "bar" && args.value(1) == "install" && args.size() == 2)
        return installBar();
    if (command == "skill" && args.value(1) == "install" && args.size() == 2)
        return installSkill();
    if (command == "help" || command == "--help" || command == "-h") {
        QTextStream(stdout) << kUsage;
        return 0;
    }
    QTextStream(stderr) << kUsage;
    return 1;
}
