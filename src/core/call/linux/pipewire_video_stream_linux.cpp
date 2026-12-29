// SPDX-License-Identifier: MIT
#include "../pipewire_video_stream.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>

namespace Zalos::Core::Call {

namespace {

constexpr quint32 kSpaTypeId = 3;
constexpr quint32 kSpaTypeInt = 4;
constexpr quint32 kSpaTypeRectangle = 10;
constexpr quint32 kSpaTypeFraction = 11;
constexpr quint32 kSpaTypeObject = 15;
constexpr quint32 kSpaTypeChoice = 19;

constexpr quint32 kSpaTypeObjectFormat = 0x40003;
constexpr quint32 kSpaTypeObjectParamBuffers = 0x40004;

constexpr quint32 kSpaChoiceRange = 1;
constexpr quint32 kSpaChoiceEnum = 3;

constexpr quint32 kSpaParamEnumFormat = 3;
constexpr quint32 kSpaParamFormat = 4;
constexpr quint32 kSpaParamBuffers = 5;

constexpr quint32 kSpaParamBuffersDataType = 6;

constexpr quint32 kSpaMediaTypeVideo = 2;
constexpr quint32 kSpaMediaSubtypeRaw = 1;

constexpr quint32 kSpaFormatMediaType = 1;
constexpr quint32 kSpaFormatMediaSubtype = 2;
constexpr quint32 kSpaFormatVideoFormat = 0x20001;
constexpr quint32 kSpaFormatVideoSize = 0x20003;
constexpr quint32 kSpaFormatVideoFramerate = 0x20004;

constexpr quint32 kSpaDataMemPtr = 1;
constexpr quint32 kSpaDataMemFd = 2;
constexpr qint32 kSpaChunkFlagCorrupted = 1;

constexpr quint32 kSpaDirectionInput = 0;
constexpr quint32 kPwVersionStreamEvents = 2;

constexpr int kPwStreamStateError = -1;
constexpr int kPwStreamStateUnconnected = 0;
constexpr int kPwStreamStateStreaming = 3;

constexpr quint32 kPwStreamFlagAutoconnect = 1u << 0;
constexpr quint32 kPwStreamFlagMapBuffers = 1u << 2;

struct SpaList {
    SpaList* next;
    SpaList* prev;
};

struct SpaCallbacks {
    const void* funcs;
    void* data;
};

struct SpaHook {
    SpaList link;
    SpaCallbacks cb;
    void (*removed)(SpaHook* hook);
    void* priv;
};

struct SpaRectangle {
    quint32 width;
    quint32 height;
};

struct SpaFraction {
    quint32 num;
    quint32 denom;
};

struct SpaPod {
    quint32 size;
    quint32 type;
};

struct SpaPodObjectBody {
    quint32 type;
    quint32 id;
};

struct SpaPodProp {
    quint32 key;
    quint32 flags;
    SpaPod value;
};

struct SpaPodChoiceBody {
    quint32 type;
    quint32 flags;
    SpaPod child;
};

struct SpaChunk {
    quint32 offset;
    quint32 size;
    qint32 stride;
    qint32 flags;
};

struct SpaData {
    quint32 type;
    quint32 flags;
    qint64 fd;
    quint32 mapoffset;
    quint32 maxsize;
    void* data;
    SpaChunk* chunk;
};

struct SpaBuffer {
    quint32 n_metas;
    quint32 n_datas;
    void* metas;
    SpaData* datas;
};

struct PwBuffer {
    SpaBuffer* buffer;
    void* user_data;
    quint64 size;
    quint64 requested;
    quint64 time;
};

struct PwStreamEvents {
    quint32 version;
    void (*destroy)(void* data);
    void (*state_changed)(void* data, int oldState, int state, const char* error);
    void (*control_info)(void* data, quint32 id, const void* control);
    void (*io_changed)(void* data, quint32 id, void* area, quint32 size);
    void (*param_changed)(void* data, quint32 id, const void* param);
    void (*add_buffer)(void* data, PwBuffer* buffer);
    void (*remove_buffer)(void* data, PwBuffer* buffer);
    void (*process)(void* data);
    void (*drained)(void* data);
    void (*command)(void* data, const void* command);
    void (*trigger_done)(void* data);
};

struct PipeWireApi {
    void* handle{nullptr};
    bool ok{false};

