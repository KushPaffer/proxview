import QtQuick

// One measurement: a label, a big value, a detail line, and a sparkline or
// a bar. The level colors it: amber when busy, red when critical.
Rectangle {
    id: tile

    property string label
    property string value
    property string detail
    property var history: []
    property real maximum: 100
    property real level: -1
    property string state_: "ok"
    // The bar animates real changes only, not the jump from zero when the
    // tile is created or the layout resizes it.
    property bool settled: false
    Component.onCompleted: Qt.callLater(() => tile.settled = true)
    onWidthChanged: { settled = false; settleTimer.restart() }
    Timer { id: settleTimer; interval: 100; onTriggered: tile.settled = true }
    // A tile that opens more, like the UPS's details.
    property bool clickable: false
    signal clicked()
    readonly property color ink: state_ === "critical" ? "#ff6b6b" : state_ === "busy" ? "#f5a524" : theme.accent

    color: clickable && area.containsMouse ? "#23232a" : "#1c1c22"
    radius: Math.min(6, theme.radius)
    clip: true

    Text {
        id: labelText
        anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 12; rightMargin: 8; topMargin: 8 }
        text: tile.label
        color: "#8a8a93"
        font.pixelSize: 11
        font.weight: Font.DemiBold
        elide: Text.ElideRight
    }
    Text {
        id: valueText
        anchors { left: parent.left; right: parent.right; top: labelText.bottom; leftMargin: 12; rightMargin: 8; topMargin: 2 }
        text: tile.value
        color: tile.state_ === "ok" ? "#f2f2f2" : tile.ink
        font.pixelSize: 22
        font.weight: Font.Medium
        elide: Text.ElideRight
    }
    Text {
        anchors { left: parent.left; right: parent.right; top: valueText.bottom; leftMargin: 12; rightMargin: 8 }
        text: tile.detail
        color: "#6f6f78"
        font.pixelSize: 11
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }

    Sparkline {
        visible: tile.history.length > 1
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
        height: parent.height * 0.26
        values: tile.history
        maximum: tile.maximum
        color: tile.ink
    }

    Rectangle {
        visible: tile.level >= 0 && tile.history.length < 2
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12; bottomMargin: 10 }
        height: 4
        radius: Math.min(2, theme.radius)
        color: "#2a2a31"
        Rectangle {
            width: parent.width * Math.min(1, Math.max(0, tile.level))
            height: parent.height
            radius: parent.radius
            color: tile.ink
            Behavior on width { enabled: tile.settled; NumberAnimation { duration: 400 } }
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        enabled: tile.clickable
        hoverEnabled: true
        cursorShape: tile.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: tile.clicked()
    }
}
