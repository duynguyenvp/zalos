// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QString>

namespace Zalos::Core::Platform::TrayIcon {

struct BadgeParams {
    int count{0};
    bool hasMentions{false};
    bool mutedOnly{false};
    bool overlayOnly{false};
    bool antiPeeking{false};
    bool monochrome{false};
    bool panelDark{false};
    QString callPhase;
};

QByteArray toSniArgb32(const QImage& image);
QImage dimmedImage(const QImage& source);
QImage symbolicIconImage(const QColor& tint);
QString installSymbolicIcon(const QString& baseDir);
bool installUserSymbolicIcon(const char* symbolicIconName);
QImage createBadgeImage(QImage& baseImage, const BadgeParams& params);

}
