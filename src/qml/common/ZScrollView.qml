pragma ComponentBehavior: Bound
import QtQuick
import Zalos

Flickable {
    id: control
    default property alias scrollData: innerItem.data
    property real leftPadding: 0
    property real rightPadding: 0
    property real topPadding: 0
    property real bottomPadding: 0
    readonly property real availableWidth: Math.max(0, control.width - control.leftPadding - control.rightPadding)
    readonly property real availableHeight: Math.max(0, control.height - control.topPadding - control.bottomPadding)
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    contentWidth: Math.max(control.width, innerItem.childrenRect.width)
    contentHeight: innerItem.childrenRect.height

    Item {
        id: innerItem
        width: control.width
        height: childrenRect.height
    }

    ZScroll.vertical: ZScrollBar {}
    ZScroll.horizontal: ZScrollBar {}
}
