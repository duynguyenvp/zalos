#include "video_frame_image.h"

#include <algorithm>
#include <cstring>

namespace Zalos::Core::Media {

namespace {

constexpr int kShift = 16;
constexpr int kHalf = 1 << (kShift - 1);

struct Matrix {
    int yOffset;
    int y;
    int rv;
    int gu;
    int gv;
    int bu;
};

constexpr int fixed(double value) { return int(value * (1 << kShift) + 0.5); }

constexpr Matrix matrixOf(double kr, double kb, bool full) {
    const double yScale = full ? 1.0 : 255.0 / 219.0;
    const double cScale = full ? 1.0 : 255.0 / 224.0;
    const double kg = 1.0 - kr - kb;
    return {full ? 0 : 16, fixed(yScale), fixed(2.0 * (1.0 - kr) * cScale), fixed(2.0 * (1.0 - kb) * kb / kg * cScale),
            fixed(2.0 * (1.0 - kr) * kr / kg * cScale), fixed(2.0 * (1.0 - kb) * cScale)};
}

Matrix matrixFor(ZVideoFrame::ColorSpace space, ZVideoFrame::ColorRange range) {
    const bool full = range == ZVideoFrame::ColorRange::Full;
    return space == ZVideoFrame::ColorSpace::BT709 ? matrixOf(0.2126, 0.0722, full) : matrixOf(0.299, 0.114, full);
}

struct Chroma {
    int r;
    int g;
    int b;
};

inline uint channel(int value) { return uint(std::clamp(value >> kShift, 0, 255)); }

inline QRgb pixel(const Matrix& m, int luma, const Chroma& c) {
    const int y = (luma - m.yOffset) * m.y + kHalf;
    return 0xff000000u | (channel(y + c.r) << 16) | (channel(y + c.g) << 8) | channel(y + c.b);
}

template <int LumaStep, int ChromaStep>
void convertRow(const Matrix& m, QRgb* out, int width, const uchar* luma, const uchar* u, const uchar* v) {
    const auto chromaAt = [&](int pair) {
        const int cu = u[pair * ChromaStep] - 128;
        const int cv = v[pair * ChromaStep] - 128;
        return Chroma{m.rv * cv, -m.gu * cu - m.gv * cv, m.bu * cu};
    };
    const int pairs = width / 2;
    for (int i = 0; i < pairs; ++i) {
        const Chroma c = chromaAt(i);
        out[2 * i] = pixel(m, luma[2 * i * LumaStep], c);
        out[2 * i + 1] = pixel(m, luma[(2 * i + 1) * LumaStep], c);
    }
    if (width % 2 != 0) out[width - 1] = pixel(m, luma[(width - 1) * LumaStep], chromaAt(pairs));
}

bool isYuv(ZVideoFrame::PixelFormat format) {
    return format == ZVideoFrame::PixelFormat::YUV420P || format == ZVideoFrame::PixelFormat::NV12
           || format == ZVideoFrame::PixelFormat::YUYV || format == ZVideoFrame::PixelFormat::UYVY;
}

bool convertYuv(const ZVideoFrame& frame, QImage& image) {
    const Matrix m = matrixFor(frame.colorSpace(), frame.colorRange());
    const auto format = frame.pixelFormat();
    const bool planar = format == ZVideoFrame::PixelFormat::YUV420P;
    const bool packed = format == ZVideoFrame::PixelFormat::YUYV || format == ZVideoFrame::PixelFormat::UYVY;
    const uchar* base = frame.bits(0);
    if (!base || (!packed && !frame.bits(1)) || (planar && !frame.bits(2))) return false;
    const int width = image.width();
    for (int row = 0; row < image.height(); ++row) {
        auto* out = reinterpret_cast<QRgb*>(image.scanLine(row));
        const uchar* line = base + qsizetype(row) * frame.bytesPerLine(0);
        const qsizetype half = row / 2;
        if (planar) {
            convertRow<1, 1>(m, out, width, line, frame.bits(1) + half * frame.bytesPerLine(1),
                             frame.bits(2) + half * frame.bytesPerLine(2));
        } else if (!packed) {
            const uchar* chroma = frame.bits(1) + half * frame.bytesPerLine(1);
            convertRow<1, 2>(m, out, width, line, chroma, chroma + 1);
        } else if (format == ZVideoFrame::PixelFormat::YUYV) {
            convertRow<2, 4>(m, out, width, line, line + 1, line + 3);
        } else {
            convertRow<2, 4>(m, out, width, line + 1, line, line + 2);
        }
    }
    return true;
}

QImage::Format imageFormatOf(ZVideoFrame::PixelFormat format) {
    switch (format) {
    case ZVideoFrame::PixelFormat::RGB32: return QImage::Format_RGB32;
    case ZVideoFrame::PixelFormat::ARGB32: return QImage::Format_ARGB32;
    default: return QImage::Format_Invalid;
    }
}

}

bool canConvertVideoFrame(const ZVideoFrame& frame) {
    if (!frame.isValid()) return false;
    return isYuv(frame.pixelFormat()) || imageFormatOf(frame.pixelFormat()) != QImage::Format_Invalid;
}

QImage convertVideoFrame(ZVideoFrame frame) {
    QImage backing;
    return convertVideoFrame(std::move(frame), backing);
}

QImage convertVideoFrame(ZVideoFrame frame, QImage& backing) {
    if (!frame.isValid()) return {};
    if (isYuv(frame.pixelFormat())) {
        if (backing.size() != frame.size() || backing.format() != QImage::Format_RGB32 || !backing.isDetached()) {
            backing = QImage(frame.size(), QImage::Format_RGB32);
        }
        return (!backing.isNull() && convertYuv(frame, backing)) ? backing : QImage();
    }
    const QImage::Format imgFormat = imageFormatOf(frame.pixelFormat());
    if (imgFormat == QImage::Format_Invalid) return {};
    if (backing.size() != frame.size() || backing.format() != imgFormat || !backing.isDetached()) {
        backing = QImage(frame.size(), imgFormat);
    }
    if (backing.isNull()) return {};
    const int srcStride = frame.bytesPerLine(0);
    const int dstStride = int(backing.bytesPerLine());
    const int copyBytes = std::min(srcStride, dstStride);
    const uchar* src = frame.bits(0);
    if (!src || copyBytes <= 0) return {};
    for (int row = 0; row < frame.height(); ++row) {
        std::memcpy(backing.scanLine(row), src + qsizetype(row) * srcStride, size_t(copyBytes));
    }
    return backing;
}

}
