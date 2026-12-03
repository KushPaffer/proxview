#include "snapshot.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace {

// Proxmox sends numbers sometimes as numbers and sometimes as strings
// (loadavg), and leaves fields out when it has no data.
double number(const QJsonValue &v, double fallback = -1) {
    if (v.isDouble())
        return v.toDouble();
    bool ok = false;
    const double d = v.toString().toDouble(&ok);
    return ok ? d : fallback;
}

qint64 bytes(const QJsonValue &v) {
    const double d = number(v, 0);
    return d > 0 ? qint64(d) : 0;
}

double round1(double v) { return std::round(v * 10) / 10; }

// lspci names are long: "Advanced Micro Devices, Inc. [AMD/ATI] Barcelo
// (rev c1)" becomes "AMD Barcelo", "NVIDIA Corporation GA106 [GeForce RTX
// 3060]" becomes "NVIDIA GeForce RTX 3060".
QString shortGpuName(QString name) {
    name.remove(QRegularExpression(R"(\s*\(rev [0-9a-fA-F]+\)$)"));
    static const QList<QPair<QString, QString>> vendors{
        {"Advanced Micro Devices, Inc. [AMD/ATI] ", "AMD "},
        {"Intel Corporation ", "Intel "},
        {"NVIDIA Corporation ", "NVIDIA "},
    };
    for (const auto &[prefix, brand] : vendors)
        if (name.startsWith(prefix)) {
            QString model = name.mid(prefix.size());
            // Intel's and NVIDIA's bracketed name is the product; AMD's is a
            // list of every product on the chip, so its code name reads better.
            const auto m = QRegularExpression(R"(\s*\[([^\]]+)\]$)").match(model);
            if (m.hasMatch())
                model = brand == "AMD " ? model.left(m.capturedStart()) : m.captured(1);
            return brand + model;
        }
    return name;
}

// What a hwmon chip measures, so the window can name it in the user's
// language instead of showing driver names like r8169_0_200:00.
QString sensorKind(const QString &chip) {
    auto starts = [&](std::initializer_list<const char *> prefixes) {
        for (const char *p : prefixes)
            if (chip.startsWith(QLatin1String(p)))
                return true;
        return false;
    };
    if (starts({"k10temp", "zenpower", "coretemp", "cpu_thermal"})) return "cpu";
    if (starts({"amdgpu", "radeon", "nouveau", "i915", "xe"})) return "gpu";
    if (starts({"nvme"})) return "nvme";
    if (starts({"drivetemp"})) return "disk";
    if (starts({"spd5118", "jc42", "ee1004"})) return "ram";
    if (starts({"r8169", "r8125", "igc", "igb", "e1000", "ixgbe", "i40e", "ice", "atlantic", "tg3", "bnxt", "mlx"})) return "network";
    if (starts({"mt7", "iwlwifi", "ath", "rtw", "brcm"})) return "wifi";
    if (starts({"acpitz", "nct", "it87", "asus", "thinkpad", "pch_", "f71", "w83"})) return "board";
    return "other";
}

// One entry per device: its sensors, their average, and their maximum, in
// a fixed order (CPU first), numbered when a kind has several devices.
QJsonArray groupSensors(const QJsonArray &temps) {
    static const QStringList order{"cpu", "gpu", "nvme", "disk", "ram", "network", "wifi", "board", "other"};
    QMap<int, QJsonArray> byDevice;
    QMap<int, QString> chips;
    for (const auto &value : temps) {
        const QJsonObject t = value.toObject();
        const int d = t.value("device").toInt();
        byDevice[d].append(QJsonObject{{"label", t.value("label")}, {"celsius", t.value("celsius")}});
        chips[d] = t.value("chip").toString();
    }
    QList<QJsonObject> groups;
    QHash<QString, int> perKind;
    for (auto it = byDevice.begin(); it != byDevice.end(); ++it) {
        double sum = 0, max = -1;
        for (const auto &v : it.value()) {
            const double c = v.toObject().value("celsius").toDouble();
            sum += c;
            max = std::max(max, c);
        }
        const QString kind = sensorKind(chips[it.key()]);
        groups.append(QJsonObject{
            {"kind", kind}, {"chip", chips[it.key()]}, {"number", ++perKind[kind]},
            {"celsius", round1(sum / it.value().size())}, {"max", max}, {"sensors", it.value()},
        });
    }
    std::stable_sort(groups.begin(), groups.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return order.indexOf(a.value("kind").toString()) < order.indexOf(b.value("kind").toString());
    });
    QJsonArray result;
    for (QJsonObject g : groups) {
        // "NVMe SSD 2" only when there is a first one.
        g.insert("count", perKind.value(g.value("kind").toString()));
        result.append(g);
    }
    return result;
}

