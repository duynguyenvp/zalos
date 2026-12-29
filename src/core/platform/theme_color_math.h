// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QRgb>

#include <initializer_list>

namespace Zalos::Core::Platform::ThemeColorMath {

struct OklabColor {
    double L{0.0};
    double a{0.0};
    double b{0.0};
};

double srgbToLinear(double c);
double linearToSrgb(double c);
double relativeLuminance(const QColor& c);
QColor compositeOver(const QColor& fg, const QColor& bg);
QColor tintLightBase(QRgb baseRgba, const QColor& accent, double ratio);
OklabColor rgbToOklab(const QColor& c);
bool oklabToLinearRgb(double L, double a, double b, double* outR, double* outG, double* outB);
double contrastRatio(const QColor& fg, const QColor& bg);
double oklabLightness(const QColor& color);
QColor liftLightness(const QColor& color, double deltaL);
QColor ensureContrast(const QColor& fg, const QColor& bg, double minRatio, bool preferLighter);
QColor mixUntilContrast(const QColor& base, const QColor& ink, std::initializer_list<QColor> regions, double target);

}
