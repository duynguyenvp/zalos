// SPDX-License-Identifier: MIT
#include "../platform_camera.h"

#include "../camera_sender.h"
#include "core/media/media_utils.h"

#include <QDir>
#include <QObject>
#include <QSize>
#include <QSocketNotifier>

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

namespace Zalos::Core::Call {

namespace {

int xioctl(int fd, unsigned long req, void* arg) {
    int rc = 0;
    do {
        rc = ::ioctl(fd, req, arg);
    } while (rc == -1 && errno == EINTR);
    return rc;
}

int pixFmtRank(quint32 fourcc) {
    switch (fourcc) {
    case V4L2_PIX_FMT_YUV420: return 0;
    case V4L2_PIX_FMT_NV12: return 1;
    case V4L2_PIX_FMT_YUYV: return 2;
    case V4L2_PIX_FMT_UYVY: return 3;
    case V4L2_PIX_FMT_MJPEG: return 4;
    default: return 10;
    }
}

float maxFpsFor(int fd, quint32 pixFmt, quint32 w, quint32 h) {
    struct v4l2_frmivalenum fi{};
    fi.pixel_format = pixFmt;
    fi.width = w;
    fi.height = h;
    float best = 0.0f;
    while (xioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &fi) == 0) {
        if (fi.type == V4L2_FRMIVAL_TYPE_DISCRETE && fi.discrete.numerator > 0) {
            best = std::max(best, float(fi.discrete.denominator) / float(fi.discrete.numerator));
        } else if (fi.type == V4L2_FRMIVAL_TYPE_STEPWISE || fi.type == V4L2_FRMIVAL_TYPE_CONTINUOUS) {
            if (fi.stepwise.min.numerator > 0) {
                best = std::max(best, float(fi.stepwise.min.denominator) / float(fi.stepwise.min.numerator));
            }
            break;
        }
        ++fi.index;
    }
    return best;
}

struct V4l2PickedMode {
    quint32 pixFmt{0};
    QSize size;
    int rank{10};
    float fps{0.0f};
};

V4l2PickedMode pickV4l2Mode(int fd, bool wantBig) {
    QList<V4l2PickedMode> modes;
    QList<CameraFormatChoice> choices;
    struct v4l2_fmtdesc fmt{};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    while (xioctl(fd, VIDIOC_ENUM_FMT, &fmt) == 0) {
        const int rank = pixFmtRank(fmt.pixelformat);
        if (rank < 10) {
            struct v4l2_frmsizeenum fs{};
            fs.pixel_format = fmt.pixelformat;
            while (xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &fs) == 0) {
                if (fs.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
                    const QSize sz(int(fs.discrete.width), int(fs.discrete.height));
                    const float fps = maxFpsFor(fd, fmt.pixelformat, fs.discrete.width, fs.discrete.height);
                    modes.append({fmt.pixelformat, sz, rank, fps});
                    choices.append({sz, rank, fps});
                } else if (fs.type == V4L2_FRMSIZE_TYPE_STEPWISE || fs.type == V4L2_FRMSIZE_TYPE_CONTINUOUS) {
                    const QSize sz(wantBig ? 1280 : 640, wantBig ? 720 : 360);
                    modes.append({fmt.pixelformat, sz, rank, 30.0f});
                    choices.append({sz, rank, 30.0f});
                    break;
                }
                ++fs.index;
            }
        }
        ++fmt.index;
    }
    const int idx = CameraSender::pickCameraFormat(choices, wantBig);
    if (idx >= 0) return modes.at(idx);
    return {V4L2_PIX_FMT_YUYV, wantBig ? QSize(1280, 720) : QSize(640, 360), 2, 30.0f};
}

class V4l2CameraLinux final : public IPlatformCamera {
public:
    explicit V4l2CameraLinux(QObject* parent) : m_parent(parent) {}

    ~V4l2CameraLinux() override {
        close();
    }

