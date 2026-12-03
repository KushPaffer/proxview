#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "config.h"
#include "poller.h"
#include "snapshot.h"
#include "theme.h"

// Fixtures are written with single quotes; qmake's dependency scanner
// doesn't understand raw strings and would miss the .moc include below them.
static QJsonDocument json(const char *text) {
    return QJsonDocument::fromJson(QByteArray(text).replace('\'', '"'));
}

class ProxViewTests : public QObject {
    Q_OBJECT

    static Snapshot online() {
        Snapshot s;
        s.configured = true;
        s.online = true;
        s.node = "pve";
        return s;
    }

private slots:
    void parsesNodeStatus() {
        Snapshot s;
        Parse::nodeStatus(s, json("{"
            "'cpu': 0.25, 'cpuinfo': {'cpus': 16, 'model': 'AMD Ryzen 7  5825U'},"
            "'loadavg': ['0.50', '0.40', '0.30'], 'memory': {'used': 8, 'total': 32},"
            "'rootfs': {'used': 1, 'total': 4}, 'uptime': 90061,"
            "'pveversion': 'pve-manager/9.1.2/abc', 'kversion': 'Linux 6.17.2-1-pve #1 SMP'}").object());
        QCOMPARE(s.cpu, 0.25);
        QCOMPARE(s.cpus, 16);
        QCOMPARE(s.cpuModel, QString("AMD Ryzen 7 5825U"));
        QCOMPARE(s.load[2], 0.3);
        QCOMPARE(s.memTotal, 32);
        QCOMPARE(s.pveVersion, QString("9.1.2"));
        QCOMPARE(s.kernel, QString("6.17.2-1-pve"));
    }

    void listsGuestsRunningFirstWithoutTemplates() {
        Snapshot s = online();
        Parse::resources(s, json("["
            "{'type': 'qemu', 'vmid': 100, 'name': 'a', 'status': 'stopped', 'node': 'pve'},"
            "{'type': 'lxc', 'vmid': 105, 'name': 'b', 'status': 'running', 'cpu': 0.5, 'node': 'pve'},"
            "{'type': 'qemu', 'vmid': 9000, 'name': 'tpl', 'template': 1, 'node': 'pve'},"
            "{'type': 'lxc', 'vmid': 200, 'name': 'elsewhere', 'status': 'running', 'node': 'other'},"
            "{'type': 'storage', 'storage': 'local', 'disk': 5, 'maxdisk': 10, 'status': 'available', 'node': 'pve'}"
            "]").array());
        QCOMPARE(s.guests.size(), 2);
        QCOMPARE(s.guests[0].toObject().value("name").toString(), QString("b"));
        QCOMPARE(s.guests[0].toObject().value("cpu").toDouble(), 50.0);
        QCOMPARE(s.storages.size(), 1);
        QVERIFY(s.storages[0].toObject().value("active").toBool());
    }

    void mergesSharesOfOnePool() {
        Snapshot s = online();
        Parse::resources(s, json("["
            "{'type': 'storage', 'storage': 'local', 'plugintype': 'dir', 'disk': 5, 'maxdisk': 10, 'status': 'available', 'node': 'pve'},"
            "{'type': 'storage', 'storage': 'tank-media', 'plugintype': 'nfs', 'disk': 2000000000000, 'maxdisk': 4000000000000, 'status': 'available', 'shared': 1, 'node': 'pve'},"
            "{'type': 'storage', 'storage': 'tank-images', 'plugintype': 'nfs', 'disk': 2000000100000, 'maxdisk': 4000000000000, 'status': 'available', 'shared': 1, 'node': 'pve'},"
            "{'type': 'storage', 'storage': 'tank-backup', 'plugintype': 'nfs', 'disk': 2000000000000, 'maxdisk': 4000000000000, 'status': 'available', 'shared': 1, 'node': 'pve'},"
            "{'type': 'storage', 'storage': 'other-share', 'plugintype': 'nfs', 'disk': 1, 'maxdisk': 9, 'status': 'available', 'shared': 1, 'node': 'pve'}"
            "]").array());
        QCOMPARE(s.storages.size(), 3);
        const QJsonObject nas = s.storages[1].toObject();
        QCOMPARE(nas.value("name").toString(), QString("Tank NAS"));
        QCOMPARE(nas.value("members").toArray().size(), 3);
        QCOMPARE(nas.value("members").toArray()[1].toString(), QString("images"));
        QCOMPARE(s.storages[2].toObject().value("name").toString(), QString("other-share"));
    }

