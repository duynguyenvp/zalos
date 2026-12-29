#include "platform/vulkan_probe.h"

namespace Zalos::Core::Platform::VulkanProbe {

Result probe(const QString&) {
    return {false, Issue::NotBuilt, QStringLiteral("not available on this platform")};
}

bool runSubprocess(const QString&, int) {
    return false;
}

}
