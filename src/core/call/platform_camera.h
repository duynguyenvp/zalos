// SPDX-License-Identifier: MIT
#pragma once

#include "core/media/z_video_frame.h"

#include <QList>
#include <QString>

#include <functional>
#include <memory>

class QObject;

namespace Zalos::Core::Call {

struct CameraDeviceInfo {
    QString id;
    QString label;
    bool isIr{false};
};

class IPlatformCamera {
public:
    using FrameCallback = std::function<void(const Media::ZVideoFrame& frame)>;
    using ErrorCallback = std::function<void(const QString& reason)>;

    virtual ~IPlatformCamera() = default;
    virtual bool open(const QString& preferredId, bool wantBig, QString* error) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual void setFrameCallback(FrameCallback cb) = 0;
    virtual void setErrorCallback(ErrorCallback cb) = 0;
};

QList<CameraDeviceInfo> enumeratePlatformCameras();
bool platformCameraAvailable();
std::unique_ptr<IPlatformCamera> createPlatformCamera(QObject* parent = nullptr);

}
