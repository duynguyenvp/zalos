#include "core/platform/file_reveal.h"

#include <QFileInfo>

namespace Zalos::Core::Platform {

void revealInFileManager(QObject*, const QString& path, std::function<void(const QString&)> fallbackOpenDir) {
    if (fallbackOpenDir) fallbackOpenDir(QFileInfo(path).absolutePath());
}

}
