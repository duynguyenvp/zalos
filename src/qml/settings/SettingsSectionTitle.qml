pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ZText {
    Layout.fillWidth: true
    Layout.leftMargin: Theme.dp(4)
    font.weight: Font.DemiBold
    font.pixelSize: Theme.fontSmall
    color: ThemeManager.secondaryTextColor
    wrapMode: Text.WordWrap
}
