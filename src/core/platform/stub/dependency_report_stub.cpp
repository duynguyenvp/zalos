#include "platform/dependency_report.h"

namespace Zalos::Core::Platform::DependencyReport {

Line checkDbusSession() {
    return {QStringLiteral("dbus-session"), QStringLiteral("not applicable")};
}

}
