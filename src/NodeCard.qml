import QtQuick
import QtQuick.Layouts

// One node of the cluster: whether it is up, what machine it is, and how
// busy it is. The node this window reads is marked.
Rectangle {
    id: card

    required property var node
    required property var fmt

    readonly property bool online: node.online === true
    readonly property real memLevel: node.memTotal > 0 ? node.memUsed / node.memTotal : 0
    // What kind of node: the machine when the stats script knows it, else the CPU.
    readonly property string kind: node.hardware ? node.hardware + (node.cpuModel ? " · " + node.cpuModel : "")
                                 : node.cpuModel || ""

    color: node.local ? "#1b1b21" : "#16161a"
    border.color: node.local ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.45) : "#24242a"
    radius: theme.radius
    opacity: online ? 1 : 0.6

    ColumnLayout {
        anchors { fill: parent; leftMargin: 14; rightMargin: 14; topMargin: 10; bottomMargin: 10 }
        spacing: 3

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Rectangle {
                width: 8; height: 8; radius: 4
                color: card.online ? card.fmt.good : card.fmt.danger
            }
            Text {
                text: card.node.name
                color: "#f2f2f2"
                font.pixelSize: 15
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                Layout.fillWidth: !card.node.local
            }
            Text {
                visible: card.node.local
                text: qsTr("this node")
                color: theme.accent
                font.pixelSize: 11
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }
            Text {
                text: card.online ? qsTr("up %1").arg(card.fmt.duration(card.node.uptime || 0)) : qsTr("Offline")
                color: card.online ? "#6f6f78" : card.fmt.danger
                font.pixelSize: 11
            }
        }

        Text {
            Layout.fillWidth: true
            text: card.kind || (card.node.ip ? card.node.ip : "")
            color: "#8a8a93"
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        Text {
            Layout.fillWidth: true
            visible: card.online
            text: qsTr("CPU %1 %").arg(card.fmt.num(Math.max(0, card.node.cpuPercent), 0))
                  + "  ·  " + qsTr("RAM %1 / %2").arg(card.fmt.bytes(card.node.memUsed)).arg(card.fmt.bytes(card.node.memTotal))
            color: "#c8c8cf"
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        Text {
            Layout.fillWidth: true
            visible: card.online
            text: qsTr("VMs %1/%2 · CT %3/%4").arg(card.node.vmsRunning).arg(card.node.vms)
                      .arg(card.node.containersRunning).arg(card.node.containers)
                  + (card.node.pveVersion ? "  ·  PVE " + card.node.pveVersion : "")
            color: "#8a8a93"
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        // CPU and memory as two thin bars.
        RowLayout {
            Layout.fillWidth: true
            visible: card.online
            spacing: 8
            Repeater {
                model: [Math.max(0, card.node.cpuPercent) / 100, card.memLevel]
                Rectangle {
                    required property real modelData
                    Layout.fillWidth: true
                    height: 4
                    radius: 2
                    color: "#24242a"
                    Rectangle {
                        width: parent.width * Math.min(1, modelData)
                        height: parent.height
                        radius: 2
                        color: modelData >= 0.9 ? card.fmt.danger : modelData >= 0.75 ? card.fmt.warn : theme.accent
                    }
                }
            }
        }

        Item { Layout.fillHeight: true }
    }
}
