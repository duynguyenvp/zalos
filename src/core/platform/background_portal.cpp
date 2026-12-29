#include "background_portal.h"

#include <QFile>

namespace Zalos::Core::Platform {

BackgroundPortal::BackgroundPortal(QObject* parent) : QObject(parent) {}

bool BackgroundPortal::inFlatpak() {
    return QFile::exists(QStringLiteral("/.flatpak-info"));
}

}
