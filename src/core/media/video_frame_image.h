#pragma once

#include "z_video_frame.h"

#include <QImage>

namespace Zalos::Core::Media {

bool canConvertVideoFrame(const ZVideoFrame& frame);
QImage convertVideoFrame(ZVideoFrame frame);
QImage convertVideoFrame(ZVideoFrame frame, QImage& backing);

}
