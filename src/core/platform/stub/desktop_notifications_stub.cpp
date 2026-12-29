#include "../desktop_notifications.h"

namespace Zalos::Core::Platform {

DesktopNotifications::DesktopNotifications(QObject* parent) : QObject(parent) {}

void DesktopNotifications::show(const QString& key, const Request& request) {
    Q_UNUSED(key);
    Q_UNUSED(request);
}

void DesktopNotifications::close(const QString& key) {
    Q_UNUSED(key);
}

}