// Network shares that report the same size and the same use sit on one
// pool, so they count once: tank-images, tank-backup, and
// tank-media become "Tank NAS" with the three shares listed.
QJsonArray mergeSharedPools(const QJsonArray &storages) {
    QJsonArray result;
    QList<QJsonArray> pools;
    auto isShare = [](const QJsonObject &st) {
        const QString type = st.value("type").toString();
        return (type == "nfs" || type == "cifs") && st.value("active").toBool() && st.value("total").toDouble() > 0;
    };
    for (const auto &value : storages) {
        const QJsonObject st = value.toObject();
        if (!isShare(st)) {
            result.append(st);
            continue;
        }
        bool placed = false;
        for (auto &pool : pools) {
            const QJsonObject first = pool.first().toObject();
            // Used space is read a moment apart per share, so a few MB of
            // difference still means the same pool.
            if (first.value("total").toDouble() == st.value("total").toDouble()
                && std::abs(first.value("used").toDouble() - st.value("used").toDouble()) < 64.0 * 1048576) {
                pool.append(st);
                placed = true;
                break;
            }
        }
        if (!placed)
            pools.append(QJsonArray{st});
    }
    for (const auto &pool : pools) {
        if (pool.size() == 1) {
            result.append(pool.first());
            continue;
        }
        QStringList names;
        for (const auto &st : pool)
            names << st.toObject().value("name").toString();
        QString prefix = names.first();
        for (const QString &n : names)
            while (!n.startsWith(prefix))
                prefix.chop(1);
        QStringList members;
        for (const QString &n : names)
            members << (n.size() > prefix.size() ? n.mid(prefix.size()) : n);
        QString base = prefix;
        while (!base.isEmpty() && !base.back().isLetterOrNumber())
            base.chop(1);
        if (!base.isEmpty())
            base[0] = base[0].toUpper();
        QJsonObject merged = pool.first().toObject();
        merged.insert("name", base.isEmpty() ? QString("NAS") : base + " NAS");
        merged.insert("members", QJsonArray::fromStringList(members));
        result.append(merged);
    }
    return result;
}

// Proxmox's "local" storage is a directory on the system disk, which the
// window already shows as the system disk; a directory storage of exactly
// the root filesystem's size and use is that disk again and is left out.
QJsonArray withoutRootDuplicates(const Snapshot &s) {
    QJsonArray result;
    for (const auto &value : s.storages) {
        const QJsonObject st = value.toObject();
        const bool onRoot = st.value("type").toString() == "dir" && s.rootTotal > 0
                            && std::abs(st.value("total").toDouble() - double(s.rootTotal)) < 1048576
                            && std::abs(st.value("used").toDouble() - double(s.rootUsed)) < 64.0 * 1048576;
        if (!onRoot)
            result.append(st);
    }
    return result;
}

} // namespace

void Parse::nodeStatus(Snapshot &s, const QJsonObject &d) {
    s.cpu = number(d.value("cpu"));
    const QJsonObject info = d.value("cpuinfo").toObject();
    s.cpus = info.value("cpus").toInt();
    s.cpuModel = info.value("model").toString().simplified();
    const QJsonArray load = d.value("loadavg").toArray();
    for (int i = 0; i < 3; ++i)
        s.load[i] = number(load.at(i));
    const QJsonObject mem = d.value("memory").toObject();
    s.memUsed = bytes(mem.value("used"));
    s.memTotal = bytes(mem.value("total"));
    const QJsonObject swap = d.value("swap").toObject();
    s.swapUsed = bytes(swap.value("used"));
    s.swapTotal = bytes(swap.value("total"));
    const QJsonObject root = d.value("rootfs").toObject();
    s.rootUsed = bytes(root.value("used"));
    s.rootTotal = bytes(root.value("total"));
    s.uptime = qint64(number(d.value("uptime"), 0));
    // "pve-manager/8.2.4/faa83925c9641325" → "8.2.4"
    s.pveVersion = d.value("pveversion").toString().section('/', 1, 1);
    s.kernel = d.value("current-kernel").toObject().value("release").toString();
    if (s.kernel.isEmpty())
        s.kernel = d.value("kversion").toString().section(' ', 1, 1);
}

