#include "../desktop_notifications.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QUrl>
#include <QVariantMap>

namespace Zalos::Core::Platform {

namespace {

constexpr auto kService = "org.freedesktop.Notifications";
constexpr auto kPath = "/org/freedesktop/Notifications";
constexpr auto kInterface = "org.freedesktop.Notifications";
constexpr qsizetype kMaxTrackedHints = 256;

}

DesktopNotifications::DesktopNotifications(QObject* parent) : QObject(parent) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    bus.connect(kService, kPath, kInterface, "ActionInvoked", this, SLOT(onActionInvoked(uint, QString)));
    bus.connect(kService, kPath, kInterface, "NotificationReplied", this, SLOT(onReplied(uint, QString)));
    bus.connect(kService, kPath, kInterface, "ActivationToken", this, SLOT(onActivationToken(uint, QString)));
    bus.connect(kService, kPath, kInterface, "NotificationClosed", this, SLOT(onClosed(uint, uint)));

    auto* watcher = new QDBusPendingCallWatcher(
        bus.asyncCall(QDBusMessage::createMethodCall(kService, kPath, kInterface, "GetCapabilities")), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        const QDBusPendingReply<QStringList> reply = *w;
        if (reply.isValid()) m_capabilities = reply.value();
        w->deleteLater();
    });
}

void DesktopNotifications::show(const QString& key, const Request& request) {
    if (!m_shownCounts.contains(key) && m_shownCounts.size() >= kMaxTrackedHints) m_shownCounts.clear();
    ++m_shownCounts[key];
    const QString imageHint = request.imagePath.isEmpty() ? QString() : QUrl::fromLocalFile(request.imagePath).toString();
    if (!m_imageHints.contains(key) && m_imageHints.size() >= kMaxTrackedHints) m_imageHints.clear();
    m_imageHints.insert(key, imageHint);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kInterface, "Notify");
    QVariantMap hints;
    if (!request.category.isEmpty()) hints["category"] = request.category;
    const QString desktopId = QGuiApplication::desktopFileName();
    hints["desktop-entry"] = desktopId.isEmpty() ? QStringLiteral("zalos") : desktopId;
    hints["urgency"] = static_cast<uchar>(request.urgency);
    if (request.inlineReply && !request.replyPlaceholder.isEmpty()) {
        hints["x-kde-reply-placeholder-text"] = request.replyPlaceholder;
    }
    if (!imageHint.isEmpty()) hints["image-path"] = imageHint;
    const uint replaces = m_ids.value(key, 0);
    const QString body = m_capabilities.contains(QStringLiteral("body-markup"))
        ? request.body.toHtmlEscaped()
        : request.body;
    msg << QStringLiteral("Zalos") << replaces << request.icon << request.title << body << actionList(request)
        << hints << request.timeoutMs;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, key](QDBusPendingCallWatcher* w) {
        const QDBusPendingReply<uint> reply = *w;
        if (reply.isValid()) remember(key, reply.value());
        w->deleteLater();
    });
}

void DesktopNotifications::close(const QString& key) {
    const uint id = m_ids.value(key, 0);
    if (id == 0) return;
    forget(id);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kInterface, "CloseNotification");
    msg << id;
    bus.asyncCall(msg);
}

}
