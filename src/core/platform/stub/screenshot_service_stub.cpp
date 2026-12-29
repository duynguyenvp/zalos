#include "platform/screenshot_service.h"

namespace Zalos::Core::Platform {

void ScreenshotService::executeRegionCapture() {
    captureViaPortal();
}

void ScreenshotService::captureViaPortal() {
    if (!tryScreenGrabFallback(L(QStringLiteral("Đã chụp toàn màn hình"), QStringLiteral("Captured full screen")))) {
        finishCaptureFailed(L(QStringLiteral("Chụp vùng màn hình chưa được hỗ trợ trên nền tảng này"),
                              QStringLiteral("Region screenshot is not available on this platform")));
    }
}

void ScreenshotService::onPortalResponse(uint, const QVariantMap&) {
    disconnectPortal();
}

void ScreenshotService::disconnectPortal() {
    m_portalRequestPath.clear();
}

}