    bool open(const QString& preferredId, bool wantBig, QString* error) override {
        if (m_fd >= 0) return true;
        const auto devs = enumeratePlatformCameras();
        QString path;
        if (!preferredId.isEmpty()) {
            for (const auto& dev : devs) {
                if (dev.id == preferredId || dev.label == preferredId) {
                    path = dev.id;
                    break;
                }
            }
        }
        if (path.isEmpty()) {
            for (const auto& dev : devs) {
                if (!dev.isIr) {
                    path = dev.id;
                    break;
                }
            }
        }
        if (path.isEmpty() && !devs.isEmpty()) path = devs.first().id;
        if (path.isEmpty()) {
            if (error) *error = QStringLiteral("no_camera");
            return false;
        }

        const int fd = ::open(path.toLocal8Bit().constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            if (error) *error = QStringLiteral("camera_error");
            return false;
        }

        const V4l2PickedMode mode = pickV4l2Mode(fd, wantBig);
        struct v4l2_format fmt{};
        fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        fmt.fmt.pix.width = quint32(mode.size.width());
        fmt.fmt.pix.height = quint32(mode.size.height());
        fmt.fmt.pix.pixelformat = mode.pixFmt;
        fmt.fmt.pix.field = V4L2_FIELD_ANY;
        if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0) {
            ::close(fd);
            if (error) *error = QStringLiteral("camera_error");
            return false;
        }

        struct v4l2_requestbuffers req{};
        req.count = 4;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd, VIDIOC_REQBUFS, &req) < 0 || req.count == 0) {
            ::close(fd);
            if (error) *error = QStringLiteral("camera_error");
            return false;
        }

        m_fd = fd;
        m_pixFmt = fmt.fmt.pix.pixelformat;
        m_width = int(fmt.fmt.pix.width);
        m_height = int(fmt.fmt.pix.height);
        m_stride = int(fmt.fmt.pix.bytesperline);
        m_buffers.reserve(req.count);

        for (quint32 i = 0; i < req.count; ++i) {
            struct v4l2_buffer buf{};
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory = V4L2_MEMORY_MMAP;
            buf.index = i;
            if (xioctl(fd, VIDIOC_QUERYBUF, &buf) < 0) {
                close();
                if (error) *error = QStringLiteral("camera_error");
                return false;
            }
            void* mapped = ::mmap(nullptr, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, buf.m.offset);
            if (mapped == MAP_FAILED) {
                close();
                if (error) *error = QStringLiteral("camera_error");
                return false;
            }
            m_buffers.push_back({mapped, buf.length});
            if (xioctl(fd, VIDIOC_QBUF, &buf) < 0) {
                close();
                if (error) *error = QStringLiteral("camera_error");
                return false;
            }
        }

        enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_STREAMON, &type) < 0) {
            close();
            if (error) *error = QStringLiteral("camera_error");
            return false;
        }
        m_streaming = true;

        m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, m_parent);
        QObject::connect(m_notifier, &QSocketNotifier::activated, m_notifier, [this]() {
            readFrame();
        });
        return true;
    }

    void close() override {
        if (m_notifier) {
            m_notifier->setEnabled(false);
            m_notifier->deleteLater();
            m_notifier = nullptr;
        }
        if (m_fd >= 0) {
            if (m_streaming) {
                enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
                xioctl(m_fd, VIDIOC_STREAMOFF, &type);
                m_streaming = false;
            }
            for (const auto& buf : m_buffers) {
                if (buf.data && buf.data != MAP_FAILED) ::munmap(buf.data, buf.length);
            }
            m_buffers.clear();
            ::close(m_fd);
            m_fd = -1;
        }
        m_pixFmt = 0;
        m_width = 0;
        m_height = 0;
        m_stride = 0;
    }

    bool isOpen() const override {
        return m_fd >= 0;
    }

    void setFrameCallback(FrameCallback cb) override {
        m_onFrame = std::move(cb);
    }

    void setErrorCallback(ErrorCallback cb) override {
        m_onError = std::move(cb);
    }

