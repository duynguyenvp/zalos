pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Rectangle {
    id: root
    property QrCodeView qr: null
    readonly property string imageUrl: root.qr ? root.qr.imageUrl : ""
    property bool zoomable: false
    property string zoomCaption: ""

    implicitWidth: Theme.dp(96)
    implicitHeight: implicitWidth
    color: "#FFFFFF"
    radius: Theme.dp(4)

    Image {
        anchors.fill: parent
        anchors.margins: Theme.dp(4)
        sourceSize.width: width > 0 ? width : Theme.dp(96)
        sourceSize.height: height > 0 ? height : Theme.dp(96)
        source: root.imageUrl
        asynchronous: true
        smooth: false
        fillMode: Image.PreserveAspectFit
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.zoomable && root.imageUrl !== ""
        cursorShape: Qt.PointingHandCursor
        onClicked: zoomLoader.active = true
    }

    Loader {
        id: zoomLoader
        active: false
        sourceComponent: Component {
            ZPopup {
                id: zoom
                parent: ZOverlay.overlay
                anchors.centerIn: parent
                modal: true
                padding: Theme.dp(20)
                closePolicy: ZPopupBase.CloseOnEscape | ZPopupBase.CloseOnPressOutside
                onClosed: zoomLoader.active = false
                Component.onCompleted: zoom.open()

                background: ZSurface {
                    border.color: ThemeManager.popupBorderColor
                    radius: Theme.dp(16)
                }

                contentItem: ColumnLayout {
                    spacing: Theme.dp(12)
                    ZText {
                        Layout.alignment: Qt.AlignHCenter
                        visible: root.zoomCaption !== ""
                        text: root.zoomCaption
                        font.pixelSize: Theme.fontSubtitle
                        font.weight: Font.DemiBold
                    }
                    Image {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: Theme.dp(300)
                        Layout.preferredHeight: Theme.dp(300)
                        sourceSize.width: Theme.dp(300)
                        sourceSize.height: Theme.dp(300)
                        source: root.imageUrl
                        asynchronous: true
                        smooth: false
                        fillMode: Image.PreserveAspectFit
                    }
                }
            }
        }
    }
}
