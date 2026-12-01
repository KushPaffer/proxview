import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One UPS at a glance: charge, whether the power is on, how long the battery
// would last, and how much the servers draw. Everything else it reports
// sits behind Details.
CardBox {
    id: card

    required property var ups
    signal detailsRequested()

    readonly property bool onBattery: ups.onBattery === true
    readonly property bool low: ups.lowBattery === true || (onBattery && ups.charge >= 0 && ups.charge < 30)
    readonly property color stateColor: low || ups.overload ? win.danger
                                       : onBattery || ups.replaceBattery ? win.warn
                                       : ups.commLost ? "#8a8a93" : win.good

    function stateText() {
        if (ups.commLost) return qsTr("No connection")
        if (low) return qsTr("Battery low")
        if (onBattery) return qsTr("On battery")
        if (ups.charging) return qsTr("Charging")
        return qsTr("On mains")
    }

    title: ups.model ? qsTr("UPS · %1").arg(ups.model) : qsTr("UPS")
    Material.roundedScale: theme.radius

    extras: ToolButton {
        text: qsTr("Details")
        font.pixelSize: 11
        implicitHeight: 28
        onClicked: card.detailsRequested()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Text {
                text: card.ups.charge >= 0 ? qsTr("%1 %").arg(win.num(card.ups.charge, 0)) : "–"
                color: "#f2f2f2"
                font.pixelSize: 26
                font.weight: Font.Medium
            }
            Rectangle {
                Layout.preferredHeight: 22
                Layout.preferredWidth: stateLabel.implicitWidth + 18
                radius: Math.min(4, theme.radius)
                color: Qt.rgba(card.stateColor.r, card.stateColor.g, card.stateColor.b, 0.14)
                Text {
                    id: stateLabel
                    anchors.centerIn: parent
                    text: card.stateText()
                    color: card.stateColor
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
            }
            Item { Layout.fillWidth: true }
            Text {
                visible: card.ups.replaceBattery === true
                text: qsTr("Replace battery")
                color: win.warn
                font.pixelSize: 12
            }
        }

        // The charge, in the urgent color once it runs low.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 5
            radius: 2.5
            color: "#24242a"
            Rectangle {
                width: parent.width * Math.max(0, Math.min(1, card.ups.charge / 100))
                height: parent.height
                radius: parent.radius
                color: card.low ? win.danger : card.onBattery ? win.warn : theme.accent
                Behavior on width { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 10
            rowSpacing: 0

            Repeater {
                model: [
                    { label: qsTr("Runtime"), value: card.ups.runtime >= 0 ? win.duration(card.ups.runtime) : "–" },
                    { label: qsTr("Load"), value: card.ups.load >= 0
                          ? qsTr("%1 %").arg(win.num(card.ups.load, 0)) + (card.ups.watts >= 0 ? " · " + qsTr("%1 W").arg(win.num(card.ups.watts, 0)) : "")
                          : "–" },
                    { label: qsTr("Input"), value: card.ups.inputVoltage >= 0 ? qsTr("%1 V").arg(win.num(card.ups.inputVoltage, 0)) : "–" }
                ]
                delegate: Column {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 2
                    Text { text: modelData.label; color: "#8a8a93"; font.pixelSize: 11; width: parent.width; elide: Text.ElideRight }
                    Text { text: modelData.value; color: "#e6e6ea"; font.pixelSize: 14; width: parent.width; elide: Text.ElideRight }
                }
            }
        }
    }
}
