#include "desktop_notifications.h"

namespace Zalos::Core::Platform {

QStringList DesktopNotifications::actionList(const Request& request) const {
    QStringList actions;
    for (const auto& action : request.actions) actions << action.first << action.second;
    if (request.inlineReply && supportsInlineReply()) {
        actions << QStringLiteral("inline-reply") << request.replyPlaceholder;
    }
    return actions;
}

void DesktopNotifications::closeAll() {
    const QStringList keys = m_ids.keys();
    for (const QString& key : keys) close(key);
    m_shownCounts.clear();
    m_imageHints.clear();
}

void DesktopNotifications::remember(const QString& key, uint id) {
    const uint old = m_ids.value(key, 0);
    if (old != 0 && old != id) m_keys.remove(old);
    m_ids.insert(key, id);
    m_keys.insert(id, key);
}

void DesktopNotifications::forget(uint id) {
    const QString key = m_keys.take(id);
    if (!key.isEmpty() && m_ids.value(key) == id) {
        m_ids.remove(key);
        m_shownCounts.remove(key);
        m_imageHints.remove(key);
    }
    m_tokens.remove(id);
}

void DesktopNotifications::onActionInvoked(uint id, const QString& action) {
    const QString key = m_keys.value(id);
    if (key.isEmpty() || action == QLatin1String("inline-reply")) return;
    const QString token = m_tokens.take(id);
    emit actionInvoked(key, action, token);
}

void DesktopNotifications::onReplied(uint id, const QString& text) {
    const QString key = m_keys.value(id);
    if (key.isEmpty() || text.trimmed().isEmpty()) return;
    emit replied(key, text);
}

void DesktopNotifications::onActivationToken(uint id, const QString& token) {
    if (m_keys.contains(id)) m_tokens.insert(id, token);
}

void DesktopNotifications::onClosed(uint id, uint reason) {
    Q_UNUSED(reason);
    forget(id);
}

}
