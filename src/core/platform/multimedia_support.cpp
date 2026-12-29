#include "multimedia_support.h"

#include "core/media/ffmpeg_lazy.h"

namespace Zalos::Core::Platform::MultimediaSupport {

bool available() {
    if (qEnvironmentVariableIsSet("ZALOS_NO_MULTIMEDIA")) return false;
    return Media::ffmpegAvailable();
}

QString unavailableReason() {
    if (qEnvironmentVariableIsSet("ZALOS_NO_MULTIMEDIA")) return QStringLiteral("disabled by ZALOS_NO_MULTIMEDIA");
    const auto& api = Media::loadFFmpeg();
    return api.loaded ? QString() : api.error;
}

}