    void hidesTheLocalDirectoryOnTheSystemDisk() {
        Snapshot s = online();
        s.rootUsed = 6000000000;
        s.rootTotal = 225000000000;
        Parse::resources(s, json("["
            "{'type': 'storage', 'storage': 'local', 'plugintype': 'dir', 'disk': 6000001000, 'maxdisk': 225000000000, 'status': 'available', 'node': 'pve'},"
            "{'type': 'storage', 'storage': 'vmpool', 'plugintype': 'lvm', 'disk': 6000000000, 'maxdisk': 225000000000, 'status': 'available', 'node': 'pve'},"
            "{'type': 'storage', 'storage': 'isos', 'plugintype': 'dir', 'disk': 5, 'maxdisk': 900000000000, 'status': 'available', 'node': 'pve'}"
            "]").array());
        const QJsonArray shown = toJson(s).value("storages").toArray();
        QCOMPARE(shown.size(), 2);
        QCOMPARE(shown[0].toObject().value("name").toString(), QString("vmpool"));
    }

    void skipsEmptyRrdMinutes() {
        Snapshot s;
        Parse::rrd(s, json("["
            "{'time': 1}, {'time': 2, 'cpu': 0.1, 'memused': 1, 'memtotal': 4, 'netin': 100, 'netout': 50}"
            "]").array());
        QCOMPARE(s.history.value("cpu").toArray().size(), 1);
        QCOMPARE(s.history.value("memory").toArray()[0].toDouble(), 25.0);
        QCOMPARE(s.netIn, 100.0);
    }

    void readsTheStatsScript() {
        Snapshot s = online();
        Parse::agent(s, "host\tpve\n"
                        "temp\tacpitz\ttemp1\t40000\n"
                        "temp\tk10temp\tTctl\t61500\n"
                        "temp\tamdgpu\tedge\t55000\n"
                        "temp\tbroken\ttemp1\t-273000\n"
                        "gpu\tcard0\tdriver\tsimpledrm\n"
                        "gpu\tcard1\tslot\t0000:04:00.0\n"
                        "gpu\tcard1\tdriver\tamdgpu\n"
                        "gpu\tcard1\tname\tAdvanced Micro Devices, Inc. [AMD/ATI] Barcelo (rev c1)\n"
                        "gpu\tcard1\tbusy\t12\n"
                        "gpu\tcard2\tslot\t0000:00:02.0\n"
                        "gpu\tcard2\tdriver\tvfio-pci\n"
                        "gpu\tcard2\tname\tIntel Corporation Alder Lake-N [UHD Graphics]\n"
                        "svc\trunning\tssh.service\tOpenBSD Secure Shell server\n"
                        "svc\tfailed\tbackup.service\tNightly backup\n");
        QVERIFY(s.agentOk);
        QCOMPARE(s.cpuTemp, 61.5);
        QCOMPARE(s.cpuTempSensor, QString("k10temp Tctl"));
        QCOMPARE(s.temps.size(), 3);
        QCOMPARE(s.gpus.size(), 2);
        const QJsonObject amd = s.gpus[0].toObject();
        QCOMPARE(amd.value("name").toString(), QString("AMD Barcelo"));
        QCOMPARE(amd.value("temp").toDouble(), 55.0);
        QCOMPARE(amd.value("busy").toDouble(), 12.0);
        QCOMPARE(s.gpus[1].toObject().value("name").toString(), QString("Intel UHD Graphics"));
        QVERIFY(s.gpus[1].toObject().value("passthrough").toBool());
        QCOMPARE(s.services[0].toObject().value("state").toString(), QString("failed"));
    }

