pragma ComponentBehavior: Bound
import QtQuick
import Zalos

Rectangle {
    id: hit
    property int hitAvatarSize: 36
    property string hitAvatar: ""
    property string hitTitle: ""
    property string hitSubtitle: ""
    property string hitDate: ""
    property bool hitIsGroup: false
    property alias hitMemberAvatars: hitRow.memberAvatars
    property alias hitMemberCount: hitRow.memberCount
    signal activated()
    signal contextRequested(real x, real y)

    color: hitHover.hovered ? ThemeManager.hoverColor : ThemeManager.hoverClearColor
    HoverHandler { id: hitHover }
    TapHandler {
        acceptedButtons: Qt.LeftButton
        onTapped: hit.activated()
    }
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: function(point: QEventPoint): void { hit.contextRequested(point.position.x, point.position.y); }
    }
    SearchHitRow {
        id: hitRow
        anchors.fill: hit
        avatarSize: hit.hitAvatarSize
        avatarUrl: hit.hitAvatar
        title: hit.hitTitle
        subtitle: hit.hitSubtitle
        dateText: hit.hitDate
        isGroup: hit.hitIsGroup
    }
}
