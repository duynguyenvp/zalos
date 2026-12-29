// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

#include <atomic>
#include <functional>
#include <unordered_map>

namespace Zalos::Core::Call {

class PipeWireVideoStream {
public:
    static constexpr quint32 kSpaVideoFormatRGBx = 7;
    static constexpr quint32 kSpaVideoFormatBGRx = 8;
    static constexpr quint32 kSpaVideoFormatRGBA = 11;
    static constexpr quint32 kSpaVideoFormatBGRA = 12;

    struct Callbacks {
        std::function<bool(qint64 nowMs)> admitFrame;
        std::function<void()> onStarted;
        std::function<void(const QString& reason)> onFailed;
        std::function<void()> onStoppedBySystem;
        std::function<void(const QImage& frame)> onFrameReady;
    };

    explicit PipeWireVideoStream(Callbacks callbacks = {});
    ~PipeWireVideoStream();

    PipeWireVideoStream(const PipeWireVideoStream&) = delete;
    PipeWireVideoStream& operator=(const PipeWireVideoStream&) = delete;

    static bool available();
    static QByteArray buildVideoFormatPod();
    static QByteArray buildBuffersParamPod();
    static bool parseVideoFormatPod(const void* pod, quint32* formatOut, int* widthOut, int* heightOut);
    static QImage convertVideoBuffer(quint32 spaFormat, int width, int height,
                                     const uchar* data, int stride, int size);
    static QImage convertVideoBuffer(quint32 spaFormat, int width, int height,
                                     const uchar* data, int stride, int size, int maxSide, int maxShort);
    static int downscaleFactor(int width, int height, int maxSide, int maxShort);

    void setMaxFrameSize(int maxSide, int maxShort);
    void resetStreamingState();

    bool start(int fd, quint32 nodeId, QString* errorOut = nullptr);
    void teardown();

    void handleParamChanged(quint32 id, const void* param);
    void handleStateChanged(int state, const char* error);
    void handleAddBuffer(void* rawBuf);
    void handleRemoveBuffer(void* rawBuf);
    void handleProcess();

private:
    struct MappedBuffer {
        void* addr{nullptr};
        size_t len{0};
        quint32 mapoffset{0};
    };

    void clearMappedBuffers();

    Callbacks m_callbacks;
    std::atomic<bool> m_streamingStarted{false};
    void* m_pwLoop{nullptr};
    void* m_pwContext{nullptr};
    void* m_pwCore{nullptr};
    void* m_pwStream{nullptr};
    void* m_pwHook{nullptr};
    std::unordered_map<void*, MappedBuffer> m_mappedBuffers;
    quint32 m_videoFormat{0};
    int m_videoWidth{0};
    int m_videoHeight{0};
    std::atomic<int> m_maxSide{0};
    std::atomic<int> m_maxShort{0};
};

}