    void groupsSensorsPerDevice() {
        Snapshot s = online();
        Parse::agent(s, "host\tpve\n"
                        "temp\tnvme\tComposite\t38000\n"
                        "temp\tnvme\tSensor 1\t40000\n"
                        "temp\tnvme\tComposite\t50000\n"
                        "temp\tnvme\tSensor 1\t66000\n"
                        "temp\tnvme\tSensor 2\t-200\n"
                        "temp\tk10temp\tTctl\t40000\n"
                        "temp\tr8169_0_200:00\ttemp1\t51000\n");
        const QJsonArray g = s.sensorGroups;
        QCOMPARE(g.size(), 4);
        QCOMPARE(g[0].toObject().value("kind").toString(), QString("cpu"));
        const QJsonObject second = g[2].toObject();
        QCOMPARE(second.value("kind").toString(), QString("nvme"));
        QCOMPARE(second.value("number").toInt(), 2);
        QCOMPARE(second.value("count").toInt(), 2);
        // The -0.2 °C reading of an unsupported sensor is left out.
        QCOMPARE(second.value("sensors").toArray().size(), 2);
        QCOMPARE(second.value("celsius").toDouble(), 58.0);
        QCOMPARE(second.value("max").toDouble(), 66.0);
        QCOMPARE(g[3].toObject().value("kind").toString(), QString("network"));
    }

    void judgesHealth() {
        Snapshot s;
        QCOMPARE(evaluate(s).level, QString("setup"));
        s.configured = true;
        s.errorCode = "auth";
        QCOMPARE(evaluate(s).level, QString("down"));
        QCOMPARE(evaluate(s).reasons[0].toObject().value("code").toString(), QString("auth"));

        s = online();
        s.cpu = 0.2;
        s.memUsed = 10;
        s.memTotal = 100;
        QCOMPARE(evaluate(s).level, QString("ok"));
        s.cpu = 0.8;
        QCOMPARE(evaluate(s).level, QString("busy"));
        s.cpuTemp = 88;
        QCOMPARE(evaluate(s).level, QString("critical"));
        QCOMPARE(evaluate(s).reasons.size(), 2);

        s = online();
        s.services.append(QJsonObject{{"state", "failed"}, {"unit", "x.service"}});
        QCOMPARE(evaluate(s).level, QString("busy"));
        QCOMPARE(toJson(s).value("failedServices").toInt(), 1);
    }

    void savesConfigPrivately() {
        QTemporaryDir dir;
        Config c;
        c.host = "10.0.0.2";
        c.tokenId = "root@pam!proxview";
        c.tokenSecret = "secret";
        c.fingerprint = "ab:cd";
        QString error;
        QVERIFY(c.save(dir.path() + "/proxview", &error));
        const auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup
                          | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
        QCOMPARE(QFile::permissions(dir.path() + "/proxview/config.json") & others, QFileDevice::Permissions());
        QCOMPARE(QFile::permissions(dir.path() + "/proxview") & others, QFileDevice::Permissions());
        const Config loaded = Config::load(dir.path() + "/proxview");
        QVERIFY(loaded.isComplete());
        QCOMPARE(loaded.fingerprint, QString("AB:CD"));
        QCOMPARE(loaded.port, 8006);
    }

    void keepsTheTemperatureUnitInConfig() {
        QTemporaryDir dir;
        QVERIFY(!Config::load(dir.path()).fahrenheit);
        Config c;
        c.fahrenheit = true;
        QString error;
        QVERIFY(c.save(dir.path() + "/proxview", &error));
        QVERIFY(Config::load(dir.path() + "/proxview").fahrenheit);
    }

    // The unit switch must not write back a connection cached in the window,
    // nor reset unsaved edits in the settings (configChanged would).
    void switchesTheTemperatureUnitAlone() {
        QTemporaryDir dir;
        Backend backend(dir.path());
        Config newer;
        newer.host = "pve.example";
        newer.tokenId = "root@pam!proxview";
        QString error;
        QVERIFY(newer.save(dir.path(), &error));
        QSignalSpy config(&backend, &Backend::configChanged);
        QSignalSpy unit(&backend, &Backend::fahrenheitChanged);
        QCOMPARE(backend.setFahrenheit(true), QString());
        QVERIFY(backend.fahrenheit());
        QCOMPARE(unit.count(), 1);
        QCOMPARE(config.count(), 0);
        const Config loaded = Config::load(dir.path());
        QVERIFY(loaded.fahrenheit);
        QCOMPARE(loaded.host, QString("pve.example"));
        QCOMPARE(loaded.tokenId, QString("root@pam!proxview"));
    }

