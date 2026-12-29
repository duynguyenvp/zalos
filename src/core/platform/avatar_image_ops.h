// SPDX-License-Identifier: MIT
#pragma once

#include <QImage>
#include <QRgb>
#include <QSize>
#include <QString>

class QIODevice;

namespace Zalos::Core::Platform::AvatarImageOps {

QImage decodeScaled(QIODevice* device, const QSize& targetSize, bool circular, QString* errorOut = nullptr);
QImage makeCircular(const QImage& source, int diameter);
qreal readableTintAlpha(const QImage& source, QRgb tint, qreal contrast);
void boxBlur(QImage& image, int radius);
QImage makeRounded(const QImage& source, const QSize& targetSize, int radius, bool topOnly,
                   bool crop, const QSize& boxSize, int blur = 0, QRgb tint = 0, int tintContrast = 0);

}
