pragma ComponentBehavior: Bound
import QtQuick
import Zalos

Item {
    id: control
    property bool running: true
    implicitWidth: Theme.dp(24)
    implicitHeight: Theme.dp(24)

    BusyArcItem {
        anchors.fill: control
        color: ThemeManager.accentColor
        strokeWidth: Theme.dp(2)
        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 900
            loops: Animation.Infinite
            running: control.running && control.visible && UiWindow.showing
        }
    }
}