    void (*init)(int* argc, char*** argv){nullptr};
    void* (*threadLoopNew)(const char* name, const void* props){nullptr};
    void (*threadLoopDestroy)(void* loop){nullptr};
    int (*threadLoopStart)(void* loop){nullptr};
    void (*threadLoopStop)(void* loop){nullptr};
    void (*threadLoopLock)(void* loop){nullptr};
    void (*threadLoopUnlock)(void* loop){nullptr};
    void* (*threadLoopGetLoop)(void* loop){nullptr};
    void* (*contextNew)(void* mainLoop, void* props, size_t userDataSize){nullptr};
    void (*contextDestroy)(void* context){nullptr};
    void* (*contextConnectFd)(void* context, int fd, void* props, size_t userDataSize){nullptr};
    int (*coreDisconnect)(void* core){nullptr};
    void* (*propertiesNew)(const char* key, ...){nullptr};
    void (*propertiesFree)(void* props){nullptr};
    void* (*streamNew)(void* core, const char* name, void* props){nullptr};
    void (*streamDestroy)(void* stream){nullptr};
    void (*streamAddListener)(void* stream, SpaHook* listener, const PwStreamEvents* events, void* data){nullptr};
    int (*streamConnect)(void* stream, quint32 direction, quint32 targetId, quint32 flags,
                         const void** params, quint32 nParams){nullptr};
    int (*streamDisconnect)(void* stream){nullptr};
    int (*streamUpdateParams)(void* stream, const void** params, quint32 nParams){nullptr};
    PwBuffer* (*streamDequeueBuffer)(void* stream){nullptr};
    int (*streamQueueBuffer)(void* stream, PwBuffer* buffer){nullptr};

