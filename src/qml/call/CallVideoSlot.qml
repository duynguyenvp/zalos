pragma ComponentBehavior: Bound
import QtQuick
import Zalos

Loader {
    id: slot
    required property int feedSource
    property bool shown: true
    property bool crop: false
    property bool mirrored: false
    readonly property ZVideoView view: slot.item as ZVideoView
    readonly property int pixelWidth: Math.round(slot.width * Screen.devicePixelRatio)

    active: ZaloClient.multimediaAvailable && slot.shown
    source: slot.active ? "../common/ZVideoView.qml" : ""
    transform: Scale {
        origin.x: slot.width / 2
        xScale: slot.mirrored ? -1 : 1
    }

    Binding {
        target: slot.item
        property: "crop"
        value: slot.crop
    }

    CallVideoFeed {
        calls: ZaloClient.calls
        source: slot.feedSource
        sink: slot.view ? slot.view.videoSink : null
        pixelWidth: slot.pixelWidth
    }
}