void Parse::resources(Snapshot &s, const QJsonArray &data) {
    // Guests and storages are counted as they come and kept only up to
    // their limits, so a huge list is never held or sorted whole.
    QList<QJsonObject> guests;
    QJsonArray storages;
    s.guestsTotal = 0;
    for (const auto &value : data) {
        const QJsonObject r = value.toObject();
        if (!s.node.isEmpty() && !r.value("node").toString().isEmpty() && r.value("node").toString() != s.node)
            continue;
        const QString type = r.value("type").toString();
        if (type == "qemu" || type == "lxc") {
            if (r.value("template").toInt() == 1)
                continue;
            if (++s.guestsTotal > kMaxGuests)
                continue;
            const int vmid = r.value("vmid").toInt();
            guests.append(QJsonObject{
                {"vmid", vmid},
                {"name", r.value("name").toString(QString::number(vmid)).left(256)},
                {"type", type},
                {"status", r.value("status").toString()},
                {"cpu", round1(number(r.value("cpu"), 0) * 100)},
                {"cpus", number(r.value("maxcpu"), 0)},
                {"mem", double(bytes(r.value("mem")))},
                {"maxmem", double(bytes(r.value("maxmem")))},
                {"disk", double(bytes(r.value("disk")))},
                {"maxdisk", double(bytes(r.value("maxdisk")))},
                {"uptime", number(r.value("uptime"), 0)},
                {"tags", r.value("tags").toString().left(512)},
            });
        } else if (type == "storage") {
            if (storages.size() >= kMaxStorages)
                continue;
            const qint64 total = bytes(r.value("maxdisk"));
            storages.append(QJsonObject{
                {"name", r.value("storage").toString().left(256)},
                {"type", r.value("plugintype").toString()},
                {"used", double(bytes(r.value("disk")))},
                {"total", double(total)},
                {"active", r.value("status").toString() == "available"},
                {"shared", r.value("shared").toInt() == 1},
            });
        }
    }
    // Running guests first, then by id, the way the Proxmox tree lists them.
    std::sort(guests.begin(), guests.end(), [](const QJsonObject &a, const QJsonObject &b) {
        const bool ra = a.value("status").toString() == "running", rb = b.value("status").toString() == "running";
        if (ra != rb)
            return ra;
        return a.value("vmid").toInt() < b.value("vmid").toInt();
    });
    s.guests = QJsonArray();
    for (const auto &g : guests)
        s.guests.append(g);
    s.storages = mergeSharedPools(storages);
}

void Parse::rrd(Snapshot &s, const QJsonArray &data) {
    QJsonArray cpu, memory, netIn, netOut;
    // An hour is about 70 points; only the newest kMaxRrdPoints are read.
    for (qsizetype i = std::max<qsizetype>(0, data.size() - kMaxRrdPoints); i < data.size(); ++i) {
        const QJsonObject p = data[i].toObject();
        // Minutes without data (the server was off) come without values.
        const double c = number(p.value("cpu")), used = number(p.value("memused")),
                     total = number(p.value("memtotal")), in = number(p.value("netin")), out = number(p.value("netout"));
        if (c < 0)
            continue;
        cpu.append(round1(c * 100));
        memory.append(total > 0 && used >= 0 ? round1(used / total * 100) : 0);
        netIn.append(std::max(0.0, in));
        netOut.append(std::max(0.0, out));
        if (in >= 0)
            s.netIn = in;
        if (out >= 0)
            s.netOut = out;
        const double io = number(p.value("iowait"));
        if (io >= 0)
            s.iowait = io;
    }
    s.history = QJsonObject{{"cpu", cpu}, {"memory", memory}, {"netIn", netIn}, {"netOut", netOut}};
}

QJsonObject Parse::nodeDetails(const QJsonObject &d) {
    const QJsonObject info = d.value("cpuinfo").toObject();
    return QJsonObject{
        {"cpuModel", info.value("model").toString().simplified()},
        {"cpus", info.value("cpus").toInt()},
        {"pveVersion", d.value("pveversion").toString().section('/', 1, 1)},
    };
}