private:
    struct MmapBuffer {
        void* data{nullptr};
        size_t length{0};
    };

    void readFrame() {
        if (m_fd < 0) return;
        struct v4l2_buffer buf{};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (xioctl(m_fd, VIDIOC_DQBUF, &buf) < 0) {
            if (errno == EAGAIN) return;
            auto onError = m_onError;
            if (onError) onError(QStringLiteral("camera_error"));
            return;
        }
        Media::ZVideoFrame frame;
        if (buf.index < m_buffers.size() && buf.bytesused > 0) {
            const auto* data = static_cast<const uchar*>(m_buffers[buf.index].data);
            const QSize sz(m_width, m_height);
            if (m_pixFmt == V4L2_PIX_FMT_YUV420) {
                const int yStride = m_stride > 0 ? m_stride : m_width;
                const int uvStride = yStride / 2;
                const uchar* u = data + qsizetype(yStride) * m_height;
                const uchar* v = u + qsizetype(uvStride) * ((m_height + 1) / 2);
                frame = Media::ZVideoFrame::fromYuv420p(sz, data, yStride, u, uvStride, v, uvStride);
            } else if (m_pixFmt == V4L2_PIX_FMT_NV12) {
                const int yStride = m_stride > 0 ? m_stride : m_width;
                const uchar* uv = data + qsizetype(yStride) * m_height;
                frame = Media::ZVideoFrame::fromNv12(sz, data, yStride, uv, yStride);
            } else if (m_pixFmt == V4L2_PIX_FMT_YUYV) {
                const int stride = m_stride > 0 ? m_stride : m_width * 2;
                frame = Media::ZVideoFrame::fromPacked(sz, Media::ZVideoFrame::PixelFormat::YUYV, data, stride);
            } else if (m_pixFmt == V4L2_PIX_FMT_UYVY) {
                const int stride = m_stride > 0 ? m_stride : m_width * 2;
                frame = Media::ZVideoFrame::fromPacked(sz, Media::ZVideoFrame::PixelFormat::UYVY, data, stride);
            } else if (m_pixFmt == V4L2_PIX_FMT_MJPEG) {
                const QImage img = QImage::fromData(data, int(buf.bytesused), "JPG");
                if (!img.isNull()) frame = Media::ZVideoFrame::fromImage(img);
            }
        }
        xioctl(m_fd, VIDIOC_QBUF, &buf);
        if (!frame.isValid()) return;
        if (m_onFrame) m_onFrame(frame);
    }

    QObject* m_parent{nullptr};
    int m_fd{-1};
    quint32 m_pixFmt{0};
    int m_width{0};
    int m_height{0};
    int m_stride{0};
    bool m_streaming{false};
    std::vector<MmapBuffer> m_buffers;
    QSocketNotifier* m_notifier{nullptr};
    FrameCallback m_onFrame;
    ErrorCallback m_onError;
};

}

QList<CameraDeviceInfo> enumeratePlatformCameras() {
    QList<CameraDeviceInfo> out;
    const QDir dev(QStringLiteral("/dev"));
    const QStringList entries = dev.entryList({QStringLiteral("video*")}, QDir::System, QDir::Name);
    for (const QString& entry : entries) {
        const QString path = dev.filePath(entry);
        const int fd = ::open(path.toLocal8Bit().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        struct v4l2_capability cap{};
        const int rc = xioctl(fd, VIDIOC_QUERYCAP, &cap);
        ::close(fd);
        if (rc < 0) continue;
        const quint32 caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps : cap.capabilities;
        if (!(caps & V4L2_CAP_VIDEO_CAPTURE) || !(caps & V4L2_CAP_STREAMING)) continue;
        const QString label = QString::fromUtf8(reinterpret_cast<const char*>(cap.card));
        const QString name = label.isEmpty() ? path : label;
        out.append({path, name, Media::MediaUtils::isIrCamera(name)});
    }
    return out;
}

bool platformCameraAvailable() {
    const auto devs = enumeratePlatformCameras();
    for (const auto& dev : devs) {
        if (!dev.isIr) return true;
    }
    return false;
}

std::unique_ptr<IPlatformCamera> createPlatformCamera(QObject* parent) {
    return std::make_unique<V4l2CameraLinux>(parent);
}

}
