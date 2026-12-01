import QtQuick

// A titled panel. Children go below the title.
Rectangle {
    id: card

    property string title
    default property alias content: body.data
    property alias extras: extraRow.data

    color: "#16161a"
    border.color: "#24242a"
    radius: theme.radius

    Text {
        id: titleText
        anchors { left: parent.left; top: parent.top; leftMargin: 16; topMargin: 14 }
        text: card.title
        color: "#8a8a93"
        font.pixelSize: 11
        font.weight: Font.DemiBold
        font.letterSpacing: 1.2
        font.capitalization: Font.AllUppercase
    }

    Row {
        id: extraRow
        anchors { right: parent.right; rightMargin: 12; verticalCenter: titleText.verticalCenter }
        spacing: 4
    }

    Item {
        id: body
        anchors {
            left: parent.left; right: parent.right; top: titleText.bottom; bottom: parent.bottom
            leftMargin: 16; rightMargin: 16; topMargin: 12; bottomMargin: 14
        }
    }
}
