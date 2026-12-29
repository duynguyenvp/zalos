#include "platform/leftover_mounts.h"

namespace Zalos::Core::Platform {

QList<LeftoverMount> LeftoverMounts::find(const QString&, const QString&) {
    return {};
}

int LeftoverMounts::release(const QString&) {
    return 0;
}

}
