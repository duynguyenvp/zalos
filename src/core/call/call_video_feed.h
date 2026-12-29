#pragma once

#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QPointer>
#include <QTimer>

Q_MOC_INCLUDE("call_bridge.h")

namespace Zalos::Core::Media {
class ZVideoSink;
}

namespace Zalos::Core::Call {

class CallBridge;

class CallVideoFeed : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(CallVideoFeed)
    Q_PROPERTY(Zalos::Core::Call::CallBridge* calls READ calls WRITE setCalls NOTIFY callsChanged FINAL)
    Q_PROPERTY(int source READ source WRITE setSource NOTIFY sourceChanged FINAL)
    Q_PROPERTY(QObject* sink READ sink WRITE setSink NOTIFY sinkChanged FINAL)
    Q_PROPERTY(int pixelWidth READ pixelWidth WRITE setPixelWidth NOTIFY pixelWidthChanged FINAL)

public:
    enum Source { Peer = -2, Local = -1, None = 0 };
    Q_ENUM(Source)

    explicit CallVideoFeed(QObject* parent = nullptr);
    ~CallVideoFeed() override;

    CallBridge* calls() const;
    void setCalls(CallBridge* calls);
    int source() const { return m_source; }
    void setSource(int source);
    QObject* sink() const;
    void setSink(QObject* sink);
    int pixelWidth() const { return m_pixelWidth; }
    void setPixelWidth(int width);

    bool feeding() const;

signals:
    void callsChanged();
    void sourceChanged();
    void sinkChanged();
    void pixelWidthChanged();

private:
    static CallVideoFeed* ownerOf(const CallBridge* calls, int source);
    static void route(CallBridge* calls, int source, Media::ZVideoSink* sink);
    void attach();
    void detach();
    void reportWidth();

    QPointer<CallBridge> m_calls;
    QPointer<Media::ZVideoSink> m_sink;
    QTimer m_widthTimer;
    int m_source{None};
    int m_pixelWidth{0};
};

}
