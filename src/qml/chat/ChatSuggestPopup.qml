pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ZPopup {
    required property int count
    required property string mode
    required property var items
    required property int index
    required property bool composerFocused
    required property real composerY
    required property real hostWidth
    required property real areaHeight
    signal chosen(int index)

    id: suggestPopup
    margins: Theme.dp(8)
    visible: suggestPopup.count > 0 && suggestPopup.mode !== "gif" && suggestPopup.composerFocused
    x: Theme.dp(12)
    y: Math.max(-suggestPopup.composerY + Theme.dp(8), -suggestPopup.height - Theme.dp(8))
    width: Math.min(Theme.dp(360), suggestPopup.hostWidth - Theme.dp(24))
    height: Math.min(suggestList.contentHeight, Math.max(Theme.dp(120), suggestPopup.areaHeight - Theme.dp(96)), 8 * Theme.dp(44)) + Theme.dp(8)
    padding: Theme.dp(4)
    focus: false
    closePolicy: ZPopupBase.NoAutoClose
    ListView {
        id: suggestList
        ZScroll.vertical: ZScrollBar { policy: ZScroll.AsNeeded }
        anchors.fill: parent
        clip: true
        interactive: true
        boundsBehavior: Flickable.StopAtBounds
        model: suggestPopup.items
        currentIndex: suggestPopup.index
        onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
        delegate: PersonRowItem {
            id: sugRow
            required property var modelData
            required property int index
            readonly property bool mention: suggestPopup.mode === "mention"
            ChatItemView {
                id: sugView
                source: sugRow.modelData
            }
            width: suggestList.width
            height: Theme.dp(44)
            radius: Theme.dp(6)
            leftInset: Theme.dp(8)
            rightInset: Theme.dp(8)
            itemSpacing: Theme.dp(8)
            lineSpacing: 0
            highlighted: sugRow.index === suggestPopup.index
            avatarSize: sugRow.mention ? 28 : 0
            avatarUrl: sugView.avatar
            avatarIcon: sugView.uid === "-1" ? "mention" : ""
            personName: sugView.name
            title: sugRow.mention ? "@" + sugView.name : "/" + sugView.keyword
            titleBold: !sugRow.mention
            titleColor: sugRow.mention ? ThemeManager.textColor : Theme.zaloBlue
            detail: sugRow.mention ? sugView.hint : sugView.preview
            detailPixelSize: Theme.fontCaption
            onClicked: suggestPopup.chosen(sugRow.index)

            Accessible.role: Accessible.ListItem
            Accessible.name: sugRow.title
        }
    }
}
