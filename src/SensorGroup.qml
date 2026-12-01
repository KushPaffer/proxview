import QtQuick
import QtQuick.Layouts

// One device's temperature: the average of its sensors, which a click
// unfolds into the single readings (an NVMe drive has up to four).
ColumnLayout {
    id: group

    property var entry
    property string name
    property bool expanded: false
    property var fmt
    signal toggled()

    readonly property var sensors: entry ? entry.sensors : []
    readonly property bool several: sensors.length > 1

    function tone(c) { return c >= 85 ? "#ff6b6b" : c >= 75 ? "#f5a524" : "#e6e6ea" }

    spacing: 0

    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: 26

        Rectangle {
            anchors.fill: parent
            anchors.leftMargin: -6
            anchors.rightMargin: -6
            radius: Math.min(4, theme.radius)
            color: hover.hovered && group.several ? "#1f1f25" : "transparent"
        }

        RowLayout {
            anchors.fill: parent
            spacing: 8
            Text {
                Layout.preferredWidth: 14
                text: group.several ? (group.expanded ? "▾" : "▸") : ""
                color: "#a8a8b0"
                font.pixelSize: 15
            }
            Text {
                text: group.name
                color: "#e6e6ea"
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: group.several ? qsTr("%n sensor(s)", "", group.sensors.length) : group.entry.chip
                color: "#5d5d66"
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            Text {
                // The average, colored by the hottest sensor so a single hot
                // spot still shows.
                text: (group.several ? "Ø " : "") + group.fmt.num(group.entry.celsius, 1) + " °C"
                color: group.tone(group.entry.max)
                font.pixelSize: 13
            }
        }

        HoverHandler { id: hover; enabled: group.several; cursorShape: Qt.PointingHandCursor }
        TapHandler { enabled: group.several; onTapped: group.toggled() }
    }

    Repeater {
        model: group.expanded ? group.sensors : []
        delegate: RowLayout {
            required property var modelData
            Layout.fillWidth: true
            Layout.preferredHeight: 22
            Layout.leftMargin: 22
            spacing: 8
            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: "#2a2a31"
            }
            Text {
                Layout.fillWidth: true
                text: modelData.label
                color: "#8a8a93"
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            Text {
                text: group.fmt.num(modelData.celsius, 1) + " °C"
                color: group.tone(modelData.celsius)
                font.pixelSize: 12
            }
        }
    }
}