void Parse::cluster(Snapshot &s, const QJsonArray &status, const QJsonArray &resources, const QJsonObject &details) {
    s.clusterName.clear();
    s.quorate = true;
    s.nodesTotal = 0;

    // Members are counted as they come and kept only up to kMaxNodes, so a
    // server that claims a huge cluster never makes ProxView hold or sort
    // more than that. Two places are reserved, each for one entry at most:
    // the first member the server marks local, and the node shown (picked
    // by name, so no server data decides it). Everything else, including
    // further members marked local, shares the other kMaxNodes - 2.
    const QString home = s.homeNode.isEmpty() ? s.node : s.homeNode;
    QList<QJsonObject> members;
    QSet<QString> kept;
    int others = 0;
    bool localTaken = false, shownTaken = false;
    auto offer = [&](QJsonObject member) {
        const QString name = member.value("name").toString();
        ++s.nodesTotal;
        if (members.size() >= kMaxNodes || kept.contains(name))
            return;
        if (name == s.node && !shownTaken) {
            shownTaken = true;
            if (member.value("local").toBool())
                localTaken = true;
        } else if (member.value("local").toBool() && !localTaken) {
            localTaken = true;
        } else {
            member.insert("local", false);
            if (others >= kMaxNodes - 2)
                return;
            ++others;
        }
        kept.insert(name);
        members.append(member);
    };

    // The member list: /cluster/status, or the resources when it is missing.
    for (const auto &value : status) {
        const QJsonObject o = value.toObject();
        const QString type = o.value("type").toString();
        if (type == "cluster") {
            s.clusterName = o.value("name").toString().left(256);
            s.quorate = o.value("quorate").toInt(1) == 1;
        } else if (type == "node") {
            offer(QJsonObject{
                {"name", o.value("name").toString().left(256)},
                {"ip", o.value("ip").toString().left(64)},
                {"online", o.value("online").toInt() == 1},
                {"local", o.value("local").toInt() == 1 || (!s.homeNode.isEmpty() && o.value("name").toString() == s.homeNode)},
            });
        }
    }
    if (members.isEmpty()) {
        s.nodesTotal = 0;
        for (const auto &value : resources) {
            const QJsonObject r = value.toObject();
            if (r.value("type").toString() != "node")
                continue;
            const QString name = r.value("node").toString().left(256);
            offer(QJsonObject{
                {"name", name}, {"ip", QString()},
                {"online", r.value("status").toString() == "online"},
                {"local", name == home},
            });
        }
    }

    // What /cluster/resources says about the kept nodes, and their guests.
    QHash<QString, QJsonObject> load;
    QHash<QString, QList<int>> guests;  // vms, vms running, containers, containers running
    for (const auto &value : resources) {
        const QJsonObject r = value.toObject();
        const QString type = r.value("type").toString(), node = r.value("node").toString();
        if (!kept.contains(node))
            continue;
        if (type == "node") {
            load.insert(node, r);
        } else if ((type == "qemu" || type == "lxc") && r.value("template").toInt() != 1) {
            QList<int> &c = guests[node];
            if (c.isEmpty())
                c = {0, 0, 0, 0};
            const int base = type == "qemu" ? 0 : 2;
            ++c[base];
            c[base + 1] += r.value("status").toString() == "running";
        }
    }

    std::sort(members.begin(), members.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return a.value("name").toString() < b.value("name").toString();
    });

    s.nodes = QJsonArray();
    for (QJsonObject n : members) {
        const QString name = n.value("name").toString();
        const QJsonObject r = load.value(name);
        const bool online = n.value("online").toBool();
        // The node this window reads has fresher numbers of its own.
        const bool local = name == s.node;
        n.insert("shown", local);
        const QJsonObject more = details.value(name).toObject();
        const QList<int> g = guests.value(name, {0, 0, 0, 0});
        const double cpu = local && s.cpu >= 0 ? s.cpu : online ? number(r.value("cpu")) : -1;
        n.insert("cpuPercent", cpu >= 0 ? round1(cpu * 100) : -1);
        n.insert("cpus", local && s.cpus > 0 ? s.cpus : int(number(r.value("maxcpu"), 0)));
        n.insert("memUsed", double(local && s.memTotal > 0 ? s.memUsed : online ? bytes(r.value("mem")) : 0));
        n.insert("memTotal", double(local && s.memTotal > 0 ? s.memTotal : bytes(r.value("maxmem"))));
        n.insert("uptime", local ? double(s.uptime) : online ? number(r.value("uptime"), 0) : 0);
        n.insert("vms", g[0]);
        n.insert("vmsRunning", g[1]);
        n.insert("containers", g[2]);
        n.insert("containersRunning", g[3]);
        n.insert("cpuModel", local ? s.cpuModel : more.value("cpuModel").toString());
        n.insert("pveVersion", local ? s.pveVersion : more.value("pveVersion").toString());
        n.insert("hardware", local ? s.hardware : more.value("hardware").toString());
        s.nodes.append(n);
    }
}

QString Parse::hardwareName(const QHash<QString, QString> &dmi) {
    // Mini PCs often leave the fields at the firmware's placeholders.
    static const QRegularExpression placeholder(
        R"(^(|default string|to be filled.*|system (product name|manufacturer|version)|o\.?e\.?m\.?|not (applicable|specified)|none|unknown|n/a|x\.x)$)",
        QRegularExpression::CaseInsensitiveOption);
    auto field = [&](const char *key) {
        const QString v = dmi.value(key).simplified();
        return placeholder.match(v).hasMatch() ? QString() : v;
    };
    // "Micro-Star International Co., Ltd." reads as "Micro-Star International".
    auto maker = [](QString v) {
        static const QRegularExpression suffix(
            R"([,.]?\s+(co\.?,?\s*ltd\.?|corporation|corp\.?|inc\.?|ltd\.?|limited|gmbh|technology co.*|computer inc\.?)$)",
            QRegularExpression::CaseInsensitiveOption);
        for (int i = 0; i < 3; ++i)
            v.remove(suffix);
        return v.trimmed();
    };
    QString vendor = maker(field("sys_vendor")), product = field("product_name");
    if (product.isEmpty()) {
        vendor = maker(field("board_vendor"));
        product = field("board_name");
    }
    if (product.isEmpty())
        return {};
    if (vendor.isEmpty() || product.startsWith(vendor, Qt::CaseInsensitive))
        return product;
    return vendor + " " + product;
}

