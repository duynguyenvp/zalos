// SPDX-License-Identifier: MIT
#include "system_tray_icon.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtEndian>

namespace Zalos::Core::Platform::TrayIcon {

namespace {

bool writeIconFile(const QString& path, const QByteArray& data) {
    QFile current(path);
    if (current.open(QIODevice::ReadOnly) && current.readAll() == data) return true;
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile out(path);
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    return out.open(QIODevice::WriteOnly) && out.write(data) == data.size() && out.commit();
}

}

QByteArray toSniArgb32(const QImage& image) {
    if (image.isNull()) return {};
    const QImage img = image.format() == QImage::Format_ARGB32
        ? image
        : image.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width();
    const int h = img.height();
    QByteArray out(w * h * 4, Qt::Uninitialized);
    auto* dst = reinterpret_cast<uchar*>(out.data());
    for (int y = 0; y < h; ++y) {
        const auto* src = reinterpret_cast<const quint32*>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            qToBigEndian<quint32>(src[x], dst);
            dst += 4;
        }
    }
    return out;
}

QImage dimmedImage(const QImage& source) {
    QImage out = source.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x) {
            const int gray = qGray(line[x]);
            line[x] = qRgba(gray, gray, gray, qAlpha(line[x]) * 6 / 10);
        }
    }
    return out;
}

QImage symbolicIconImage(const QColor& tint) {
    constexpr int kSize = 64;
    const QImage mark = QIcon(QStringLiteral(":/Zalos/assets/icons/zalos-symbolic.svg"))
                            .pixmap(kSize, kSize).toImage().convertToFormat(QImage::Format_ARGB32);
    if (mark.isNull() || mark.size().isEmpty()) return {};
    QImage tinted = mark.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&tinted);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(tinted.rect(), tint);
    painter.end();
    return tinted;
}

QString installSymbolicIcon(const QString& baseDir) {
    if (baseDir.isEmpty()) return {};
    QFile source(QStringLiteral(":/Zalos/assets/icons/zalos-symbolic.svg"));
    if (!source.open(QIODevice::ReadOnly)) return {};
    const QByteArray svg = source.readAll();
    const QByteArray indexTheme = "[Icon Theme]\nName=Zalos Tray\nComment=Zalos symbolic tray icon\n"
                                  "Directories=scalable/apps\n\n[scalable/apps]\nSize=16\nMinSize=8\nMaxSize=512\n"
                                  "Type=Scalable\nContext=Applications\n";
    const QString themeDir = baseDir + QStringLiteral("/zalos-tray");
    if (!writeIconFile(themeDir + QStringLiteral("/index.theme"), indexTheme)) return {};
    if (!writeIconFile(themeDir + QStringLiteral("/scalable/apps/zalos-symbolic.svg"), svg)) return {};
    if (!writeIconFile(baseDir + QStringLiteral("/zalos-symbolic.svg"), svg)) return {};
    return baseDir;
}

bool installUserSymbolicIcon(const char* symbolicIconName) {
    QFile source(QStringLiteral(":/Zalos/assets/icons/zalos-symbolic.svg"));
    if (!source.open(QIODevice::ReadOnly)) return false;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                        + QStringLiteral("/icons/hicolor/scalable/apps");
    return writeIconFile(dir + QLatin1Char('/') + QString::fromLatin1(symbolicIconName) + QStringLiteral(".svg"),
                         source.readAll());
}

