import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A named fill level: storage pools, swap, the root disk.
ColumnLayout {
    id: meter

    property string label
    property string detail
    property string value
    property real level: 0
    property bool dimmed: false
    // Shown on hover, e.g. which shares a NAS pool is mounted as.
    property string hint
    property bool settled: false
    Component.onCompleted: Qt.callLater(() => meter.settled = true)
    onWidthChanged: { settled = false; settleTimer.restart() }
    Timer { id: settleTimer; interval: 100; onTriggered: meter.settled = true }
    readonly property color ink: level >= 0.95 ? "#ff6b6b" : level >= 0.85 ? "#f5a524" : theme.accent

    spacing: 4
    opacity: dimmed ? 0.45 : 1

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Text {
            text: meter.label
            color: "#e6e6ea"
            font.pixelSize: 13
        }
        Text {
            text: meter.detail
            color: "#5d5d66"
            font.pixelSize: 11
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Text {
            text: meter.value
            color: "#a8a8b0"
            font.pixelSize: 12
        }
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 4
        radius: Math.min(2, theme.radius)
        color: "#2a2a31"
        Rectangle {
            width: parent.width * Math.min(1, Math.max(0, meter.level))
            height: parent.height
            radius: parent.radius
            color: meter.ink
            // Only real changes glide; a bar that just appeared or whose
            // card was resized takes its width at once.
            Behavior on width {
                enabled: meter.settled
                NumberAnimation { duration: 400; easing.type: Easing.OutCubic }
            }
        }
    }

    HoverHandler { id: hover; enabled: meter.hint !== "" }
    ToolTip.visible: hover.hovered
    ToolTip.text: meter.hint
    ToolTip.delay: 300
}