QMap<QString, QString> Parse::apcToNut(const QMap<QString, QString> &apc) {
    // apcupsd writes "100.0 Percent", "45.0 Minutes", "230.0 Volts".
    auto lead = [&](const QString &key) {
        const auto m = QRegularExpression(R"(^\s*(-?[0-9.]+))").match(apc.value(key));
        return m.hasMatch() ? m.captured(1) : QString();
    };
    static const QHash<QString, QString> flags{
        {"ONLINE", "OL"}, {"ONBATT", "OB"}, {"LOWBATT", "LB"}, {"REPLACEBATT", "RB"},
        {"OVERLOAD", "OVER"}, {"CAL", "CAL"}, {"TRIM", "TRIM"}, {"BOOST", "BOOST"}, {"COMMLOST", "COMMLOST"}};
    QStringList status;
    for (const auto &word : apc.value("STATUS").split(' ', Qt::SkipEmptyParts))
        if (flags.contains(word))
            status << flags.value(word);
    QMap<QString, QString> nut;
    auto put = [&](const char *key, const QString &value) {
        if (!value.isEmpty())
            nut.insert(key, value);
    };
    put("ups.status", status.join(' '));
    put("battery.charge", lead("BCHARGE"));
    const QString minutes = lead("TIMELEFT");
    put("battery.runtime", minutes.isEmpty() ? QString() : QString::number(qRound(minutes.toDouble() * 60)));
    put("ups.load", lead("LOADPCT"));
    put("input.voltage", lead("LINEV"));
    put("output.voltage", lead("OUTPUTV"));
    put("battery.voltage", lead("BATTV"));
    put("input.frequency", lead("LINEFREQ"));
    put("ups.temperature", lead("ITEMP"));
    put("ups.realpower.nominal", lead("NOMPOWER"));
    put("device.model", apc.value("MODEL"));
    put("battery.date", apc.value("BATTDATE"));
    put("ups.test.result", apc.value("SELFTEST"));
    return nut;
}

QJsonObject Parse::ups(const QString &name, const QString &source, const QMap<QString, QString> &vars) {
    auto number = [&](const QString &key) {
        bool ok = false;
        const double d = vars.value(key).toDouble(&ok);
        return ok ? d : -1.0;
    };
    const QStringList status = vars.value("ups.status").split(' ', Qt::SkipEmptyParts);
    QString model = vars.value("device.model", vars.value("ups.model")).trimmed();
    const QString maker = vars.value("device.mfr", vars.value("ups.mfr")).trimmed();
    if (!maker.isEmpty() && !model.startsWith(maker, Qt::CaseInsensitive))
        model = (maker + " " + model).trimmed();

    // Watts drawn: measured when the UPS reports it, else its load share of
    // the nominal power.
    const double load = number("ups.load");
    double watts = number("ups.realpower");
    if (watts < 0 && load >= 0 && number("ups.realpower.nominal") > 0)
        watts = load / 100.0 * number("ups.realpower.nominal");

    QJsonObject raw;
    for (auto it = vars.begin(); it != vars.end(); ++it)
        raw.insert(it.key(), it.value());
    return QJsonObject{
        {"name", name},
        {"source", source},
        {"model", model},
        {"status", QJsonArray::fromStringList(status)},
        {"onBattery", status.contains("OB")},
        {"lowBattery", status.contains("LB")},
        {"charging", status.contains("CHRG")},
        {"replaceBattery", status.contains("RB")},
        {"overload", status.contains("OVER")},
        {"commLost", status.contains("COMMLOST") || status.isEmpty()},
        {"charge", number("battery.charge")},
        {"runtime", number("battery.runtime")},
        {"load", load},
        {"watts", watts >= 0 ? round1(watts) : -1},
        {"inputVoltage", number("input.voltage")},
        {"outputVoltage", number("output.voltage")},
        {"batteryVoltage", number("battery.voltage")},
        {"temperature", number("ups.temperature")},
        {"vars", raw},
    };
}

