pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Rectangle {
    id: segmentedBar
    default property alias options: optionRow.data

    implicitWidth: optionRow.implicitWidth + Theme.dp(6)
    implicitHeight: optionRow.implicitHeight + Theme.dp(6)
    radius: Theme.radiusMedium
    color: ThemeManager.controlFillColor

    RowLayout {
        id: optionRow
        x: Theme.dp(3)
        y: Theme.dp(3)
        spacing: Theme.dp(2)
    }
}
