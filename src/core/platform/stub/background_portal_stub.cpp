#include "platform/background_portal.h"

namespace Zalos::Core::Platform {

void BackgroundPortal::clearRequest() {
    m_requestPath.clear();
}

void BackgroundPortal::requestAutostart(bool, const QString&) {
    emit finished(false, false);
}

void BackgroundPortal::onResponse(uint, const QVariantMap&) {
    clearRequest();
}

}