void Parse::agent(Snapshot &s, const QByteArray &output) {
    QMap<QString, QMap<QString, QString>> nutUps;  // by UPS name, in name order
    QMap<QString, QString> apc;
    QJsonArray temps, fans, services;
    QMap<QString, QJsonObject> cards;  // by drm card, in card order
    QList<QJsonObject> nvidia;
    QList<QJsonObject> failed, running;
    QHash<QString, QString> dmi;

    // The script prints one hwmon device after another but not which, so a
    // new device starts when the chip name changes or a label repeats (two
    // NVMe drives are both "nvme", each with its own "Composite").
    int device = -1;
    QString deviceChip;
    QSet<QString> deviceLabels;

    // The output is walked line by line, never split whole, and each kind
    // of line is kept only up to its limit; the real script prints a few
    // hundred lines.
    int lineCount = 0, upsVars = 0;
    for (qsizetype from = 0; from < output.size() && lineCount < kMaxAgentLines;) {
        qsizetype to = output.indexOf('\n', from);
        if (to < 0)
            to = output.size();
        const QByteArray raw = output.mid(from, std::min<qsizetype>(to - from, kMaxAgentLineBytes));
        from = to + 1;
        if (raw.isEmpty())
            continue;
        ++lineCount;
        const QStringList f = QString::fromUtf8(raw).split('\t');
        const QString kind = f.value(0);
        if (kind == "host" && f.size() >= 2) {
            s.hostname = f[1].trimmed();
        } else if (kind == "dmi" && f.size() >= 2 && dmi.size() < 16) {
            dmi.insert(f[1], f.mid(2).join('\t'));
        } else if (kind == "temp" && f.size() >= 4 && temps.size() < kMaxSensors) {
            if (f[1] != deviceChip || deviceLabels.contains(f[2])) {
                ++device;
                deviceChip = f[1];
                deviceLabels.clear();
            }
            deviceLabels.insert(f[2]);
            const double c = f[3].toDouble() / 1000.0;
            // Unsupported or unconnected sensors report nonsense like -0.2,
            // -273, or 255 °C; nothing in a running server is at 0 °C.
            if (c > 0.5 && c < 150)
                temps.append(QJsonObject{{"chip", f[1]}, {"label", f[2]}, {"celsius", round1(c)}, {"device", device}});
        } else if (kind == "fan" && f.size() >= 4 && fans.size() < kMaxSensors) {
            const int rpm = f[3].toInt();
            fans.append(QJsonObject{{"chip", f[1]}, {"label", f[2]}, {"rpm", rpm}});
        } else if (kind == "gpu" && f.size() >= 4 && (cards.contains(f[1]) || cards.size() < kMaxGpus) && cards.value(f[1]).size() < 16) {
            QJsonObject &card = cards[f[1]];
            card.insert("card", f[1]);
            card.insert(f[2], f.mid(3).join('\t').trimmed());
        } else if (kind == "nvidia" && f.size() >= 7 && nvidia.size() < kMaxGpus) {
            const auto value = [&](int i) { bool ok; double d = f[i].trimmed().toDouble(&ok); return ok ? d : -1; };
            nvidia.append(QJsonObject{
                {"card", "nvidia" + f[1].trimmed()}, {"name", f[2].trimmed()}, {"driver", "nvidia"},
                {"busy", value(3)}, {"vramUsed", value(4) * 1048576}, {"vramTotal", value(5) * 1048576},
                {"temp", value(6)}, {"freq", -1}, {"freqMax", -1}, {"passthrough", false},
            });
        } else if (kind == "ups" && f.size() >= 4 && (nutUps.contains(f[1]) || nutUps.size() < kMaxUpses) && upsVars++ < kMaxUpsVars) {
            nutUps[f[1]].insert(f[2].trimmed(), f.mid(3).join('\t').trimmed());
        } else if (kind == "apc" && f.size() >= 3 && apc.size() < kMaxUpsVars) {
            apc.insert(f[1].trimmed(), f.mid(2).join('\t').trimmed());
        } else if (kind == "svc" && f.size() >= 3 && failed.size() + running.size() < kMaxServices) {
            const QJsonObject svc{{"state", f[1]}, {"unit", f[2]}, {"description", f.value(3).trimmed()}};
            (f[1] == "failed" ? failed : running).append(svc);
        }
    }

    // The CPU temperature: the package sensor of whichever driver the CPU
    // uses, the ACPI zone only when nothing better exists.
    auto find = [&](const QString &chip, const QString &label) -> int {
        for (int i = 0; i < temps.size(); ++i) {
            const QJsonObject t = temps[i].toObject();
            if (t.value("chip").toString() == chip && (label.isEmpty() || t.value("label").toString() == label))
                return i;
        }
        return -1;
    };
    const QList<QPair<QString, QString>> preferred{
        {"k10temp", "Tdie"}, {"k10temp", "Tctl"}, {"zenpower", "Tdie"}, {"zenpower", "Tctl"},
        {"coretemp", "Package id 0"}, {"coretemp", ""}, {"cpu_thermal", ""}, {"acpitz", ""}};
    s.cpuTemp = -1;
    for (const auto &[chip, label] : preferred) {
        const int i = find(chip, label);
        if (i >= 0) {
            const QJsonObject t = temps[i].toObject();
            s.cpuTemp = t.value("celsius").toDouble();
            s.cpuTempSensor = chip + (t.value("label").toString().isEmpty() ? "" : " " + t.value("label").toString());
            break;
        }
    }

    s.sensorGroups = groupSensors(temps);

    QJsonArray gpus;
    for (const QJsonObject &c : cards) {
        // Only real PCI graphics, not the boot framebuffer.
        if (c.value("slot").toString().isEmpty())
            continue;
        const QString driver = c.value("driver").toString();
        const auto value = [&](const char *key) { bool ok; double d = c.value(key).toString().toDouble(&ok); return ok ? d : -1; };
        double temp = -1;
        if (driver == "amdgpu" || driver == "radeon" || driver == "nouveau") {
            const int i = find(driver, "edge") >= 0 ? find(driver, "edge") : find(driver, "");
            if (i >= 0)
                temp = temps[i].toObject().value("celsius").toDouble();
        }
        gpus.append(QJsonObject{
            {"card", c.value("card")}, {"name", shortGpuName(c.value("name").toString())}, {"driver", driver},
            {"busy", value("busy")}, {"vramUsed", value("vram_used")}, {"vramTotal", value("vram_total")},
            {"temp", temp}, {"freq", value("freq")}, {"freqMax", value("freq_max")},
            // Handed to a VM, so the host can't see how busy it is.
            {"passthrough", driver == "vfio-pci"},
        });
    }
    for (const auto &n : nvidia)
        gpus.append(n);

    auto byUnit = [](const QJsonObject &a, const QJsonObject &b) {
        return a.value("unit").toString() < b.value("unit").toString();
    };
    std::sort(failed.begin(), failed.end(), byUnit);
    std::sort(running.begin(), running.end(), byUnit);
    for (const auto &svc : failed)
        services.append(svc);
    for (const auto &svc : running)
        services.append(svc);

    QJsonArray upses;
    for (auto it = nutUps.begin(); it != nutUps.end(); ++it)
        upses.append(ups(it.key(), "nut", it.value()));
    if (!apc.isEmpty())
        upses.append(ups(apc.value("UPSNAME", "apcupsd"), "apcupsd", apcToNut(apc)));
    // A UPS daemon runs but the script sent no UPS lines: it is older than
    // UPS support (or the daemon refused), so the setup block needs a re-run.
    bool upsDaemon = false;
    for (const auto &svc : running) {
        const QString unit = svc.value("unit").toString();
        upsDaemon = upsDaemon || unit.startsWith("nut-server") || unit.startsWith("apcupsd");
    }
    s.upses = upses;
    s.upsOutdated = upsDaemon && upses.isEmpty();

    s.hardware = hardwareName(dmi);
    s.agentOutdated = !s.hostname.isEmpty() && dmi.isEmpty();
    // The cluster list is built from the API first; the local node learns
    // its model only now, from the script.
    for (int i = 0; i < s.nodes.size(); ++i) {
        QJsonObject n = s.nodes[i].toObject();
        if (n.value("shown").toBool() && !s.hardware.isEmpty()) {
            n.insert("hardware", s.hardware);
            s.nodes[i] = n;
        }
    }
    s.temps = temps;
    s.fans = fans;
    s.gpus = gpus;
    s.services = services;
    s.agentOk = !s.hostname.isEmpty();
    if (!s.agentOk && s.agentError.isEmpty())
        s.agentError = "The stats script sent nothing usable";
}

