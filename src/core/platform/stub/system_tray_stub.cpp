#include "../system_tray.h"

namespace Zalos::Core::Platform {

void SystemTrayController::registerDbusTypes() {}

bool SystemTrayController::isSystemTrayAvailable() {
    return false;
}

void SystemTrayController::refreshAvailabilityAsync() {
    setAvailable(false);
}

void SystemTrayController::shutdown() {
    ++m_probeGen;
    m_serviceName.clear();
    m_busObjectsRegistered = false;
    m_registered = false;
    setAvailable(false);
}

void SystemTrayController::setupDbus() {}

void SystemTrayController::registerWithWatcher() {}

void SystemTrayController::notifyMenuLayoutUpdated() {}

void SystemTrayController::notifySniIconChanged(bool overlayChanged) {
    Q_UNUSED(overlayChanged);
}

void SystemTrayController::notifySniToolTipChanged() {}

void SystemTrayController::broadcastLauncherUnreadCount() {}

}
