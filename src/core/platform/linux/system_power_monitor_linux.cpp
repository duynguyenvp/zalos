#include "core/platform/system_power_monitor.h"

#include <QDBusConnection>

namespace Zalos::Core::Platform {

SystemPowerMonitor::SystemPowerMonitor(QObject* parent) : QObject(parent) {}

void SystemPowerMonitor::start() {
    QDBusConnection::systemBus().connect(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
                                         QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("PrepareForSleep"),
                                         this, SIGNAL(prepareForSleep(bool)));
    QDBusConnection::systemBus().connect(QStringLiteral("org.freedesktop.NetworkManager"), QStringLiteral("/org/freedesktop/NetworkManager"),
                                         QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"),
                                         this, SIGNAL(networkManagerPropertiesChanged(QString,QVariantMap,QStringList)));
}

}
