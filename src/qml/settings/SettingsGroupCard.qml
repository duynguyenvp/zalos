pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Rectangle {
    id: groupCard
    default property alias rows: groupColumn.data
    property alias spacing: groupColumn.spacing
    property real padding: 0

    Layout.fillWidth: true
    implicitHeight: groupColumn.implicitHeight + (groupCard.padding > 0 ? groupCard.padding * 2 : Theme.dp(8))
    radius: Theme.radiusMedium
    color: ThemeManager.cardBackgroundColor

    ColumnLayout {
        id: groupColumn
        anchors.left: groupCard.left
        anchors.right: groupCard.right
        anchors.verticalCenter: groupCard.verticalCenter
        anchors.leftMargin: groupCard.padding
        anchors.rightMargin: groupCard.padding
        spacing: 0
    }
}
