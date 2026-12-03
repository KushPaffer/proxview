import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1240
    height: 920
    minimumWidth: 480
    minimumHeight: 360
    visible: true
    title: "ProxView"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property var d: backend.data
    readonly property bool hasData: d.fetchedAt !== undefined
    readonly property var health: hasData ? d.health : ({ level: "setup", reasons: [] })
    readonly property color danger: "#ff6b6b"
    readonly property color warn: "#f5a524"
    readonly property color good: "#4cd07d"
    readonly property var gpu: hasData && d.gpu ? d.gpu : ({})
    readonly property var guests: hasData ? d.guests.filter(g => !win.runningOnly || g.status === "running") : []
    readonly property int failedServices: hasData ? d.failedServices : 0
    readonly property var upses: hasData && d.agentOk && d.upses ? d.upses : []

    property bool helpVisible: false
    property bool settingsOpen: !backend.configured
    property bool runningOnly: false
    property int detailsUps: -1   // which UPS's details are open, -1 none
    property string pendingNode: ""   // a node clicked in the cluster strip, until it is shown
    readonly property var shownNode: hasData ? (d.nodes || []).find(n => n.shown) || ({}) : ({})
    readonly property bool pickedNode: hasData && d.node !== d.homeNode

    // A pick that was dropped mid-fetch never emits, so the next snapshot
    // is the picked node, or the address's own when it couldn't be read.
    Connections {
        target: backend
        function onUpdated() { win.pendingNode = "" }
    }

    function pickNode(name) {
        pendingNode = name === d.node ? "" : name
        backend.selectNode(name)
    }

    // Numbers follow the Omarchy language's separators; reading
    // translator.language makes bindings re-render when it changes.
    function num(value, decimals) {
        return (translator.language, Number(value).toLocaleString(Qt.locale(), 'f', decimals))
    }
    // Values stay °C everywhere else; only the display converts.
    function temp(celsius, decimals) {
        return num(backend.fahrenheit ? celsius * 9 / 5 + 32 : celsius, decimals) + (backend.fahrenheit ? " °F" : " °C")
    }
    function bytes(b) {
        const units = ["B", "KiB", "MiB", "GiB", "TiB"]
        let i = 0
        while (b >= 1024 && i < units.length - 1) { b /= 1024; ++i }
        return num(b, b >= 100 || i === 0 ? 0 : 1) + " " + units[i]
    }
    function rate(bps) {
        if (bps < 0)
            return "–"
        const units = ["B/s", "KB/s", "MB/s", "GB/s"]
        let i = 0
        while (bps >= 1000 && i < units.length - 1) { bps /= 1000; ++i }
        return num(bps, bps >= 100 || i === 0 ? 0 : 1) + " " + units[i]
    }
    function duration(seconds) {
        const days = Math.floor(seconds / 86400), h = Math.floor(seconds % 86400 / 3600), m = Math.floor(seconds % 3600 / 60)
        if (days > 0)
            return qsTr("%1 d %2 h").arg(num(days, 0)).arg(num(h, 0))
        if (h > 0)
            return qsTr("%1 h %2 min").arg(num(h, 0)).arg(num(m, 0))
        return qsTr("%1 min").arg(num(m, 0))
    }
    function levelOf(codes) {
        let level = "ok"
        for (const r of health.reasons)
            if (codes.indexOf(r.code) >= 0)
                level = r.level === "critical" || level === "critical" ? "critical" : "busy"
        return level
    }
    function levelText(level) {
        if (level === "ok") return qsTr("Online")
        if (level === "busy") return qsTr("Under load")
        if (level === "critical") return qsTr("Critical")
        if (level === "down") return qsTr("Offline")
        return qsTr("Not set up")
    }
    function levelColor(level) {
        return level === "ok" ? good : level === "busy" ? warn : level === "setup" ? "#8a8a93" : danger
    }
    // Sensor groups stay open across refreshes, which rebuild the list.
    property var expandedSensors: ({})
    function sensorKey(g) { return g.kind + ":" + g.number + ":" + g.chip }
    function toggleSensor(key) {
        const next = Object.assign({}, expandedSensors)
        next[key] = !next[key]
        expandedSensors = next
    }
    function sensorName(g) {
        const names = {
            cpu: qsTr("CPU"), gpu: qsTr("Graphics"), nvme: qsTr("NVMe SSD"), disk: qsTr("Hard disk"),
            ram: qsTr("Memory module"), network: qsTr("Network card"), wifi: qsTr("Wi-Fi"), board: qsTr("Mainboard")
        }
        const base = names[g.kind] || g.chip
        return g.count > 1 ? base + " " + num(g.number, 0) : base
    }
    function reasonText(r) {
        switch (r.code) {
        case "cpu": return qsTr("CPU at %1 %").arg(num(r.value, 0))
        case "memory": return qsTr("Memory at %1 %").arg(num(r.value, 0))
        case "temperature": return qsTr("CPU at %1").arg(temp(r.value, 0))
        case "gpuTemperature": return qsTr("Graphics at %1").arg(temp(r.value, 0))
        case "storage": return qsTr("%1 is %2 % full").arg(r.name).arg(num(r.value, 0))
        case "services": return qsTr("%n service(s) failed", "", r.value)
        case "agent": return qsTr("Sensors unavailable over SSH")
        case "auth": return qsTr("API token rejected")
        case "permission": return qsTr("The token lacks permission")
        case "certificate": return qsTr("The certificate changed")
        case "setup": return qsTr("Not set up")
        case "node": return qsTr("Node %1 is offline").arg(r.name)
        case "quorum": return qsTr("Cluster %1 has lost quorum").arg(r.name)
        case "upsBattery": return r.value !== undefined ? qsTr("Power cut: UPS on battery, %1 %").arg(num(r.value, 0))
                                                        : qsTr("Power cut: UPS on battery")
        case "upsLow": return qsTr("UPS battery low")
        case "upsOverload": return qsTr("UPS overloaded")
        case "upsReplace": return qsTr("Replace the UPS battery")
        }
        return qsTr("Server unreachable")
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut {
        sequence: "Esc"; context: Qt.ApplicationShortcut
        enabled: win.helpVisible || win.detailsUps >= 0 || (win.settingsOpen && backend.configured)
        onActivated: win.helpVisible ? win.helpVisible = false
                   : win.detailsUps >= 0 ? win.detailsUps = -1 : win.settingsOpen = false
    }
    Shortcut {
        sequence: "U"; context: Qt.ApplicationShortcut; enabled: !win.settingsOpen && win.upses.length > 0
        onActivated: win.detailsUps = win.detailsUps >= 0 ? -1 : 0
    }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.settingsOpen; onActivated: Qt.quit() }
    Shortcut { sequences: ["Space", "R"]; context: Qt.ApplicationShortcut; enabled: !win.settingsOpen; onActivated: backend.refresh() }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; enabled: !win.settingsOpen; onActivated: win.settingsOpen = true }
    Shortcut { sequence: "G"; context: Qt.ApplicationShortcut; enabled: !win.settingsOpen; onActivated: win.runningOnly = !win.runningOnly }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // When the window is smaller than the layout needs (a tiled window
        // on a small screen), the page scrolls both ways instead of cutting
        // the panels off.
        Flickable {
            id: page
            anchors.fill: parent
            contentWidth: Math.max(width, 1000)
            contentHeight: Math.max(height, 700)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: page.contentHeight > page.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
            ScrollBar.horizontal: ScrollBar { policy: page.contentWidth > page.width ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }

        ColumnLayout {
            x: 18
            y: 18
            width: page.contentWidth - 36
            height: page.contentHeight - 36
            spacing: 14

            // Header
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                ServerIcon {
                    width: 20; height: 20
                    color: "#f2f2f2"
                    light: win.levelColor(win.health.level)
                }
                Text {
                    text: "ProxView"
                    color: "#f2f2f2"
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                }
                Text {
                    text: win.hasData && d.node ? d.node + " · " + (win.pickedNode && win.shownNode.ip ? win.shownNode.ip : backend.host) : backend.host
                    color: "#5d5d66"
                    font.pixelSize: 13
                    Layout.alignment: Qt.AlignBaseline
                }
                Rectangle {
                    visible: backend.configured
                    Layout.preferredHeight: 24
                    Layout.preferredWidth: pillRow.implicitWidth + 20
                    radius: Math.min(12, theme.radius)
                    color: Qt.rgba(win.levelColor(win.health.level).r, win.levelColor(win.health.level).g,
                                   win.levelColor(win.health.level).b, 0.14)
                    Row {
                        id: pillRow
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle {
                            width: 7; height: 7; radius: 3.5
                            anchors.verticalCenter: parent.verticalCenter
                            color: win.levelColor(win.health.level)
                        }
                        Text {
                            // A power cut names itself rather than "under load".
                            text: !win.hasData ? qsTr("Connecting…")
                                : win.levelOf(["upsBattery", "upsLow"]) !== "ok" && win.levelOf(["cpu", "memory", "temperature", "gpuTemperature", "storage", "node", "quorum", "services", "agent"]) === "ok"
                                  ? qsTr("Power cut") : win.levelText(win.health.level)
                            color: win.levelColor(win.health.level)
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                    }
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: win.hasData && d.online
                    text: qsTr("PVE %1 · Kernel %2 · up %3").arg(d.pveVersion || "–").arg(d.kernel || "–")
                              .arg(win.duration(d.uptime || 0))
                    color: "#6f6f78"
                    font.pixelSize: 12
                }
                BusyIndicator {
                    running: backend.loading
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    opacity: running ? 1 : 0
                }
                ToolButton {
                    text: qsTr("Settings")
                    visible: backend.configured && !win.settingsOpen
                    onClicked: win.settingsOpen = true
                }
                ToolButton {
                    text: "?"
                    onClicked: win.helpVisible = !win.helpVisible
                }
            }

            // Why it isn't green, in a line.
            Rectangle {
                visible: !win.settingsOpen && win.hasData && d.online && win.health.reasons.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                radius: Math.min(6, theme.radius)
                color: Qt.rgba(win.levelColor(win.health.level).r, win.levelColor(win.health.level).g,
                               win.levelColor(win.health.level).b, 0.10)
                Text {
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: 14; rightMargin: 14 }
                    text: win.health.reasons.map(r => win.reasonText(r)).join("  ·  ")
                    color: win.levelColor(win.health.level)
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }
            }

            SetupPage {
                visible: win.settingsOpen
                Layout.fillWidth: true
                Layout.fillHeight: true
                onClose: win.settingsOpen = false
            }

            // The server can't be read: say why and what to do.
            Item {
                visible: !win.settingsOpen && (!win.hasData || !d.online)
                Layout.fillWidth: true
                Layout.fillHeight: true
                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(560, parent.width - 40)
                    spacing: 12
                    ServerIcon {
                        Layout.alignment: Qt.AlignHCenter
                        width: 56; height: 56
                        color: win.hasData ? win.danger : "#3a3a42"
                    }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: win.hasData ? win.reasonText(win.health.reasons[0] || {}) : qsTr("Connecting…")
                        color: "#f2f2f2"
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: win.hasData
                        text: d.error || ""
                        color: "#8a8a93"
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                    }
                    RowLayout {
                        visible: win.hasData
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 10
                        Button { text: qsTr("Try again"); highlighted: true; onClicked: backend.refresh() }
                        Button { text: qsTr("Settings"); flat: true; onClicked: win.settingsOpen = true }
                    }
                }
            }

            // Dashboard
            GridLayout {
                visible: !win.settingsOpen && win.hasData && d.online
                Layout.fillWidth: true
                Layout.preferredHeight: 124
                Layout.maximumHeight: 124
                columns: 5 + win.upses.length
                columnSpacing: 10

                // Load and temperature of the same chip share one tile.
                StatTile {
                    Layout.fillWidth: true; Layout.preferredHeight: 124; Layout.preferredWidth: 1
                    label: qsTr("CPU")
                    value: num(d.cpuPercent, 0) + " %" + (d.cpuTemp >= 0 ? "  /  " + temp(d.cpuTemp, 0) : "")
                    detail: qsTr("%n thread(s)", "", d.cpus || 0) + " · " + d.cpuModel
                    history: d.history ? d.history.cpu : []
                    state_: win.levelOf(["cpu", "temperature"])
                }
                StatTile {
                    Layout.fillWidth: true; Layout.preferredHeight: 124; Layout.preferredWidth: 1
                    label: qsTr("Memory")
                    value: win.bytes(d.memUsed)
                    detail: qsTr("of %1 · %2 %").arg(win.bytes(d.memTotal)).arg(num(d.memTotal > 0 ? d.memUsed / d.memTotal * 100 : 0, 0))
                    history: d.history ? d.history.memory : []
                    state_: win.levelOf(["memory"])
                }
                StatTile {
                    Layout.fillWidth: true; Layout.preferredHeight: 124; Layout.preferredWidth: 1
                    label: qsTr("Graphics")
                    value: gpu.passthrough ? qsTr("In a VM")
                         : gpu.busy >= 0 ? num(gpu.busy, 0) + " %"
                         : gpu.freq >= 0 ? qsTr("%1 MHz").arg(num(gpu.freq, 0)) : "–"
                    detail: {
                        if (gpu.card === undefined)
                            return d.agentConfigured ? (d.agentOk ? qsTr("No graphics found") : (d.agentError || "")) : qsTr("Needs the SSH key")
                        const parts = []
                        if (gpu.temp >= 0) parts.push(temp(gpu.temp, 0))
                        if (gpu.vramTotal > 0) parts.push(qsTr("VRAM %1 / %2").arg(win.bytes(gpu.vramUsed)).arg(win.bytes(gpu.vramTotal)))
                        if (gpu.busy < 0 && gpu.freqMax > 0) parts.push(qsTr("max %1 MHz").arg(num(gpu.freqMax, 0)))
                        parts.push(gpu.name || gpu.driver)
                        return parts.join(" · ")
                    }
                    level: gpu.passthrough ? -1 : gpu.busy >= 0 ? gpu.busy / 100 : gpu.freqMax > 0 ? gpu.freq / gpu.freqMax : -1
                    state_: win.levelOf(["gpuTemperature"])
                }
                StatTile {
                    Layout.fillWidth: true; Layout.preferredHeight: 124; Layout.preferredWidth: 1
                    label: qsTr("Load")
                    value: d.load ? num(d.load[0], 2) : "–"
                    detail: d.load ? qsTr("5 min %1 · 15 min %2 · IO wait %3 %").arg(num(d.load[1], 2)).arg(num(d.load[2], 2))
                                         .arg(num(Math.max(0, d.iowaitPercent), 1)) : ""
                    level: d.load && d.cpus > 0 ? d.load[0] / d.cpus : -1
                }
                StatTile {
                    Layout.fillWidth: true; Layout.preferredHeight: 124; Layout.preferredWidth: 1
                    label: qsTr("Network")
                    value: "↓ " + win.rate(d.netIn)
                    detail: "↑ " + win.rate(d.netOut) + " · " + qsTr("average of the last minute")
                    history: d.history ? d.history.netIn : []
                    maximum: 1
                }
                // Each UPS: charge, mains or battery, runtime, draw; a click
                // (or U) shows everything else it reports.
                // Over the count, so a poll's fresh array updates the tile
                        // instead of rebuilding it (the bar would grow from zero).
                Repeater {
                    model: win.upses.length
                    delegate: StatTile {
                        required property int index
                        readonly property var modelData: win.upses[index] || ({})
                        readonly property bool low: modelData.lowBattery || (modelData.onBattery && modelData.charge >= 0 && modelData.charge < 30)
                        Layout.fillWidth: true; Layout.preferredHeight: 124; Layout.preferredWidth: 1
                        label: win.upses.length > 1 ? qsTr("UPS %1").arg(modelData.name) : qsTr("UPS")
                        value: modelData.charge >= 0 ? num(modelData.charge, 0) + " %" : "–"
                        detail: {
                            const parts = [modelData.commLost ? qsTr("No connection") : low ? qsTr("Battery low")
                                         : modelData.onBattery ? qsTr("On battery") : modelData.charging ? qsTr("Charging") : qsTr("On mains")]
                            if (modelData.runtime >= 0) parts.push(win.duration(modelData.runtime))
                            if (modelData.watts >= 0) parts.push(qsTr("%1 W").arg(num(modelData.watts, 0)))
                            else if (modelData.load >= 0) parts.push(qsTr("load %1 %").arg(num(modelData.load, 0)))
                            if (modelData.replaceBattery) parts.push(qsTr("Replace battery"))
                            return parts.join(" · ")
                        }
                        level: modelData.charge >= 0 ? modelData.charge / 100 : -1
                        state_: low || modelData.overload ? "critical" : modelData.onBattery || modelData.replaceBattery ? "busy" : "ok"
                        clickable: true
                        onClicked: win.detailsUps = index
                    }
                }
            }

            // The cluster: every node side by side, a standalone server as
            // its one node.
            ColumnLayout {
                visible: !win.settingsOpen && win.hasData && d.online && (d.nodes || []).length > 0
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Text {
                        text: d.cluster ? qsTr("Cluster %1").arg(d.cluster.name) : qsTr("Standalone node")
                        color: "#8a8a93"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.2
                        font.capitalization: Font.AllUppercase
                    }
                    Text {
                        text: {
                            const nodes = d.nodes || []
                            const up = nodes.filter(n => n.online).length
                            let t = qsTr("%1 of %n node(s) online", "", nodes.length).arg(num(up, 0))
                            if (d.cluster)
                                t += " · " + (d.cluster.quorate ? qsTr("quorate") : qsTr("no quorum"))
                            // ProxView lists and polls at most 64 members.
                            if ((d.nodesTotal || 0) > nodes.length)
                                t += " · " + qsTr("%1 of %2 listed").arg(num(nodes.length, 0)).arg(num(d.nodesTotal, 0))
                            return t
                        }
                        color: d.cluster && !d.cluster.quorate ? win.danger : "#6f6f78"
                        font.pixelSize: 12
                    }
                    Text {
                        visible: (d.nodes || []).filter(n => n.online).length > 1
                        text: win.pickedNode ? qsTr("Click a node to show it · %1 is the one in the settings").arg(d.homeNode)
                                             : qsTr("Click a node to show it")
                        color: "#5d5d66"
                        font.pixelSize: 11
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        visible: d.agentOutdated === true || d.upsOutdated === true
                        text: d.upsOutdated === true ? qsTr("Run the setup block on the server again to show the UPS")
                                                     : qsTr("Run the setup block on the server again to show the machine's model")
                        color: "#6f6f78"
                        font.pixelSize: 11
                        elide: Text.ElideLeft
                        Layout.maximumWidth: 520
                    }
                }

                ListView {
                    id: nodeList
                    Layout.fillWidth: true
                    Layout.preferredHeight: 112
                    orientation: ListView.Horizontal
                    spacing: 10
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: d.nodes || []
                    // Up to three share the width; more scroll sideways.
                    readonly property real cardWidth: Math.max(300, (width - spacing * (Math.min(count, 3) - 1)) / Math.max(1, Math.min(count, 3)))
                    delegate: NodeCard {
                        required property var modelData
                        node: modelData
                        fmt: win
                        pickable: modelData.online === true && nodeList.count > 1
                        pending: win.pendingNode === modelData.name && !modelData.shown
                        onPicked: win.pickNode(modelData.name)
                        width: nodeList.cardWidth
                        height: nodeList.height
                    }
                    ScrollBar.horizontal: ScrollBar { policy: nodeList.contentWidth > nodeList.width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
                }
            }

            RowLayout {
                visible: !win.settingsOpen && win.hasData && d.online
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 12

                CardBox {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 5
                    title: qsTr("VMs and containers")
                    extras: [
                        Text {
                            text: qsTr("%1 of %2 running").arg(num((d.vmsRunning || 0) + (d.containersRunning || 0), 0))
                                      .arg(num((d.vms || 0) + (d.containers || 0), 0))
                                  // ProxView lists at most 2000 guests.
                                  + ((d.guestsTotal || 0) > (d.guests || []).length
                                     ? " · " + qsTr("%1 of %2 listed").arg(num(d.guests.length, 0)).arg(num(d.guestsTotal, 0)) : "")
                            color: "#6f6f78"
                            font.pixelSize: 12
                        },
                        ToolButton {
                            text: win.runningOnly ? qsTr("Show all") : qsTr("Only running")
                            font.pixelSize: 11
                            implicitHeight: 28
                            onClicked: win.runningOnly = !win.runningOnly
                        }
                    ]
                    ListView {
                        anchors.fill: parent
                        clip: true
                        model: win.guests
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}
                        delegate: GuestRow { fmt: win }
                        Text {
                            anchors.centerIn: parent
                            visible: parent.count === 0
                            text: qsTr("No VMs or containers")
                            color: "#5d5d66"
                            font.pixelSize: 13
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 3
                    spacing: 12

                    CardBox {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        title: qsTr("Storage")
                        Flickable {
                            anchors.fill: parent
                            clip: true
                            contentHeight: storageColumn.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}
                            ColumnLayout {
                                id: storageColumn
                                width: parent.width
                                spacing: 12
                                MeterBar {
                                    Layout.fillWidth: true
                                    label: qsTr("System disk")
                                    detail: "/"
                                    value: win.bytes(d.rootUsed) + " / " + win.bytes(d.rootTotal)
                                    level: d.rootTotal > 0 ? d.rootUsed / d.rootTotal : 0
                                }
                                MeterBar {
                                    visible: d.swapTotal > 0
                                    Layout.fillWidth: true
                                    label: qsTr("Swap")
                                    value: win.bytes(d.swapUsed) + " / " + win.bytes(d.swapTotal)
                                    level: d.swapTotal > 0 ? d.swapUsed / d.swapTotal : 0
                                }
                                // A count, not the list: every refresh brings a new
                                // list, and a list model would rebuild the bars each
                                // time. With a count they stay and only their values move.
                                Repeater {
                                    model: (d.storages || []).length
                                    delegate: MeterBar {
                                        required property int index
                                        readonly property var modelData: d.storages[index] || ({})
                                        Layout.fillWidth: true
                                        label: modelData.name
                                        detail: modelData.members
                                                ? modelData.type + " · " + qsTr("%n share(s)", "", modelData.members.length)
                                                : modelData.type + (modelData.shared ? " · " + qsTr("shared") : "")
                                                  + (modelData.active ? "" : " · " + qsTr("unavailable"))
                                        value: modelData.total > 0 ? win.bytes(modelData.used) + " / " + win.bytes(modelData.total) : "–"
                                        level: modelData.total > 0 ? modelData.used / modelData.total : 0
                                        dimmed: !modelData.active
                                        hint: modelData.members ? qsTr("One pool, mounted as: %1").arg(modelData.members.join(", ")) : ""
                                    }
                                }
                            }
                        }
                    }

                    CardBox {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        title: qsTr("Sensors")
                        Flickable {
                            anchors.fill: parent
                            clip: true
                            contentHeight: sensorColumn.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}
                            ColumnLayout {
                                id: sensorColumn
                                width: parent.width
                                spacing: 6
                                Repeater {
                                    model: d.sensorGroups || []
                                    delegate: SensorGroup {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        entry: modelData
                                        name: win.sensorName(modelData)
                                        expanded: win.expandedSensors[win.sensorKey(modelData)] === true
                                        fmt: win
                                        onToggled: win.toggleSensor(win.sensorKey(modelData))
                                    }
                                }
                                Repeater {
                                    model: d.fans || []
                                    delegate: RowLayout {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 26
                                        spacing: 8
                                        Item { Layout.preferredWidth: 14 }
                                        Text {
                                            text: qsTr("Fan") + " · " + modelData.label
                                            color: "#c8c8cf"
                                            font.pixelSize: 12
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            text: qsTr("%1 rpm").arg(num(modelData.rpm, 0))
                                            color: "#e6e6ea"
                                            font.pixelSize: 12
                                        }
                                    }
                                }
                            }
                        }
                        Text {
                            anchors.fill: parent
                            visible: !d.agentOk
                            text: d.agentConfigured ? (d.agentError || "") : qsTr("Temperatures and fans need the SSH key. Set it up under Settings.")
                            color: "#5d5d66"
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                CardBox {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 3
                    title: qsTr("Services")
                    extras: Text {
                        visible: d.agentOk === true
                        text: win.failedServices > 0 ? qsTr("%n failed", "", win.failedServices)
                                                     : qsTr("%n running", "", (d.services || []).length)
                        color: win.failedServices > 0 ? win.danger : "#6f6f78"
                        font.pixelSize: 12
                    }
                    ListView {
                        anchors.fill: parent
                        clip: true
                        visible: d.agentOk === true
                        model: d.services || []
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}
                        delegate: RowLayout {
                            required property var modelData
                            width: ListView.view.width - 10
                            height: 24
                            spacing: 8
                            Rectangle {
                                Layout.preferredWidth: 6; Layout.preferredHeight: 6; radius: 3
                                color: modelData.state === "failed" ? win.danger : win.good
                            }
                            Text {
                                text: modelData.unit.replace(/\.service$/, "")
                                color: modelData.state === "failed" ? win.danger : "#c8c8cf"
                                font.pixelSize: 12
                                Layout.preferredWidth: 150
                                elide: Text.ElideRight
                            }
                            Text {
                                text: modelData.description
                                color: "#5d5d66"
                                font.pixelSize: 11
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }
                    }
                    ColumnLayout {
                        anchors.fill: parent
                        visible: d.agentOk !== true
                        spacing: 10
                        Text {
                            Layout.fillWidth: true
                            text: d.agentConfigured ? (d.agentError || "") : qsTr("Services, temperatures, and graphics need ProxView's SSH key on the server.")
                            color: "#5d5d66"
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                        Button {
                            text: qsTr("Set up SSH")
                            onClicked: win.settingsOpen = true
                        }
                        Item { Layout.fillHeight: true }
                    }
                }
            }
        }
        }

        UpsDetails {
            anchors.fill: parent
            visible: win.detailsUps >= 0 && win.detailsUps < win.upses.length
            ups: visible ? win.upses[win.detailsUps] : ({})
            onClose: win.detailsUps = -1
        }

        HelpOverlay {
            anchors.fill: parent
            visible: win.helpVisible
            onClose: win.helpVisible = false
        }
    }
}
