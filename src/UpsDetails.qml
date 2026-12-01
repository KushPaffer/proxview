import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Everything a UPS reports, grouped and named, opened from its card with
// Details or U and closed with Esc, U, or a click outside.
Rectangle {
    id: overlay

    property var ups: ({})
    signal close()

    color: "#cc0b0b0d"

    // Known NUT variables in the user's language, in a sensible order; the
    // rest follow under their own names.
    readonly property var known: [
        { group: qsTr("Battery"), keys: [
            ["battery.charge", qsTr("Charge"), "%"], ["battery.runtime", qsTr("Runtime"), "s"],
            ["battery.voltage", qsTr("Voltage"), "V"], ["battery.voltage.nominal", qsTr("Nominal voltage"), "V"],
            ["battery.charge.low", qsTr("Counts as low below"), "%"], ["battery.runtime.low", qsTr("Low runtime below"), "s"],
            ["battery.type", qsTr("Type"), ""], ["battery.date", qsTr("Installed"), ""],
            ["battery.mfr.date", qsTr("Made"), ""], ["battery.temperature", qsTr("Temperature"), "°C"] ] },
        { group: qsTr("Power"), keys: [
            ["input.voltage", qsTr("Input voltage"), "V"], ["input.voltage.nominal", qsTr("Nominal input"), "V"],
            ["input.frequency", qsTr("Frequency"), "Hz"], ["input.transfer.low", qsTr("Switches to battery below"), "V"],
            ["input.transfer.high", qsTr("Switches to battery above"), "V"], ["output.voltage", qsTr("Output voltage"), "V"],
            ["output.frequency", qsTr("Output frequency"), "Hz"], ["ups.load", qsTr("Load"), "%"],
            ["ups.realpower", qsTr("Power drawn"), "W"], ["ups.realpower.nominal", qsTr("Rated power"), "W"],
            ["ups.power.nominal", qsTr("Rated apparent power"), "VA"] ] },
        { group: qsTr("Device"), keys: [
            ["ups.status", qsTr("Status"), ""], ["device.mfr", qsTr("Maker"), ""], ["device.model", qsTr("Model"), ""],
            ["ups.firmware", qsTr("Firmware"), ""], ["ups.mfr.date", qsTr("Made"), ""],
            ["ups.temperature", qsTr("Temperature"), "°C"], ["ups.beeper.status", qsTr("Beeper"), ""],
            ["ups.test.result", qsTr("Last self-test"), ""], ["driver.name", qsTr("Driver"), ""] ] }
    ]

    function format(key, raw, unit) {
        if (unit === "s") {
            const seconds = Number(raw)
            return isNaN(seconds) ? raw : win.duration(seconds)
        }
        if (key === "ups.status")
            return statusWords(raw)
        const n = Number(raw)
        if (unit !== "" && !isNaN(n))
            return win.num(n, n % 1 === 0 ? 0 : 1) + " " + unit
        return raw
    }
    function statusWords(raw) {
        const words = { OL: qsTr("on mains"), OB: qsTr("on battery"), LB: qsTr("battery low"), CHRG: qsTr("charging"),
                        DISCHRG: qsTr("discharging"), RB: qsTr("replace battery"), OVER: qsTr("overloaded"),
                        BYPASS: qsTr("bypass"), TRIM: qsTr("lowering voltage"), BOOST: qsTr("raising voltage"),
                        CAL: qsTr("calibrating"), FSD: qsTr("forced shutdown"), OFF: qsTr("off") }
        return String(raw).split(" ").filter(w => w !== "").map(w => words[w] || w).join(", ")
    }
    function sections() {
        const vars = ups.vars || {}
        const used = {}
        const result = []
        for (const g of known) {
            const rows = []
            for (const [key, label, unit] of g.keys)
                if (vars[key] !== undefined) {
                    rows.push({ label: label, value: format(key, vars[key], unit) })
                    used[key] = true
                }
            if (rows.length > 0)
                result.push({ group: g.group, rows: rows })
        }
        const rest = Object.keys(vars).filter(k => !used[k] && !k.startsWith("driver.parameter") && k !== "device.serial" && k !== "ups.serial").sort()
        if (rest.length > 0)
            result.push({ group: qsTr("More"), rows: rest.map(k => ({ label: k, value: vars[k] })) })
        return result
    }

    MouseArea { anchors.fill: parent; onClicked: overlay.close() }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 60, 620)
        height: Math.min(parent.height - 60, content.implicitHeight + 64)
        color: "#16161a"
        border.color: "#2a2a31"
        radius: theme.radius

        MouseArea { anchors.fill: parent }

        Flickable {
            anchors.fill: parent
            anchors.margins: 28
            contentHeight: content.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: content
                width: parent.width - 12
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: overlay.ups.model || overlay.ups.name || qsTr("UPS")
                        color: "#f2f2f2"
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        text: (overlay.ups.source === "apcupsd" ? "apcupsd" : "NUT") + " · " + (overlay.ups.name || "")
                        color: "#6f6f78"
                        font.pixelSize: 12
                    }
                }

                Repeater {
                    model: overlay.visible ? overlay.sections() : []
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 4
                        Text {
                            text: modelData.group
                            color: "#8a8a93"
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            font.letterSpacing: 1.2
                            font.capitalization: Font.AllUppercase
                            Layout.bottomMargin: 2
                        }
                        Repeater {
                            model: modelData.rows
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 12
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.label
                                    color: "#a6a6ae"
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }
                                Text {
                                    text: modelData.value
                                    color: "#e6e6ea"
                                    font.pixelSize: 13
                                    horizontalAlignment: Text.AlignRight
                                    Layout.maximumWidth: 320
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }

                Text {
                    text: qsTr("Esc or U closes")
                    color: "#5d5d66"
                    font.pixelSize: 11
                }
            }
        }
    }
}