Health evaluate(const Snapshot &s) {
    Health h;
    if (!s.configured) {
        h.level = "setup";
        h.reasons.append(QJsonObject{{"code", "setup"}, {"level", "setup"}});
        return h;
    }
    if (!s.online) {
        h.level = "down";
        h.reasons.append(QJsonObject{{"code", s.errorCode.isEmpty() ? "unreachable" : s.errorCode}, {"level", "down"}});
        return h;
    }

    int worst = 0;  // 0 ok, 1 busy, 2 critical
    auto check = [&](const QString &code, double value, double busy, double critical, const QString &name = {}) {
        if (value < busy)
            return;
        const int level = value >= critical ? 2 : 1;
        worst = std::max(worst, level);
        QJsonObject reason{{"code", code}, {"level", level == 2 ? "critical" : "busy"}, {"value", round1(value)}};
        if (!name.isEmpty())
            reason.insert("name", name);
        h.reasons.append(reason);
    };
    if (s.cpu >= 0)
        check("cpu", s.cpu * 100, 75, 90);
    if (s.memTotal > 0)
        check("memory", double(s.memUsed) / s.memTotal * 100, 85, 92);
    if (s.cpuTemp >= 0)
        check("temperature", s.cpuTemp, 75, 85);
    for (const auto &g : s.gpus) {
        const double t = g.toObject().value("temp").toDouble(-1);
        if (t >= 0)
            check("gpuTemperature", t, 80, 90, g.toObject().value("name").toString());
    }
    if (s.rootTotal > 0)
        check("storage", double(s.rootUsed) / s.rootTotal * 100, 85, 95, "/");
    for (const auto &value : withoutRootDuplicates(s)) {
        const QJsonObject st = value.toObject();
        if (st.value("active").toBool() && st.value("total").toDouble() > 0)
            check("storage", st.value("used").toDouble() / st.value("total").toDouble() * 100, 85, 95,
                  st.value("name").toString());
    }
    // In a cluster: a node that dropped out, or the quorum lost with it.
    if (!s.clusterName.isEmpty() && !s.quorate) {
        worst = 2;
        h.reasons.append(QJsonObject{{"code", "quorum"}, {"level", "critical"}, {"name", s.clusterName}});
    }
    for (const auto &value : s.nodes) {
        const QJsonObject n = value.toObject();
        if (!n.value("online").toBool()) {
            worst = std::max(worst, 1);
            h.reasons.append(QJsonObject{{"code", "node"}, {"level", "busy"}, {"name", n.value("name").toString()}});
        }
    }
    // A UPS on battery means the power is out: worth seeing at once, and
    // critical once it runs low.
    for (const auto &value : s.upses) {
        const QJsonObject u = value.toObject();
        const QString name = u.value("name").toString();
        const double charge = u.value("charge").toDouble(-1);
        auto add = [&](const char *code, int level, double v = -1) {
            worst = std::max(worst, level);
            QJsonObject reason{{"code", code}, {"level", level == 2 ? "critical" : "busy"}, {"name", name}};
            if (v >= 0)
                reason.insert("value", round1(v));
            h.reasons.append(reason);
        };
        if (u.value("lowBattery").toBool() || (u.value("onBattery").toBool() && charge >= 0 && charge < 30))
            add("upsLow", 2, charge);
        else if (u.value("onBattery").toBool())
            add("upsBattery", 1, charge);
        if (u.value("overload").toBool())
            add("upsOverload", 2, u.value("load").toDouble(-1));
        if (u.value("replaceBattery").toBool())
            add("upsReplace", 1);
    }
    int failed = 0;
    for (const auto &svc : s.services)
        failed += svc.toObject().value("state").toString() == "failed";
    if (failed > 0) {
        worst = std::max(worst, 1);
        h.reasons.append(QJsonObject{{"code", "services"}, {"level", "busy"}, {"value", failed}});
    }
    if (s.agentConfigured && !s.agentOk) {
        worst = std::max(worst, 1);
        h.reasons.append(QJsonObject{{"code", "agent"}, {"level", "busy"}});
    }
    h.level = worst == 2 ? "critical" : worst == 1 ? "busy" : "ok";
    return h;
}

