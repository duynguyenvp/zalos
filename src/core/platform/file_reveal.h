#pragma once

#include <QString>
#include <functional>

class QObject;

namespace Zalos::Core::Platform {

void revealInFileManager(QObject* context, const QString& path, std::function<void(const QString&)> fallbackOpenDir);

}
