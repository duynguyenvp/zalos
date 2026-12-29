#pragma once

#include <QtQml/qqmlregistration.h>

#include "z_media_player.h"

namespace Zalos::Core::Media {

struct ZMediaPlayerForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Media::ZMediaPlayer)
    QML_NAMED_ELEMENT(ZMediaPlayer)
};

}
