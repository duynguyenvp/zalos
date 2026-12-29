#include "../print_portal.h"

namespace Zalos::Core::Platform {

void PrintPortal::print(const QImage& image, const QString& title) {
    Q_UNUSED(title);
    if (busy() || image.isNull()) return;
    m_image = image;
    finish(Result::NoPrinter);
}

void PrintPortal::onPrepareResponse(uint response, const QVariantMap& results) {
    Q_UNUSED(response);
    Q_UNUSED(results);
}

void PrintPortal::onPrintResponse(uint response, const QVariantMap& results) {
    Q_UNUSED(response);
    Q_UNUSED(results);
}

void PrintPortal::printWithLp() {
    finish(Result::NoPrinter);
}

}