QImage createBadgeImage(QImage& baseImage, const BadgeParams& params) {
    if (baseImage.isNull() && params.monochrome) {
        baseImage = symbolicIconImage(params.panelDark ? QColor(QStringLiteral("#FFFFFF")) : QColor(QStringLiteral("#2E3436")));
    }
    if (baseImage.isNull()) {
        QIcon baseIcon(QStringLiteral(":/Zalos/assets/icons/zalos.svg"));
        QImage base = baseIcon.pixmap(64, 64).toImage().convertToFormat(QImage::Format_ARGB32);
        if (base.isNull() || base.size().isEmpty()) {
            base = QImage(64, 64, QImage::Format_ARGB32);
            base.fill(Qt::transparent);
            QPainter p(&base);
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(QColor("#0068FF"));
            p.setPen(Qt::NoPen);
            p.drawEllipse(4, 4, 56, 56);
            p.setPen(Qt::white);
            QFont f = p.font();
            f.setPixelSize(34);
            f.setBold(true);
            p.setFont(f);
            p.drawText(QRect(4, 4, 56, 56), Qt::AlignCenter, QStringLiteral("Z"));
        }
        baseImage = base;
    }
    const bool inCall = !params.callPhase.isEmpty() && params.callPhase != QLatin1String("ended");
    if (params.overlayOnly && params.count <= 0 && !params.antiPeeking && !inCall) return {};
    QImage image = baseImage.copy();
    if (params.overlayOnly) image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);

    if (params.count > 0) {
        const QString badgeText = (params.count > 99) ? QStringLiteral("99+") : QString::number(params.count);

        const int fontSize = (badgeText.length() >= 3) ? 22 : (badgeText.length() == 2 ? 26 : 28);
        QFont badgeFont = painter.font();
        badgeFont.setPixelSize(fontSize);
        badgeFont.setBold(true);
        badgeFont.setStyleStrategy(QFont::PreferAntialias);
        painter.setFont(badgeFont);

        QFontMetrics fm(badgeFont);
        const int textWidth = fm.horizontalAdvance(badgeText);
        const int badgeHeight = 40;
        const int badgeWidth = qMin(62, qMax(badgeHeight, textWidth + 16));

        const int badgeRight = 64;
        const int badgeBottom = 64;
        const int badgeX = qMax(2, badgeRight - badgeWidth);
        const int badgeY = badgeBottom - badgeHeight;
        const QRectF badgeRect(badgeX, badgeY, badgeWidth, badgeHeight);

        const QColor badgeColor = (params.hasMentions || !params.mutedOnly) ? QColor("#EF4444") : QColor("#6B7280");

        painter.setBrush(badgeColor);
        painter.setPen(QPen(QColor(15, 23, 42, 230), 2.0));
        painter.drawRoundedRect(badgeRect, badgeHeight / 2.0, badgeHeight / 2.0);

        painter.setPen(Qt::white);
        painter.drawText(badgeRect, Qt::AlignCenter, badgeText);
    }

    if (params.antiPeeking) {
        painter.setBrush(QColor("#081B3A"));
        painter.setPen(QPen(Qt::white, 2));
        painter.drawEllipse(2, 36, 26, 26);
        painter.setPen(QPen(Qt::white, 2.2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QRectF(8, 44.5, 14, 9));
        painter.drawEllipse(QRectF(13, 47, 4, 4));
        painter.drawLine(QPointF(7, 56), QPointF(23, 42));
    }

    if (inCall) {
        const QColor callColor = params.callPhase == QLatin1String("connected") ? QColor("#22C55E") : QColor("#F59E0B");
        painter.setBrush(callColor);
        painter.setPen(QPen(QColor(15, 23, 42, 230), 2.0));
        painter.drawEllipse(QRectF(36, 2, 26, 26));
        QPainterPath handset;
        handset.moveTo(43.5, 11.5);
        handset.quadTo(44.5, 17.5, 51.5, 19.5);
        handset.lineTo(54.0, 17.2);
        handset.lineTo(51.8, 15.6);
        handset.lineTo(50.2, 16.8);
        handset.quadTo(47.2, 15.5, 45.8, 12.6);
        handset.lineTo(47.0, 11.0);
        handset.lineTo(45.4, 9.0);
        handset.closeSubpath();
        painter.setBrush(Qt::white);
        painter.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPath(handset);
    }

    return image;
}

}