    static PipeWireApi& instance() {
        static PipeWireApi api;
        return api;
    }

private:
    PipeWireApi() {
        for (const char* name : {"libpipewire-0.3.so.0", "libpipewire-0.3.so"}) {
            handle = dlopen(name, RTLD_NOW | RTLD_LOCAL);
            if (handle) break;
        }
        if (!handle) return;

        auto sym = [this](const char* name) -> void* { return dlsym(handle, name); };
        init = reinterpret_cast<decltype(init)>(sym("pw_init"));
        threadLoopNew = reinterpret_cast<decltype(threadLoopNew)>(sym("pw_thread_loop_new"));
        threadLoopDestroy = reinterpret_cast<decltype(threadLoopDestroy)>(sym("pw_thread_loop_destroy"));
        threadLoopStart = reinterpret_cast<decltype(threadLoopStart)>(sym("pw_thread_loop_start"));
        threadLoopStop = reinterpret_cast<decltype(threadLoopStop)>(sym("pw_thread_loop_stop"));
        threadLoopLock = reinterpret_cast<decltype(threadLoopLock)>(sym("pw_thread_loop_lock"));
        threadLoopUnlock = reinterpret_cast<decltype(threadLoopUnlock)>(sym("pw_thread_loop_unlock"));
        threadLoopGetLoop = reinterpret_cast<decltype(threadLoopGetLoop)>(sym("pw_thread_loop_get_loop"));
        contextNew = reinterpret_cast<decltype(contextNew)>(sym("pw_context_new"));
        contextDestroy = reinterpret_cast<decltype(contextDestroy)>(sym("pw_context_destroy"));
        contextConnectFd = reinterpret_cast<decltype(contextConnectFd)>(sym("pw_context_connect_fd"));
        coreDisconnect = reinterpret_cast<decltype(coreDisconnect)>(sym("pw_core_disconnect"));
        propertiesNew = reinterpret_cast<decltype(propertiesNew)>(sym("pw_properties_new"));
        propertiesFree = reinterpret_cast<decltype(propertiesFree)>(sym("pw_properties_free"));
        streamNew = reinterpret_cast<decltype(streamNew)>(sym("pw_stream_new"));
        streamDestroy = reinterpret_cast<decltype(streamDestroy)>(sym("pw_stream_destroy"));
        streamAddListener = reinterpret_cast<decltype(streamAddListener)>(sym("pw_stream_add_listener"));
        streamConnect = reinterpret_cast<decltype(streamConnect)>(sym("pw_stream_connect"));
        streamDisconnect = reinterpret_cast<decltype(streamDisconnect)>(sym("pw_stream_disconnect"));
        streamUpdateParams = reinterpret_cast<decltype(streamUpdateParams)>(sym("pw_stream_update_params"));
        streamDequeueBuffer = reinterpret_cast<decltype(streamDequeueBuffer)>(sym("pw_stream_dequeue_buffer"));
        streamQueueBuffer = reinterpret_cast<decltype(streamQueueBuffer)>(sym("pw_stream_queue_buffer"));

        ok = init && threadLoopNew && threadLoopDestroy && threadLoopStart && threadLoopStop
             && threadLoopLock && threadLoopUnlock && threadLoopGetLoop
             && contextNew && contextDestroy && contextConnectFd && coreDisconnect
             && propertiesNew && propertiesFree && streamNew && streamDestroy
             && streamAddListener && streamConnect && streamDisconnect && streamUpdateParams
             && streamDequeueBuffer && streamQueueBuffer;
        if (!ok) {
            dlclose(handle);
            handle = nullptr;
            return;
        }
        init(nullptr, nullptr);
    }
};

constexpr quint32 alignUp8(quint32 n) {
    return (n + 7u) & ~7u;
}

void appendRaw(QByteArray& buf, const void* data, size_t len) {
    buf.append(reinterpret_cast<const char*>(data), int(len));
}

void padTo8(QByteArray& buf) {
    const int rem = buf.size() & 7;
    if (rem != 0) buf.append(QByteArray(8 - rem, '\0'));
}

void appendPropHeader(QByteArray& buf, quint32 key, quint32 valueSize, quint32 valueType) {
    const SpaPodProp prop{key, 0u, {valueSize, valueType}};
    appendRaw(buf, &prop, sizeof(prop));
}

void onPwStateChanged(void* data, int, int state, const char* error) {
    auto* self = static_cast<PipeWireVideoStream*>(data);
    if (self) self->handleStateChanged(state, error);
}

void onPwParamChanged(void* data, quint32 id, const void* param) {
    auto* self = static_cast<PipeWireVideoStream*>(data);
    if (self) self->handleParamChanged(id, param);
}

void onPwAddBuffer(void* data, PwBuffer* buf) {
    auto* self = static_cast<PipeWireVideoStream*>(data);
    if (self) self->handleAddBuffer(buf);
}

void onPwRemoveBuffer(void* data, PwBuffer* buf) {
    auto* self = static_cast<PipeWireVideoStream*>(data);
    if (self) self->handleRemoveBuffer(buf);
}

void onPwProcess(void* data) {
    auto* self = static_cast<PipeWireVideoStream*>(data);
    if (self) self->handleProcess();
}

const PwStreamEvents kStreamEvents = {
    kPwVersionStreamEvents,
    nullptr,
    onPwStateChanged,
    nullptr,
    nullptr,
    onPwParamChanged,
    onPwAddBuffer,
    onPwRemoveBuffer,
    onPwProcess,
    nullptr,
    nullptr,
    nullptr,
};

}

PipeWireVideoStream::PipeWireVideoStream(Callbacks callbacks) : m_callbacks(std::move(callbacks)) {}

PipeWireVideoStream::~PipeWireVideoStream() {
    teardown();
}

bool PipeWireVideoStream::available() {
    return PipeWireApi::instance().ok;
}

void PipeWireVideoStream::setMaxFrameSize(int maxSide, int maxShort) {
    m_maxSide.store(maxSide);
    m_maxShort.store(maxShort);
}

void PipeWireVideoStream::resetStreamingState() {
    m_streamingStarted = false;
    m_videoFormat = 0;
    m_videoWidth = 0;
    m_videoHeight = 0;
}

QByteArray PipeWireVideoStream::buildVideoFormatPod() {
    QByteArray buf;
    const SpaPod objPod{0u, kSpaTypeObject};
    const SpaPodObjectBody objBody{kSpaTypeObjectFormat, kSpaParamEnumFormat};
    appendRaw(buf, &objPod, sizeof(objPod));
    appendRaw(buf, &objBody, sizeof(objBody));

    const quint32 mediaType = kSpaMediaTypeVideo;
    appendPropHeader(buf, kSpaFormatMediaType, sizeof(mediaType), kSpaTypeId);
    appendRaw(buf, &mediaType, sizeof(mediaType));
    padTo8(buf);

    const quint32 mediaSubtype = kSpaMediaSubtypeRaw;
    appendPropHeader(buf, kSpaFormatMediaSubtype, sizeof(mediaSubtype), kSpaTypeId);
    appendRaw(buf, &mediaSubtype, sizeof(mediaSubtype));
    padTo8(buf);

    const quint32 formats[] = {
        kSpaVideoFormatBGRx,
        kSpaVideoFormatBGRx,
        kSpaVideoFormatBGRA,
        kSpaVideoFormatRGBx,
        kSpaVideoFormatRGBA
    };
    const quint32 fmtChoiceSize = quint32(sizeof(SpaPodChoiceBody) + sizeof(formats));
    appendPropHeader(buf, kSpaFormatVideoFormat, fmtChoiceSize, kSpaTypeChoice);
    const SpaPodChoiceBody fmtChoice{kSpaChoiceEnum, 0u, {sizeof(quint32), kSpaTypeId}};
    appendRaw(buf, &fmtChoice, sizeof(fmtChoice));
    appendRaw(buf, formats, sizeof(formats));
    padTo8(buf);

    const SpaRectangle rects[] = {
        {1280u, 720u},
        {1u, 1u},
        {8192u, 8192u}
    };
    const quint32 rectChoiceSize = quint32(sizeof(SpaPodChoiceBody) + sizeof(rects));
    appendPropHeader(buf, kSpaFormatVideoSize, rectChoiceSize, kSpaTypeChoice);
    const SpaPodChoiceBody rectChoice{kSpaChoiceRange, 0u, {sizeof(SpaRectangle), kSpaTypeRectangle}};
    appendRaw(buf, &rectChoice, sizeof(rectChoice));
    appendRaw(buf, rects, sizeof(rects));
    padTo8(buf);

    const SpaFraction rates[] = {
        {15u, 1u},
        {0u, 1u},
        {30u, 1u}
    };
    const quint32 rateChoiceSize = quint32(sizeof(SpaPodChoiceBody) + sizeof(rates));
    appendPropHeader(buf, kSpaFormatVideoFramerate, rateChoiceSize, kSpaTypeChoice);
    const SpaPodChoiceBody rateChoice{kSpaChoiceRange, 0u, {sizeof(SpaFraction), kSpaTypeFraction}};
    appendRaw(buf, &rateChoice, sizeof(rateChoice));
    appendRaw(buf, rates, sizeof(rates));
    padTo8(buf);

    auto* hdr = reinterpret_cast<SpaPod*>(buf.data());
    hdr->size = quint32(buf.size() - int(sizeof(SpaPod)));
    return buf;
}

QByteArray PipeWireVideoStream::buildBuffersParamPod() {
    QByteArray buf;
    const SpaPod objPod{0u, kSpaTypeObject};
    const SpaPodObjectBody objBody{kSpaTypeObjectParamBuffers, kSpaParamBuffers};
    appendRaw(buf, &objPod, sizeof(objPod));
    appendRaw(buf, &objBody, sizeof(objBody));

    const qint32 dataTypes = qint32((1u << kSpaDataMemPtr) | (1u << kSpaDataMemFd));
    appendPropHeader(buf, kSpaParamBuffersDataType, sizeof(dataTypes), kSpaTypeInt);
    appendRaw(buf, &dataTypes, sizeof(dataTypes));
    padTo8(buf);

    auto* hdr = reinterpret_cast<SpaPod*>(buf.data());
    hdr->size = quint32(buf.size() - int(sizeof(SpaPod)));
    return buf;
}

bool PipeWireVideoStream::parseVideoFormatPod(const void* pod, quint32* formatOut, int* widthOut, int* heightOut) {
    if (!pod) return false;
    const auto* top = static_cast<const SpaPod*>(pod);
    if (top->type != kSpaTypeObject || top->size < sizeof(SpaPodObjectBody)) return false;
    const auto* body = reinterpret_cast<const SpaPodObjectBody*>(top + 1);
    if (body->type != kSpaTypeObjectFormat) return false;

    const uchar* ptr = reinterpret_cast<const uchar*>(body + 1);
    const uchar* end = reinterpret_cast<const uchar*>(top + 1) + top->size;
    quint32 fmt = 0;
    int width = 0;
    int height = 0;

    while (ptr + sizeof(SpaPodProp) <= end) {
        const auto* prop = reinterpret_cast<const SpaPodProp*>(ptr);
        const uchar* valPtr = ptr + sizeof(SpaPodProp);
        if (valPtr + prop->value.size > end) break;

        if (prop->key == kSpaFormatVideoFormat) {
            if (prop->value.type == kSpaTypeId && prop->value.size >= sizeof(quint32)) {
                std::memcpy(&fmt, valPtr, sizeof(quint32));
            } else if (prop->value.type == kSpaTypeChoice
                       && prop->value.size >= sizeof(SpaPodChoiceBody) + sizeof(quint32)) {
                const auto* ch = reinterpret_cast<const SpaPodChoiceBody*>(valPtr);
                if (ch->child.type == kSpaTypeId && ch->child.size >= sizeof(quint32)) {
                    std::memcpy(&fmt, valPtr + sizeof(SpaPodChoiceBody), sizeof(quint32));
                }
            }
        } else if (prop->key == kSpaFormatVideoSize) {
            if (prop->value.type == kSpaTypeRectangle && prop->value.size >= sizeof(SpaRectangle)) {
                SpaRectangle r{};
                std::memcpy(&r, valPtr, sizeof(r));
                width = int(r.width);
                height = int(r.height);
            } else if (prop->value.type == kSpaTypeChoice
                       && prop->value.size >= sizeof(SpaPodChoiceBody) + sizeof(SpaRectangle)) {
                const auto* ch = reinterpret_cast<const SpaPodChoiceBody*>(valPtr);
                if (ch->child.type == kSpaTypeRectangle && ch->child.size >= sizeof(SpaRectangle)) {
                    SpaRectangle r{};
                    std::memcpy(&r, valPtr + sizeof(SpaPodChoiceBody), sizeof(r));
                    width = int(r.width);
                    height = int(r.height);
                }
            }
        }

        const quint32 step = sizeof(SpaPodProp) + alignUp8(prop->value.size);
        if (step < sizeof(SpaPodProp)) break;
        ptr += step;
    }

    if (fmt == 0 || width <= 0 || height <= 0) return false;
    if (formatOut) *formatOut = fmt;
    if (widthOut) *widthOut = width;
    if (heightOut) *heightOut = height;
    return true;
}

QImage PipeWireVideoStream::convertVideoBuffer(quint32 spaFormat, int width, int height,
                                               const uchar* data, int stride, int size) {
    return convertVideoBuffer(spaFormat, width, height, data, stride, size, 0, 0);
}

int PipeWireVideoStream::downscaleFactor(int width, int height, int maxSide, int maxShort) {
    double scale = 1.0;
    const int maxDim = std::max(width, height);
    const int minDim = std::min(width, height);
    if (maxSide > 0 && maxDim > maxSide) scale = std::min(scale, double(maxSide) / maxDim);
    if (maxShort > 0 && minDim > maxShort) scale = std::min(scale, double(maxShort) / minDim);
    return std::clamp(int(1.0 / scale), 1, 4);
}

QImage PipeWireVideoStream::convertVideoBuffer(quint32 spaFormat, int width, int height,
                                               const uchar* data, int stride, int size, int maxSide, int maxShort) {
    if (!data || width <= 0 || height <= 0 || size <= 0) return {};
    QImage::Format imgFormat = QImage::Format_Invalid;
    switch (spaFormat) {
    case kSpaVideoFormatBGRx:
        imgFormat = QImage::Format_RGB32;
        break;
    case kSpaVideoFormatBGRA:
        imgFormat = QImage::Format_ARGB32;
        break;
    case kSpaVideoFormatRGBx:
        imgFormat = QImage::Format_RGBX8888;
        break;
    case kSpaVideoFormatRGBA:
        imgFormat = QImage::Format_RGBA8888;
        break;
    default:
        return {};
    }

    const int rowBytes = width * 4;
    const int srcStride = stride > 0 ? stride : rowBytes;
    if (srcStride < rowBytes) return {};
    if (qint64(srcStride) * qint64(height) > qint64(size)) return {};

    const int k = downscaleFactor(width, height, maxSide, maxShort);
    if (k > 1) {
        const int outW = width / k;
        const int outH = height / k;
        QImage out(outW, outH, imgFormat);
        if (out.isNull()) return {};
        const int area = k * k;
        for (int y = 0; y < outH; ++y) {
            uchar* dst = out.scanLine(y);
            const uchar* rows = data + qint64(y) * k * srcStride;
            for (int x = 0; x < outW; ++x) {
                int sum[4] = {0, 0, 0, 0};
                for (int dy = 0; dy < k; ++dy) {
                    const uchar* p = rows + qint64(dy) * srcStride + qint64(x) * k * 4;
                    for (int dx = 0; dx < k; ++dx, p += 4) {
                        sum[0] += p[0];
                        sum[1] += p[1];
                        sum[2] += p[2];
                        sum[3] += p[3];
                    }
                }
                for (int ch = 0; ch < 4; ++ch) dst[x * 4 + ch] = uchar(sum[ch] / area);
            }
        }
        return out;
    }

    QImage out(width, height, imgFormat);
    if (out.isNull()) return {};
    for (int row = 0; row < height; ++row) {
        std::memcpy(out.scanLine(row), data + qint64(row) * srcStride, size_t(rowBytes));
    }
    return out;
}

bool PipeWireVideoStream::start(int fd, quint32 nodeId, QString* errorOut) {
    auto& api = PipeWireApi::instance();
    if (!api.ok) {
        ::close(fd);
        if (errorOut) *errorOut = QStringLiteral("pipewire_unavailable");
        return false;
    }

    m_pwLoop = api.threadLoopNew("zalos-pw-screen", nullptr);
    if (!m_pwLoop) {
        ::close(fd);
        if (errorOut) *errorOut = QStringLiteral("pipewire_loop_failed");
        return false;
    }

    m_pwContext = api.contextNew(api.threadLoopGetLoop(m_pwLoop), nullptr, 0);
    if (!m_pwContext) {
        ::close(fd);
        if (errorOut) *errorOut = QStringLiteral("pipewire_context_failed");
        return false;
    }

    m_pwCore = api.contextConnectFd(m_pwContext, fd, nullptr, 0);
    if (!m_pwCore) {
        ::close(fd);
        if (errorOut) *errorOut = QStringLiteral("pipewire_connect_failed");
        return false;
    }

    void* props = api.propertiesNew("media.type", "Video",
                                    "media.category", "Capture",
                                    "media.role", "Screen",
                                    nullptr);
    m_pwStream = api.streamNew(m_pwCore, "zalos-screencast", props);
    if (!m_pwStream) {
        if (props) api.propertiesFree(props);
        if (errorOut) *errorOut = QStringLiteral("pipewire_stream_failed");
        return false;
    }

    auto* hook = new SpaHook{};
    m_pwHook = hook;
    api.streamAddListener(m_pwStream, hook, &kStreamEvents, this);

    const QByteArray fmtPod = buildVideoFormatPod();
    const void* params[1] = {fmtPod.constData()};
    if (api.streamConnect(m_pwStream, kSpaDirectionInput, nodeId,
                          kPwStreamFlagAutoconnect | kPwStreamFlagMapBuffers,
                          params, 1) < 0) {
        if (errorOut) *errorOut = QStringLiteral("pipewire_stream_connect_failed");
        return false;
    }

    if (api.threadLoopStart(m_pwLoop) != 0) {
        if (errorOut) *errorOut = QStringLiteral("pipewire_loop_start_failed");
        return false;
    }
    return true;
}

void PipeWireVideoStream::teardown() {
    auto& api = PipeWireApi::instance();
    if (m_pwLoop && api.ok) {
        api.threadLoopStop(m_pwLoop);
    }
    if (m_pwStream && api.ok) {
        api.streamDisconnect(m_pwStream);
        api.streamDestroy(m_pwStream);
        m_pwStream = nullptr;
    }
    delete static_cast<SpaHook*>(m_pwHook);
    m_pwHook = nullptr;
    if (m_pwCore && api.ok) {
        api.coreDisconnect(m_pwCore);
        m_pwCore = nullptr;
    }
    if (m_pwContext && api.ok) {
        api.contextDestroy(m_pwContext);
        m_pwContext = nullptr;
    }
    if (m_pwLoop && api.ok) {
        api.threadLoopDestroy(m_pwLoop);
        m_pwLoop = nullptr;
    }
    clearMappedBuffers();
}

void PipeWireVideoStream::clearMappedBuffers() {
    for (const auto& [buf, m] : m_mappedBuffers) {
        Q_UNUSED(buf);
        if (m.addr && m.len > 0) ::munmap(m.addr, m.len);
    }
    m_mappedBuffers.clear();
}

void PipeWireVideoStream::handleAddBuffer(void* rawBuf) {
    auto* buf = static_cast<PwBuffer*>(rawBuf);
    if (!buf || !buf->buffer || buf->buffer->n_datas == 0 || !buf->buffer->datas) return;
    const SpaData& d = buf->buffer->datas[0];
    if (d.data || d.type != kSpaDataMemFd || d.fd < 0 || d.maxsize == 0) return;
    const size_t mappedLen = size_t(d.maxsize) + size_t(d.mapoffset);
    void* mapped = ::mmap(nullptr, mappedLen, PROT_READ, MAP_SHARED, int(d.fd), 0);
    if (mapped != MAP_FAILED && mapped) {
        m_mappedBuffers.insert_or_assign(buf, MappedBuffer{mapped, mappedLen, d.mapoffset});
    }
}

void PipeWireVideoStream::handleRemoveBuffer(void* rawBuf) {
    const auto it = m_mappedBuffers.find(rawBuf);
    if (it == m_mappedBuffers.end()) return;
    if (it->second.addr && it->second.len > 0) ::munmap(it->second.addr, it->second.len);
    m_mappedBuffers.erase(it);
}

void PipeWireVideoStream::handleParamChanged(quint32 id, const void* param) {
    if (id != kSpaParamFormat || !param || !m_pwStream) return;
    quint32 fmt = 0;
    int width = 0;
    int height = 0;
    if (!parseVideoFormatPod(param, &fmt, &width, &height)) return;
    m_videoFormat = fmt;
    m_videoWidth = width;
    m_videoHeight = height;

    const QByteArray bufPod = buildBuffersParamPod();
    const void* params[1] = {bufPod.constData()};
    PipeWireApi::instance().streamUpdateParams(m_pwStream, params, 1);
}

void PipeWireVideoStream::handleStateChanged(int state, const char* error) {
    if (state == kPwStreamStateStreaming) {
        if (!m_streamingStarted.exchange(true)) {
            if (m_callbacks.onStarted) m_callbacks.onStarted();
        }
    } else if (state == kPwStreamStateError) {
        const QString msg = error ? QString::fromUtf8(error) : QStringLiteral("pipewire_stream_error");
        if (m_callbacks.onFailed) m_callbacks.onFailed(msg);
    } else if (state == kPwStreamStateUnconnected && m_streamingStarted) {
        if (m_callbacks.onStoppedBySystem) m_callbacks.onStoppedBySystem();
    }
}

void PipeWireVideoStream::handleProcess() {
    auto& api = PipeWireApi::instance();
    if (!m_pwStream || !api.ok) return;

    PwBuffer* newest = nullptr;
    for (;;) {
        PwBuffer* b = api.streamDequeueBuffer(m_pwStream);
        if (!b) break;
        if (newest) api.streamQueueBuffer(m_pwStream, newest);
        newest = b;
    }
    if (!newest) return;

    QImage frame;
    if (newest->buffer && newest->buffer->n_datas > 0 && newest->buffer->datas
        && m_videoFormat != 0 && m_videoWidth > 0 && m_videoHeight > 0) {
        const SpaData& d = newest->buffer->datas[0];
        const SpaChunk* chunk = d.chunk;
        const bool corrupted = chunk && (chunk->flags & kSpaChunkFlagCorrupted);
        if (!corrupted) {
            const qint64 nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            if (!m_callbacks.admitFrame || m_callbacks.admitFrame(nowMs)) {
                const uchar* base = static_cast<const uchar*>(d.data);
                if (!base) {
                    if (const auto it = m_mappedBuffers.find(newest); it != m_mappedBuffers.end()) {
                        base = static_cast<const uchar*>(it->second.addr) + it->second.mapoffset;
                    }
                }
                if (base) {
                    const quint32 offset = chunk ? chunk->offset : 0u;
                    const quint32 availMax = d.maxsize > offset ? (d.maxsize - offset) : 0u;
                    const quint32 dataSize = (chunk && chunk->size > 0u) ? std::min(chunk->size, availMax) : availMax;
                    const int stride = chunk ? int(chunk->stride) : (m_videoWidth * 4);
                    frame = convertVideoBuffer(m_videoFormat, m_videoWidth, m_videoHeight,
                                               base + offset, stride, int(dataSize), m_maxSide.load(), m_maxShort.load());
                }
            }
        }
    }

    api.streamQueueBuffer(m_pwStream, newest);

    if (!frame.isNull() && m_callbacks.onFrameReady) {
        m_callbacks.onFrameReady(frame);
    }
}

}
