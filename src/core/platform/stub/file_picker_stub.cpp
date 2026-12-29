#include "../file_picker.h"

namespace Zalos::Core::Platform {

FilePicker::~FilePicker() = default;

bool FilePicker::openWithPortal() {
    return false;
}

void FilePicker::onPortalResponse(uint response, const QVariantMap& results) {
    Q_UNUSED(response);
    Q_UNUSED(results);
}

bool FilePicker::openWithHelper() {
    return false;
}

void FilePicker::disconnectPortal() {}

}
