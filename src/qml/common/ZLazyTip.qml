pragma ComponentBehavior: Bound
import QtQuick
import Zalos

QtObject {
    id: root

    property Item host: null
    property bool shown: false
    property int openDelay: 0
    property string text: ""

    function sync(): void {
        if (root.shown && root.host !== null && root.text !== "") {
            UiWindow.showTooltip(root.host, root.text, root.openDelay);
        } else {
            UiWindow.hideTooltip(root.host);
        }
    }

    onShownChanged: root.sync()
    onHostChanged: root.sync()
    onTextChanged: root.sync()
    Component.onDestruction: UiWindow.hideTooltip(root.host)
}