QJsonObject toJson(const Snapshot &s) {
    int vmsRunning = 0, vms = 0, ctsRunning = 0, cts = 0, failed = 0;
    for (const auto &value : s.guests) {
        const QJsonObject g = value.toObject();
        const bool running = g.value("status").toString() == "running";
        if (g.value("type").toString() == "qemu") {
            ++vms;
            vmsRunning += running;
        } else {
            ++cts;
            ctsRunning += running;
        }
    }
    for (const auto &svc : s.services)
        failed += svc.toObject().value("state").toString() == "failed";

    const Health health = evaluate(s);
    QJsonObject gpu;
    for (const auto &g : s.gpus)
        if (!g.toObject().value("passthrough").toBool()) {
            gpu = g.toObject();
            break;
        }
    if (gpu.isEmpty() && !s.gpus.isEmpty())
        gpu = s.gpus.first().toObject();

    return QJsonObject{
        {"configured", s.configured},
        {"online", s.online},
        {"errorCode", s.errorCode},
        {"error", s.error},
        {"fetchedAt", double(s.fetchedAt)},
        {"node", s.node},
        {"homeNode", s.homeNode.isEmpty() ? s.node : s.homeNode},
        {"hostname", s.hostname},
        {"pveVersion", s.pveVersion},
        {"kernel", s.kernel},
        {"uptime", double(s.uptime)},
        {"cpuPercent", s.cpu >= 0 ? round1(s.cpu * 100) : -1},
        {"cpus", s.cpus},
        {"cpuModel", s.cpuModel},
        {"cpuTemp", s.cpuTemp},
        {"cpuTempSensor", s.cpuTempSensor},
        {"load", QJsonArray{s.load[0], s.load[1], s.load[2]}},
        {"iowaitPercent", s.iowait >= 0 ? round1(s.iowait * 100) : -1},
        {"memUsed", double(s.memUsed)},
        {"memTotal", double(s.memTotal)},
        {"swapUsed", double(s.swapUsed)},
        {"swapTotal", double(s.swapTotal)},
        {"rootUsed", double(s.rootUsed)},
        {"rootTotal", double(s.rootTotal)},
        {"netIn", s.netIn},
        {"netOut", s.netOut},
        {"history", s.history},
        {"guests", s.guests},
        {"storages", withoutRootDuplicates(s)},
        {"vmsRunning", vmsRunning},
        {"vms", vms},
        {"containersRunning", ctsRunning},
        {"containers", cts},
        {"agentConfigured", s.agentConfigured},
        {"agentOk", s.agentOk},
        {"agentError", s.agentError},
        {"temps", s.temps},
        {"sensorGroups", s.sensorGroups},
        {"fans", s.fans},
        {"gpus", s.gpus},
        {"gpu", gpu},
        {"services", s.services},
        {"failedServices", failed},
        {"hardware", s.hardware},
        {"agentOutdated", s.agentOutdated},
        {"upses", s.upses},
        {"ups", s.upses.isEmpty() ? QJsonValue() : s.upses.first()},
        {"upsOutdated", s.upsOutdated},
        {"cluster", s.clusterName.isEmpty() ? QJsonValue() : QJsonValue(QJsonObject{
                                                  {"name", s.clusterName}, {"quorate", s.quorate}})},
        {"nodes", s.nodes},
        {"nodesTotal", std::max(s.nodesTotal, int(s.nodes.size()))},
        {"guestsTotal", std::max(s.guestsTotal, int(s.guests.size()))},
        {"health", QJsonObject{{"level", health.level}, {"reasons", health.reasons}}},
    };
}