    void keepsAnUnreadableConfigWhenSwitchingTheUnit() {
        QTemporaryDir dir;
        Backend backend(dir.path());
        QFile file(dir.path() + "/config.json");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"host\": \"pve.example\",");  // cut off mid-write
        file.close();
        QVERIFY(!backend.setFahrenheit(true).isEmpty());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("{\"host\": \"pve.example\","));
    }

    void convertsToFahrenheit() {
        QCOMPARE(Config::toFahrenheit(0), 32.0);
        QCOMPARE(Config::toFahrenheit(100), 212.0);
        QCOMPARE(Config::toFahrenheit(-40), -40.0);
        QCOMPARE(Config::toFahrenheit(70), 158.0);
    }

    void formatsFingerprints() {
        QCOMPARE(Poller::formatFingerprint(QByteArray::fromHex("0aff10")), QString("0A:FF:10"));
    }

    void listsAStandaloneNodeAsItsOwnCluster() {
        Snapshot s = online();
        s.cpu = 0.5;
        s.cpus = 12;
        s.cpuModel = "AMD Ryzen 5 7640HS";
        s.hardware = "GMKtec NucBox K6";
        const QJsonArray status = json("[{'type':'node','name':'pve','local':1,'online':1,'ip':'10.0.0.2'}]").array();
        const QJsonArray resources = json("[{'type':'node','node':'pve','status':'online','cpu':0.1,'maxcpu':12,'mem':1,'maxmem':2},"
                                          "{'type':'lxc','node':'pve','vmid':101,'status':'running'},"
                                          "{'type':'qemu','node':'pve','vmid':100,'status':'stopped'}]").array();
        Parse::cluster(s, status, resources, {});
        QVERIFY(s.clusterName.isEmpty());
        QCOMPARE(s.nodes.size(), 1);
        const QJsonObject n = s.nodes[0].toObject();
        QVERIFY(n.value("local").toBool());
        QCOMPARE(n.value("cpuPercent").toDouble(), 50.0);  // the node's own, fresher reading
        QCOMPARE(n.value("hardware").toString(), QString("GMKtec NucBox K6"));
        QCOMPARE(n.value("containersRunning").toInt(), 1);
        QCOMPARE(n.value("vms").toInt(), 1);
        QCOMPARE(evaluate(s).level, QString("ok"));
    }

    void listsEveryNodeOfACluster() {
        Snapshot s = online();
        const QJsonArray status = json("[{'type':'cluster','name':'home','quorate':1,'nodes':3},"
                                       "{'type':'node','name':'pve2','local':0,'online':1},"
                                       "{'type':'node','name':'pve','local':1,'online':1},"
                                       "{'type':'node','name':'pve3','local':0,'online':0}]").array();
        const QJsonArray resources = json("[{'type':'node','node':'pve2','status':'online','cpu':0.25,'maxcpu':4,'mem':3,'maxmem':8},"
                                          "{'type':'node','node':'pve3','status':'offline'},"
                                          "{'type':'qemu','node':'pve2','vmid':200,'status':'running'}]").array();
        const QJsonObject details{{"pve2", Parse::nodeDetails(json("{'cpuinfo':{'model':'Intel N100','cpus':4},"
                                                                   "'pveversion':'pve-manager/9.1.0/abc'}").object())}};
        Parse::cluster(s, status, resources, details);
        QCOMPARE(s.clusterName, QString("home"));
        QCOMPARE(s.nodes.size(), 3);
        QCOMPARE(s.nodes[0].toObject().value("name").toString(), QString("pve"));
        const QJsonObject second = s.nodes[1].toObject();
        QCOMPARE(second.value("cpuPercent").toDouble(), 25.0);
        QCOMPARE(second.value("cpuModel").toString(), QString("Intel N100"));
        QCOMPARE(second.value("pveVersion").toString(), QString("9.1.0"));
        QCOMPARE(second.value("vmsRunning").toInt(), 1);
        QCOMPARE(s.nodes[2].toObject().value("cpuPercent").toDouble(), -1.0);
        const Health h = evaluate(s);
        QCOMPARE(h.level, QString("busy"));
        QCOMPARE(h.reasons[0].toObject().value("name").toString(), QString("pve3"));

        Parse::cluster(s, json("[{'type':'cluster','name':'home','quorate':0}]").array(), resources, details);
        QCOMPARE(evaluate(s).level, QString("critical"));
    }

    // A server that claims a huge cluster gets only kMaxNodes listed, the
    // node at the address among them.
    void capsTheMemberList() {
        Snapshot s = online();
        QJsonArray status;
        for (int i = 0; i < 5000; ++i)
            status.append(QJsonObject{{"type", "node"}, {"name", QString("n%1").arg(i, 4, 10, QChar('0'))},
                                      {"local", 0}, {"online", 1}, {"ip", "10.0.0.1"}});
        status.append(QJsonObject{{"type", "node"}, {"name", "zz-home"}, {"local", 1}, {"online", 1}});
        Parse::cluster(s, status, {}, {});
        QVERIFY(s.nodes.size() <= Parse::kMaxNodes && s.nodes.size() >= Parse::kMaxNodes - 2);
        QCOMPARE(s.nodesTotal, 5001);
        QCOMPARE(toJson(s).value("nodesTotal").toInt(), 5001);
        bool home = false;
        for (const auto &n : s.nodes)
            home = home || n.toObject().value("name").toString() == "zz-home";
        QVERIFY(home);
    }

    // Members the server marks local get one reserved place, not one each.
    void reservesOnlyTwoPlaces() {
        Snapshot s = online();
        s.node = "shown";
        QJsonArray status;
        for (int i = 0; i < 5000; ++i)
            status.append(QJsonObject{{"type", "node"}, {"name", QString("l%1").arg(i)}, {"local", 1}, {"online", 1}});
        status.append(QJsonObject{{"type", "node"}, {"name", "shown"}, {"local", 0}, {"online", 1}});
        Parse::cluster(s, status, {}, {});
        QCOMPARE(s.nodes.size(), Parse::kMaxNodes);
        QCOMPARE(s.nodesTotal, 5001);
        int local = 0;
        bool shown = false;
        for (const auto &n : s.nodes) {
            local += n.toObject().value("local").toBool();
            shown = shown || n.toObject().value("shown").toBool();
        }
        QCOMPARE(local, 1);
        QVERIFY(shown);
    }

    // Guests, storages, history, and the stats script's lines are capped
    // while reading, the same way.
    void capsEveryServerList() {
        Snapshot s = online();
        QJsonArray resources;
        for (int i = 0; i < 5000; ++i)
            resources.append(QJsonObject{{"type", "qemu"}, {"node", "pve"}, {"vmid", 100 + i}, {"status", "running"}});
        for (int i = 0; i < 1000; ++i)
            resources.append(QJsonObject{{"type", "storage"}, {"node", "pve"}, {"storage", QString("s%1").arg(i)}, {"maxdisk", 10}});
        Parse::resources(s, resources);
        QCOMPARE(s.guests.size(), Parse::kMaxGuests);
        QCOMPARE(s.guestsTotal, 5000);
        QVERIFY(s.storages.size() <= Parse::kMaxStorages);

        QJsonArray rrd;
        for (int i = 0; i < 10000; ++i)
            rrd.append(QJsonObject{{"cpu", 0.5}, {"memused", 1}, {"memtotal", 2}});
        Parse::rrd(s, rrd);
        QCOMPARE(s.history.value("cpu").toArray().size(), Parse::kMaxRrdPoints);

        QByteArray out = "host\tpve\n";
        for (int i = 0; i < 100000; ++i)
            out += "svc\trunning\tunit" + QByteArray::number(i) + ".service\tx\n";
        out += "temp\tk10temp\tTctl\t50000\n";  // past the line limit: not read
        Parse::agent(s, out);
        QVERIFY(s.services.size() <= Parse::kMaxServices);
        QCOMPARE(s.cpuTemp, -1.0);
        QCOMPARE(s.hostname, QString("pve"));
    }

    // A picked node is shown with its own fresh numbers; the node at the
    // address stays marked as such and keeps the model it reported earlier.
    void showsAPickedNode() {
        Snapshot s = online();
        s.node = "pve2";
        s.homeNode = "pve";
        s.cpu = 0.75;
        s.cpus = 4;
        s.cpuModel = "Intel N100";
        const QJsonArray status = json("[{'type':'cluster','name':'home','quorate':1,'nodes':2},"
                                       "{'type':'node','name':'pve','local':1,'online':1,'ip':'10.0.0.2'},"
                                       "{'type':'node','name':'pve2','local':0,'online':1,'ip':'10.0.0.3'}]").array();
        const QJsonArray resources = json("[{'type':'node','node':'pve','status':'online','cpu':0.1,'maxcpu':12,'mem':1,'maxmem':2},"
                                          "{'type':'node','node':'pve2','status':'online','cpu':0.2,'maxcpu':4,'mem':3,'maxmem':8}]").array();
        QJsonObject home = Parse::nodeDetails(json("{'cpuinfo':{'model':'AMD Ryzen 7','cpus':12}}").object());
        home.insert("hardware", "GMKtec M6 Ultra");
        Parse::cluster(s, status, resources, QJsonObject{{"pve", home}});
        const QJsonObject first = s.nodes[0].toObject(), second = s.nodes[1].toObject();
        QVERIFY(first.value("local").toBool());
        QVERIFY(!first.value("shown").toBool());
        QCOMPARE(first.value("hardware").toString(), QString("GMKtec M6 Ultra"));
        QCOMPARE(first.value("cpuModel").toString(), QString("AMD Ryzen 7"));
        QVERIFY(!second.value("local").toBool());
        QVERIFY(second.value("shown").toBool());
        QCOMPARE(second.value("cpuPercent").toDouble(), 75.0);
        QCOMPARE(second.value("cpuModel").toString(), QString("Intel N100"));
        QCOMPARE(toJson(s).value("homeNode").toString(), QString("pve"));
    }

    void namesTheHardware() {
        QCOMPARE(Parse::hardwareName({{"sys_vendor", "Micro-Star International Co., Ltd."}, {"product_name", "MS-01"}}),
                 QString("Micro-Star International MS-01"));
        // Placeholders fall back to the board.
        QCOMPARE(Parse::hardwareName({{"sys_vendor", "Default string"}, {"product_name", "Default string"},
                                      {"board_vendor", "GMKtec"}, {"board_name", "NucBox K6"}}),
                 QString("GMKtec NucBox K6"));
        QCOMPARE(Parse::hardwareName({{"sys_vendor", "LENOVO"}, {"product_name", "LENOVO ThinkCentre"}}), QString("LENOVO ThinkCentre"));
        QCOMPARE(Parse::hardwareName({{"product_name", "To Be Filled By O.E.M."}}), QString());
        Snapshot s;
        s.nodes = QJsonArray{QJsonObject{{"name", "pve"}, {"local", true}, {"shown", true}, {"hardware", ""}}};
        Parse::agent(s, "host\tpve\ndmi\tsys_vendor\tIntel Corporation\ndmi\tproduct_name\tNUC12WSHi7\n");
        QCOMPARE(s.nodes[0].toObject().value("hardware").toString(), s.hardware);
        QCOMPARE(s.hardware, QString("Intel NUC12WSHi7"));
        QVERIFY(!s.agentOutdated);
        Parse::agent(s, "host\tpve\n");
        QVERIFY(s.agentOutdated);
    }

    void reportsMissingSetupWithoutNetwork() {
        QTemporaryDir dir;
        Poller poller(dir.path());
        QSignalSpy spy(&poller, &Poller::finished);
        poller.fetch();
        QVERIFY(spy.wait(1000));
        QCOMPARE(poller.snapshot().errorCode, QString("setup"));
    }

    void readsANutUps() {
        Snapshot s = online();
        Parse::agent(s, "host\tpve\n"
                        "ups\tups0\tbattery.charge\t100\n"
                        "ups\tups0\tbattery.runtime\t2730\n"
                        "ups\tups0\tbattery.voltage\t13.5\n"
                        "ups\tups0\tdevice.mfr\tEATON\n"
                        "ups\tups0\tdevice.model\tEllipse ECO 650\n"
                        "ups\tups0\tinput.voltage\t231.0\n"
                        "ups\tups0\tups.load\t12\n"
                        "ups\tups0\tups.realpower.nominal\t400\n"
                        "ups\tups0\tups.status\tOL CHRG\n"
                        "svc\trunning\tnut-server.service\tNetwork UPS Tools\n");
        QCOMPARE(s.upses.size(), 1);
        const QJsonObject u = s.upses[0].toObject();
        QCOMPARE(u.value("model").toString(), QString("EATON Ellipse ECO 650"));
        QCOMPARE(u.value("charge").toDouble(), 100.0);
        QCOMPARE(u.value("runtime").toDouble(), 2730.0);
        QCOMPARE(u.value("watts").toDouble(), 48.0);   // 12 % of 400 W
        QVERIFY(u.value("charging").toBool());
        QVERIFY(!u.value("onBattery").toBool());
        QCOMPARE(u.value("vars").toObject().value("input.voltage").toString(), QString("231.0"));
        QVERIFY(!s.upsOutdated);
        QCOMPARE(evaluate(s).level, QString("ok"));

        // Power cut: on battery is worth a look, low battery is critical.
        Parse::agent(s, "host\tpve\nups\tups0\tups.status\tOB DISCHRG\nups\tups0\tbattery.charge\t64\n");
        Health h = evaluate(s);
        QCOMPARE(h.level, QString("busy"));
        QCOMPARE(h.reasons[0].toObject().value("code").toString(), QString("upsBattery"));
        Parse::agent(s, "host\tpve\nups\tups0\tups.status\tOB LB\nups\tups0\tbattery.charge\t18\n");
        QCOMPARE(evaluate(s).level, QString("critical"));
        QCOMPARE(evaluate(s).reasons[0].toObject().value("code").toString(), QString("upsLow"));
    }

    void readsApcupsd() {
        Snapshot s = online();
        Parse::agent(s, "host\tpve\n"
                        "apc\tUPSNAME \tbackups\n"
                        "apc\tMODEL    \tBack-UPS ES 700G \n"
                        "apc\tSTATUS   \tONBATT \n"
                        "apc\tBCHARGE  \t87.0 Percent\n"
                        "apc\tTIMELEFT \t31.5 Minutes\n"
                        "apc\tLOADPCT  \t9.0 Percent\n"
                        "apc\tNOMPOWER \t405 Watts\n");
        QCOMPARE(s.upses.size(), 1);
        const QJsonObject u = s.upses[0].toObject();
        QCOMPARE(u.value("name").toString(), QString("backups"));
        QCOMPARE(u.value("source").toString(), QString("apcupsd"));
        QVERIFY(u.value("onBattery").toBool());
        QCOMPARE(u.value("charge").toDouble(), 87.0);
        QCOMPARE(u.value("runtime").toDouble(), 1890.0);
        QVERIFY(qAbs(u.value("watts").toDouble() - 36.45) < 0.1);
    }

    void asksForTheNewScriptWhenNutRuns() {
        Snapshot s = online();
        Parse::agent(s, "host\tpve\nsvc\trunning\tnut-server.service\tNetwork UPS Tools\n");
        QVERIFY(s.upses.isEmpty());
        QVERIFY(s.upsOutdated);
        QVERIFY(toJson(s).value("ups").isNull());
    }

    void serverScriptPinsTheKey() {
        const QString script = Poller::serverSetupScript("ssh-ed25519 AAAA test");
        QVERIFY(script.contains("restrict,command=\"/usr/local/bin/proxview-stats\" ssh-ed25519 AAAA test"));
        QVERIFY(script.contains("PROXVIEW_EOF\nchmod 755"));
        QVERIFY(script.contains("upsc -l"));
    }

    void readsTheAccent() {
        QTemporaryDir dir;
        QFile f(dir.path() + "/colors.toml");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("accent = \"#7aa2f7\"\n");
        f.close();
        QCOMPARE(Theme::readAccent(f.fileName()), QString("#7aa2f7"));
        QCOMPARE(Theme::readAccent(dir.path() + "/missing.toml"), QString("#FFD60A"));
    }
};

QTEST_GUILESS_MAIN(ProxViewTests)
#include "proxview_tests.moc"
