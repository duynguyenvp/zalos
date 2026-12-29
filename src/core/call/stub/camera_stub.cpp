// SPDX-License-Identifier: MIT
#include "../platform_camera.h"

namespace Zalos::Core::Call {

QList<CameraDeviceInfo> enumeratePlatformCameras() {
    return {};
}

bool platformCameraAvailable() {
    return false;
}

std::unique_ptr<IPlatformCamera> createPlatformCamera(QObject*) {
    return nullptr;
}

}
