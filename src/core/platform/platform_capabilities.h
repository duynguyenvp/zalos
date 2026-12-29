#pragma once

namespace Zalos::Core::Platform {

struct PlatformCapabilities {
    bool hasTray{false};
    bool hasDesktopScreenshot{false};
    bool hasAutostart{false};
    bool hasPrint{false};
    bool hasCustomWindowFrame{false};
    bool hasBrowserSessionImport{false};
    bool isMobile{false};
};

const PlatformCapabilities& platformCapabilities();

}
