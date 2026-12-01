import QtQuick
import QtQuick.Layouts

// One VM or container: state, id, name, CPU, memory, uptime.
Item {
    id: row
    required property var modelData
    required property int index
    property var fmt
    readonly property bool running: modelData.status === "running"
    readonly property color stateColor: running ? "#4cd07d" : modelData.status === "paused" ? "#f5a524" : "#55555e"

    width: ListView.view ? ListView.view.width : 0
    height: 46

    Rectangle {
        anchors.fill: parent
        color: row.index % 2 ? "transparent" : "#1a1a1f"
        radius: Math.min(4, theme.radius)
    }

    RowLayout {
        anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
        spacing: 10

        Rectangle {
            Layout.preferredWidth: 8
            Layout.preferredHeight: 8
            radius: 4
            color: row.stateColor
        }
        Rectangle {
            Layout.preferredWidth: 28
            Layout.preferredHeight: 18
            radius: Math.min(3, theme.radius)
            color: "#24242b"
            Text {
                anchors.centerIn: parent
                text: row.modelData.type === "qemu" ? "VM" : "CT"
                color: "#a8a8b0"
                font.pixelSize: 10
                font.weight: Font.DemiBold
            }
        }
        Text {
            text: row.modelData.vmid
            color: "#6f6f78"
            font.pixelSize: 12
            font.family: "monospace"
            Layout.preferredWidth: 34
        }
        // A fixed preferred width keeps the CPU and memory columns aligned
        // from row to row, whatever the names.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 100
            Layout.minimumWidth: 60
            spacing: 0
            Text {
                Layout.fillWidth: true
                text: row.modelData.name
                color: row.running ? "#f2f2f2" : "#8a8a93"
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: row.running ? qsTr("up %1").arg(row.fmt.duration(row.modelData.uptime))
                     : row.modelData.status === "paused" ? qsTr("paused") : qsTr("stopped")
                color: "#5d5d66"
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }
        // CPU of this guest, relative to its own cores.
        ColumnLayout {
            visible: row.running
            Layout.preferredWidth: 90
            spacing: 3
            Text {
                text: qsTr("CPU %1 %").arg(row.fmt.num(row.modelData.cpu, 0))
                color: "#a8a8b0"
                font.pixelSize: 11
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 3
                color: "#2a2a31"
                radius: Math.min(2, theme.radius)
                Rectangle {
                    height: parent.height
                    radius: parent.radius
                    width: parent.width * Math.min(1, row.modelData.cpu / 100)
                    color: row.modelData.cpu >= 90 ? "#ff6b6b" : theme.accent
                }
            }
        }
        ColumnLayout {
            visible: row.running && row.modelData.maxmem > 0
            Layout.preferredWidth: 120
            spacing: 3
            Text {
                text: row.fmt.bytes(row.modelData.mem) + " / " + row.fmt.bytes(row.modelData.maxmem)
                color: "#a8a8b0"
                font.pixelSize: 11
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 3
                color: "#2a2a31"
                radius: Math.min(2, theme.radius)
                Rectangle {
                    height: parent.height
                    radius: parent.radius
                    width: parent.width * Math.min(1, row.modelData.mem / row.modelData.maxmem)
                    color: row.modelData.mem / row.modelData.maxmem >= 0.92 ? "#ff6b6b" : theme.accent
                }
            }
        }
    }
}
