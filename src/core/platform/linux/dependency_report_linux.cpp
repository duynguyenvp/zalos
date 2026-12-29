#include "platform/dependency_report.h"

#include <QDBusConnection>

namespace Zalos::Core::Platform::DependencyReport {

Line checkDbusSession() {
    const bool connected = QDBusConnection::sessionBus().isConnected();
    return {QStringLiteral("dbus-session"), connected ? QStringLiteral("yes") : QStringLiteral("missing")};
}

}
