#include "call_video_feed.h"

#include "call_bridge.h"

#include "core/media/z_video_frame.h"
#include <QList>

namespace Zalos::Core::Call {

namespace {

constexpr int kFeedWidthDebounceMs = 300;

QList<CallVideoFeed*>& attachedFeeds() {
    static QList<CallVideoFeed*> feeds;
    return feeds;
}

}

CallVideoFeed::CallVideoFeed(QObject* parent) : QObject(parent) {
    m_widthTimer.setSingleShot(true);
    m_widthTimer.setInterval(kFeedWidthDebounceMs);
    connect(&m_widthTimer, &QTimer::timeout, this, &CallVideoFeed::reportWidth);
}

CallVideoFeed::~CallVideoFeed() { detach(); }

CallBridge* CallVideoFeed::calls() const { return m_calls; }

QObject* CallVideoFeed::sink() const { return m_sink; }

void CallVideoFeed::setCalls(CallBridge* calls) {
    if (m_calls == calls) return;
    detach();
    m_calls = calls;
    attach();
    emit callsChanged();
}

void CallVideoFeed::setSource(int source) {
    if (m_source == source) return;
    detach();
    m_source = source;
    attach();
    emit sourceChanged();
}

void CallVideoFeed::setSink(QObject* sink) {
    auto* next = qobject_cast<Media::ZVideoSink*>(sink);
    if (next && m_sink == next) return;
    detach();
    m_sink = next;
    attach();
    emit sinkChanged();
}

void CallVideoFeed::setPixelWidth(int width) {
    if (m_pixelWidth == width) return;
    m_pixelWidth = width;
    m_widthTimer.start();
    emit pixelWidthChanged();
}

bool CallVideoFeed::feeding() const { return m_calls && ownerOf(m_calls, m_source) == this; }

CallVideoFeed* CallVideoFeed::ownerOf(const CallBridge* calls, int source) {
    const QList<CallVideoFeed*>& feeds = attachedFeeds();
    for (auto it = feeds.crbegin(); it != feeds.crend(); ++it) {
        if ((*it)->m_calls.data() == calls && (*it)->m_source == source && (*it)->m_sink) return *it;
    }
    return nullptr;
}

void CallVideoFeed::route(CallBridge* calls, int source, Media::ZVideoSink* sink) {
    if (source == Peer) calls->setPeerVideoSink(sink);
    else if (source == Local) calls->capture()->setLocalVideoSink(sink);
    else calls->setMemberVideoSink(source, sink);
}

void CallVideoFeed::attach() {
    if (!m_calls || !m_sink || m_source == None) return;
    attachedFeeds().append(this);
    route(m_calls, m_source, m_sink);
    m_widthTimer.start();
}

void CallVideoFeed::detach() {
    QList<CallVideoFeed*>& feeds = attachedFeeds();
    const qsizetype at = feeds.indexOf(this);
    if (at < 0) return;
    feeds.removeAt(at);
    if (!m_calls) return;
    CallVideoFeed* const owner = ownerOf(m_calls, m_source);
    const bool wasOwner = !owner || feeds.indexOf(owner) < at;
    if (!wasOwner) return;
    route(m_calls, m_source, owner ? owner->m_sink.data() : nullptr);
    if (owner) owner->m_widthTimer.start();
}

void CallVideoFeed::reportWidth() {
    if (m_source > 0 && m_pixelWidth > 0 && feeding()) m_calls->reportTileWidth(m_source, m_pixelWidth);
}

}
