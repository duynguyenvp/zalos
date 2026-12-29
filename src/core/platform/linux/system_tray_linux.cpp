#include "../system_tray.h"
#include "system_tray_dbus.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <atomic>

namespace Zalos::Core::Platform {

namespace {
std::atomic<quint64> g_sniSeq{0};
}

void SystemTrayController::registerDbusTypes() {
    Detail::registerTrayDbusTypes();
}

bool SystemTrayController::isSystemTrayAvailable() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    const QDBusMessage msg = Detail::hostRegisteredQuery();
    const QDBusReply<QDBusVariant> reply = bus.call(msg, QDBus::Block, 200);
    return reply.isValid() && reply.value().variant().toBool();
}

void SystemTrayController::refreshAvailabilityAsync() {
    const quint64 gen = ++m_probeGen;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        setAvailable(false);
        return;
    }
    const QDBusMessage msg = Detail::hostRegisteredQuery();
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg, 200), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, gen](QDBusPendingCallWatcher* call) {
        call->deleteLater();
        if (gen != m_probeGen) return;
        const QDBusPendingReply<QDBusVariant> reply(*call);
        setAvailable(!reply.isError() && reply.value().variant().toBool());
    });
}

void SystemTrayController::shutdown() {
    ++m_probeGen;
    if (m_watcher) {
        m_watcher->disconnect(this);
        m_watcher->deleteLater();
        m_watcher = nullptr;
    }
    if (m_busObjectsRegistered) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            bus.disconnect(QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("/StatusNotifierWatcher"),
                           QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("StatusNotifierHostRegistered"),
                           this, SLOT(registerWithWatcher()));
            bus.disconnect(QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("/StatusNotifierWatcher"),
                           QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("StatusNotifierHostUnregistered"),
                           this, SLOT(registerWithWatcher()));
            bus.unregisterObject(QStringLiteral("/StatusNotifierItem"));
            bus.unregisterObject(QStringLiteral("/MenuBar"));
            if (!m_serviceName.isEmpty()) bus.unregisterService(m_serviceName);
        }
        m_busObjectsRegistered = false;
    }
    m_serviceName.clear();
    m_registered = false;
    setAvailable(false);
}

void SystemTrayController::setupDbus() {
    registerDbusTypes();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;

    m_sniAdaptor = new Detail::StatusNotifierAdaptor(this);
    m_menuAdaptor = new Detail::DbusMenuAdaptor(this);

    const bool sniOk = bus.registerObject(QStringLiteral("/StatusNotifierItem"), this,
                                          QDBusConnection::ExportAdaptors);
    const bool menuOk = bus.registerObject(QStringLiteral("/MenuBar"), this,
                                           QDBusConnection::ExportAdaptors);
    m_busObjectsRegistered = sniOk || menuOk;
    if (!sniOk) return;

    const QString candidate = QStringLiteral("org.kde.StatusNotifierItem-%1-%2")
                                  .arg(QCoreApplication::applicationPid())
                                  .arg(++g_sniSeq);
    if (bus.registerService(candidate)) m_serviceName = candidate;

    m_watcher = new QDBusServiceWatcher(QStringLiteral("org.kde.StatusNotifierWatcher"), bus,
                                        QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForOwnerChange,
                                        this);
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &SystemTrayController::registerWithWatcher);
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString&, const QString&, const QString& newOwner) {
                m_registered = false;
                if (newOwner.isEmpty()) {
                    ++m_probeGen;
                    setAvailable(false);
                    return;
                }
                registerWithWatcher();
            });
    bus.connect(QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("/StatusNotifierWatcher"),
                QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("StatusNotifierHostRegistered"),
                this, SLOT(registerWithWatcher()));
    bus.connect(QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("/StatusNotifierWatcher"),
                QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("StatusNotifierHostUnregistered"),
                this, SLOT(registerWithWatcher()));
    registerWithWatcher();
}

void SystemTrayController::registerWithWatcher() {
    refreshAvailabilityAsync();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !m_busObjectsRegistered) return;
    const QString arg = m_serviceName.isEmpty() ? QStringLiteral("/StatusNotifierItem") : m_serviceName;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("/StatusNotifierWatcher"),
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("RegisterStatusNotifierItem"));
    msg << arg;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg, 200), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* call) {
        if (m_busObjectsRegistered) m_registered = !call->isError();
        call->deleteLater();
    });
}

void SystemTrayController::notifyMenuLayoutUpdated() {
    if (m_menuAdaptor && m_busObjectsRegistered) emit m_menuAdaptor->LayoutUpdated(m_menuRevision, 0);
}

void SystemTrayController::notifySniIconChanged(bool overlayChanged) {
    if (m_sniAdaptor && m_busObjectsRegistered) {
        emit m_sniAdaptor->NewIcon();
        if (overlayChanged) emit m_sniAdaptor->NewOverlayIcon();
    }
}

void SystemTrayController::notifySniToolTipChanged() {
    if (m_sniAdaptor && m_busObjectsRegistered) emit m_sniAdaptor->NewToolTip();
}

void SystemTrayController::broadcastLauncherUnreadCount() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;
    QDBusMessage signal = QDBusMessage::createSignal(
        QStringLiteral("/com/canonical/unity/launcherentry/zalos"),
        QStringLiteral("com.canonical.Unity.LauncherEntry"),
        QStringLiteral("Update"));
    QVariantMap properties;
    properties.insert(QStringLiteral("count"), qint64(m_unreadCount));
    properties.insert(QStringLiteral("count-visible"), m_unreadCount > 0);
    properties.insert(QStringLiteral("urgent"), m_hasMentions);
    if (m_launcherDesktopFiles.isEmpty()) m_launcherDesktopFiles = launcherDesktopFiles();
    for (const QString& desktopFile : std::as_const(m_launcherDesktopFiles)) {
        QDBusMessage copy = signal;
        copy << QStringLiteral("application://") + desktopFile << properties;
        bus.send(copy);
    }
}

}
