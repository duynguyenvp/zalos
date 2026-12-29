pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ZSurface {
    id: undoBar
    required property real room
    required property string message
    required property string undoText
    required property string undoName
    property int secondsLeft: 0
    default property alias extraActions: undoBarRow.data
    signal undoRequested()

    width: Math.min(undoBar.room, undoBarRow.implicitWidth + Theme.dp(24))
    height: Theme.dp(44)
    radius: Theme.dp(8)

    RowLayout {
        id: undoBarRow
        anchors.fill: undoBar
        anchors.leftMargin: Theme.dp(16)
        anchors.rightMargin: Theme.dp(8)
        spacing: Theme.dp(12)

        ZText {
            Layout.fillWidth: true
            text: undoBar.message
            elide: Text.ElideRight
        }
        ZButton {
            objectName: undoBar.undoName
            variant: "tonal"
            text: undoBar.undoText
            onClicked: undoBar.undoRequested()
        }
    }

    Timer {
        interval: 1000
        repeat: true
        running: undoBar.visible && undoBar.secondsLeft > 1
        onTriggered: undoBar.secondsLeft = undoBar.secondsLeft - 1
    }
}
