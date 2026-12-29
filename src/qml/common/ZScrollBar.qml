pragma ComponentBehavior: Bound
import QtQuick
import Zalos

ZScrollBarBase {
    id: control
    readonly property bool touch: InputActivity.touchActive
    property real minimumSize: 0.04
    property real padding: Theme.dp(1)
    readonly property bool pressed: barMouse.pressed
    readonly property bool verticalBar: control.orientation === Qt.Vertical
    readonly property real thumbRatio: Math.max(control.minimumSize, Math.min(1.0, control.size))
    readonly property real trackLength: Math.max(0, (control.verticalBar ? control.height : control.width) - control.padding * 2)
    readonly property real thumbLength: Math.max(Theme.dp(18), control.trackLength * control.thumbRatio)
    readonly property real maxTravel: Math.max(0, control.trackLength - control.thumbLength)
    readonly property real thumbOffset: control.size < 1.0
        ? control.padding + Math.max(0, Math.min(1.0, control.position / Math.max(0.001, 1.0 - control.size))) * control.maxTravel
        : control.padding
    readonly property bool barShown: control.policy !== ZScroll.AlwaysOff
        && control.size < 0.999
        && (control.pressed || control.active || barHover.hovered || control.policy === ZScroll.AlwaysOn)

    implicitWidth: control.touch ? Theme.dp(14) : Theme.dp(8)
    implicitHeight: control.touch ? Theme.dp(14) : Theme.dp(8)

    property real pressOffset: 0
    function scrollToThumbTop(thumbTop: real): void {
        const f = control.flickable as Flickable;
        if (f === null || control.maxTravel <= 0) return;
        const frac = Math.max(0.0, Math.min(1.0, (thumbTop - control.padding) / control.maxTravel));
        if (control.verticalBar) {
            const maxY = Math.max(0, f.contentHeight - f.height);
            f.contentY = f.originY + frac * maxY;
        } else {
            const maxX = Math.max(0, f.contentWidth - f.width);
            f.contentX = f.originX + frac * maxX;
        }
    }

    HoverHandler { id: barHover }

    MouseArea {
        id: barMouse
        anchors.fill: control
        enabled: control.policy !== ZScroll.AlwaysOff && control.size < 0.999
        cursorShape: Qt.PointingHandCursor
        preventStealing: true
        onPressed: function(mouse: MouseEvent): void {
            const coord = control.verticalBar ? mouse.y : mouse.x;
            const onThumb = coord >= control.thumbOffset && coord <= control.thumbOffset + control.thumbLength;
            if (onThumb) {
                control.pressOffset = coord - control.thumbOffset;
            } else {
                control.pressOffset = control.thumbLength / 2;
                control.scrollToThumbTop(coord - control.pressOffset);
            }
        }
        onPositionChanged: function(mouse: MouseEvent): void {
            if (barMouse.pressed) {
                const coord = control.verticalBar ? mouse.y : mouse.x;
                control.scrollToThumbTop(coord - control.pressOffset);
            }
        }
    }

    Rectangle {
        id: thumb
        x: control.verticalBar ? control.padding : control.thumbOffset
        y: control.verticalBar ? control.thumbOffset : control.padding
        width: control.verticalBar ? Math.max(Theme.dp(4), control.width - control.padding * 2) : control.thumbLength
        height: control.verticalBar ? control.thumbLength : Math.max(Theme.dp(4), control.height - control.padding * 2)
        radius: Math.min(width, height) / 2
        color: control.pressed ? ThemeManager.secondaryTextColor : ThemeManager.controlBorderColor
        opacity: control.barShown ? 0.75 : 0.0
        Behavior on opacity {
            SequentialAnimation {
                PauseAnimation { duration: control.barShown ? 0 : (control.touch ? 900 : 450) }
                NumberAnimation { duration: control.barShown ? 120 : 200 }
            }
        }
    }
}
