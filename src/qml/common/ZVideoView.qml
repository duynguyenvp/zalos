pragma ComponentBehavior: Bound
import QtQuick
import Zalos

ZSoftwareVideoItem {
    id: root
    property bool crop: false
    readonly property QtObject output: root
    fillMode: root.crop ? Qt.KeepAspectRatioByExpanding : Qt.KeepAspectRatio
}
