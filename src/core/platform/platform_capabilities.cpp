#include "platform_capabilities.h"

namespace Zalos::Core::Platform {

const PlatformCapabilities& platformCapabilities() {
#ifdef ZALOS_PLATFORM_LINUX
    static const PlatformCapabilities caps{
        .hasTray = true,
        .hasDesktopScreenshot = true,
        .hasAutostart = true,
        .hasPrint = true,
        .hasCustomWindowFrame = true,
        .hasBrowserSessionImport = true,
        .isMobile = false,
    };
#elif defined(__ANDROID__) || defined(TARGET_OS_IPHONE)
    static const PlatformCapabilities caps{
        .hasTray = false,
        .hasDesktopScreenshot = false,
        .hasAutostart = false,
        .hasPrint = false,
        .hasCustomWindowFrame = false,
        .hasBrowserSessionImport = false,
        .isMobile = true,
    };
#else
    static const PlatformCapabilities caps{
        .hasTray = false,
        .hasDesktopScreenshot = false,
        .hasAutostart = false,
        .hasPrint = false,
        .hasCustomWindowFrame = false,
        .hasBrowserSessionImport = false,
        .isMobile = false,
    };
#endif
    return caps;
}

}
