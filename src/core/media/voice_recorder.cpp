#include "voice_recorder.h"

#include "ffmpeg_lazy.h"
#include "miniaudio_engine.h"
#include "platform/multimedia_support.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutexLocker>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace Zalos::Core::Media {

namespace {

constexpr int kRecordSampleRate = 16000;
constexpr int kRecordChannels = 1;
constexpr size_t kMaxSamples = size_t(kRecordSampleRate) * 60 * 6;

bool hasCaptureDeviceNode() {
    const QDir snd(QStringLiteral("/dev/snd"));
    return snd.exists() && !snd.entryList({QStringLiteral("pcm*c")}, QDir::System).isEmpty();
}

}

VoiceRecorder::VoiceRecorder(QObject* parent) : QObject(parent) {
    m_tick.setInterval(200);
    connect(&m_tick, &QTimer::timeout, this, [this]() {
        m_durationMs = int(QDateTime::currentMSecsSinceEpoch() - m_startedAt);
        emit durationChanged();
        if (m_durationMs >= kMaxDurationMs) stop();
    });
}

VoiceRecorder::~VoiceRecorder() {
    if (m_recording) finish(false);
    if (m_active.id != 0) QFile::remove(m_active.path);
}

void VoiceRecorder::ensurePassiveProbe() const {
    if (m_probed) return;
    m_probed = true;
    if (!hasCaptureDeviceNode()) {
        m_unavailableReason = QStringLiteral("no_microphone");
    }
}

void VoiceRecorder::refreshAvailability() {
    m_probed = true;
    QString reason;
    if (!Platform::MultimediaSupport::available()) {
        reason = QStringLiteral("no_multimedia");
    } else if (!Audio::hasCaptureDevice()) {
        reason = QStringLiteral("no_microphone");
    } else {
        const FFmpegApi& ff = loadFFmpeg();
        if (!ff.loaded || !ff.avcodec_find_encoder(AV_CODEC_ID_AAC)) {
            reason = QStringLiteral("no_aac_encoder");
        }
    }
    if (reason != m_unavailableReason) {
        m_unavailableReason = reason;
        emit availabilityChanged();
    }
}

bool VoiceRecorder::start() {
    if (m_recording) return true;
    refreshAvailability();
    if (!available()) {
        emit failed(m_unavailableReason);
        return false;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/voice");
    QDir().mkpath(dir);
    m_active = Clip{++m_clipSeq,
                    dir + QStringLiteral("/voice-%1-%2.aac").arg(QDateTime::currentMSecsSinceEpoch()).arg(m_clipSeq),
                    0, true};
    {
        QMutexLocker lock(&m_pcmMutex);
        m_pcm.clear();
        m_pcm.reserve(kRecordSampleRate * 10);
    }
    m_accepting.store(true);
    m_capture = std::make_unique<Audio::CaptureStream>();
    const bool ok = m_capture->start(kRecordSampleRate, kRecordChannels, [this](const float* in, quint32 frames) {
        if (!m_accepting.load() || !in || frames == 0) return;
        QMutexLocker lock(&m_pcmMutex);
        if (m_pcm.size() >= kMaxSamples) return;
        const size_t take = std::min<size_t>(frames, kMaxSamples - m_pcm.size());
        m_pcm.insert(m_pcm.end(), in, in + take);
    });
    if (!ok) {
        m_accepting.store(false);
        m_capture.reset();
        m_active = Clip{};
        emit startRefused();
        return false;
    }
    m_startedAt = QDateTime::currentMSecsSinceEpoch();
    m_durationMs = 0;
    m_recording = true;
    m_tick.start();
    emit durationChanged();
    emit recordingChanged();
    return true;
}

void VoiceRecorder::stop() { finish(true); }

void VoiceRecorder::cancel() { finish(false); }

void VoiceRecorder::beginForTesting(const QString& path, int elapsedMs) {
    m_active = Clip{++m_clipSeq, path, 0, true};
    m_startedAt = QDateTime::currentMSecsSinceEpoch() - elapsedMs;
    m_durationMs = 0;
    m_recording = true;
    emit durationChanged();
    emit recordingChanged();
}

VoiceClipAction voiceClipAction(int durationMs, const QString& recordedFor, const QString& currentConvId) {
    const bool reachedLimit = durationMs >= VoiceRecorder::kMaxDurationMs;
    return reachedLimit && recordedFor != currentConvId ? VoiceClipAction::Discard : VoiceClipAction::Send;
}

bool VoiceRecorder::writeAacFile(const QString& path, const std::vector<float>& pcm) {
    if (pcm.empty()) return false;
    const FFmpegApi& ff = loadFFmpeg();
    if (!ff.loaded) return false;
    const AVCodec* encoder = ff.avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (!encoder) return false;

    AVFormatContext* fmt = nullptr;
    if (ff.avformat_alloc_output_context2(&fmt, nullptr, "adts", path.toUtf8().constData()) < 0 || !fmt) {
        return false;
    }
    AVCodecContext* ctx = ff.avcodec_alloc_context3(encoder);
    AVStream* stream = ff.avformat_new_stream(fmt, encoder);
    SwrContext* swr = nullptr;
    AVFrame* frame = nullptr;
    AVPacket* pkt = nullptr;
    auto cleanup = [&]() {
        if (pkt) ff.av_packet_free(&pkt);
        if (frame) ff.av_frame_free(&frame);
        if (swr) ff.swr_free(&swr);
        if (ctx) ff.avcodec_free_context(&ctx);
        if (fmt) {
            if (fmt->pb) ff.avio_closep(&fmt->pb);
            ff.avformat_free_context(fmt);
        }
    };
    if (!ctx || !stream) {
        cleanup();
        return false;
    }

    ctx->sample_rate = kRecordSampleRate;
    ff.av_channel_layout_default(&ctx->ch_layout, kRecordChannels);
    ctx->sample_fmt = AV_SAMPLE_FMT_FLTP;
    ctx->bit_rate = 32000;
    if (ff.avcodec_open2(ctx, encoder, nullptr) < 0) {
        cleanup();
        return false;
    }
    if (ff.avcodec_parameters_from_context(stream->codecpar, ctx) < 0) {
        cleanup();
        return false;
    }
    stream->time_base = AVRational{1, kRecordSampleRate};
    if (ff.avio_open(&fmt->pb, path.toUtf8().constData(), AVIO_FLAG_WRITE) < 0) {
        cleanup();
        return false;
    }
    if (ff.avformat_write_header(fmt, nullptr) < 0) {
        cleanup();
        return false;
    }

    AVChannelLayout inLayout{};
    ff.av_channel_layout_default(&inLayout, kRecordChannels);
    const int swrRc = ff.swr_alloc_set_opts2(&swr, &ctx->ch_layout, ctx->sample_fmt, ctx->sample_rate,
                                             &inLayout, AV_SAMPLE_FMT_FLT, kRecordSampleRate, 0, nullptr);
    ff.av_channel_layout_uninit(&inLayout);
    if (swrRc < 0 || !swr || ff.swr_init(swr) < 0) {
        cleanup();
        return false;
    }

    frame = ff.av_frame_alloc();
    pkt = ff.av_packet_alloc();
    if (!frame || !pkt) {
        cleanup();
        return false;
    }
    const int frameSamples = ctx->frame_size > 0 ? ctx->frame_size : 1024;
    frame->nb_samples = frameSamples;
    frame->format = ctx->sample_fmt;
    ff.av_channel_layout_copy(&frame->ch_layout, &ctx->ch_layout);
    if (ff.av_frame_get_buffer(frame, 0) < 0) {
        cleanup();
        return false;
    }

    auto drainPackets = [&]() -> bool {
        int rc = 0;
        while ((rc = ff.avcodec_receive_packet(ctx, pkt)) >= 0) {
            ff.av_packet_rescale_ts(pkt, ctx->time_base, stream->time_base);
            pkt->stream_index = stream->index;
            if (ff.av_interleaved_write_frame(fmt, pkt) < 0) {
                ff.av_packet_unref(pkt);
                return false;
            }
            ff.av_packet_unref(pkt);
        }
        return rc == AVERROR(EAGAIN) || rc == AVERROR_EOF;
    };

    qint64 pts = 0;
    size_t offset = 0;
    bool ok = true;
    while (offset < pcm.size()) {
        if (ff.av_frame_make_writable(frame) < 0) {
            ok = false;
            break;
        }
        const int chunk = int(std::min<size_t>(size_t(frameSamples), pcm.size() - offset));
        const uint8_t* src[1] = {reinterpret_cast<const uint8_t*>(pcm.data() + offset)};
        if (ff.swr_convert(swr, frame->data, chunk, src, chunk) < 0) {
            ok = false;
            break;
        }
        if (chunk < frameSamples) {
            for (int c = 0; c < ctx->ch_layout.nb_channels; ++c) {
                auto* out = reinterpret_cast<float*>(frame->data[c]);
                std::memset(out + chunk, 0, size_t(frameSamples - chunk) * sizeof(float));
            }
        }
        frame->pts = pts;
        pts += frameSamples;
        if (ff.avcodec_send_frame(ctx, frame) < 0 || !drainPackets()) {
            ok = false;
            break;
        }
        offset += size_t(chunk);
    }

    if (ok) {
        ff.avcodec_send_frame(ctx, nullptr);
        ok = drainPackets();
    }
    if (ok) {
        ok = ff.av_write_trailer(fmt) >= 0;
    }
    cleanup();
    return ok;
}

void VoiceRecorder::finish(bool keep) {
    if (!m_recording) return;
    m_tick.stop();
    m_accepting.store(false);
    const bool hadCapture = m_capture != nullptr;
    m_capture.reset();
    m_durationMs = int(QDateTime::currentMSecsSinceEpoch() - m_startedAt);
    Clip clip = std::exchange(m_active, Clip{});
    clip.durationMs = m_durationMs;
    clip.keep = keep;
    m_recording = false;
    emit recordingChanged();

    std::vector<float> pcm;
    {
        QMutexLocker lock(&m_pcmMutex);
        pcm.swap(m_pcm);
    }

    if (!clip.keep || clip.durationMs < kMinDurationMs) {
        QFile::remove(clip.path);
        return;
    }
    if (hadCapture) {
        if (!writeAacFile(clip.path, pcm)) {
            QFile::remove(clip.path);
            emit failed(QStringLiteral("encode_failed"));
            return;
        }
    }
    if (QFile::exists(clip.path)) emit finished(clip.path, clip.durationMs);
    else QFile::remove(clip.path);
}

}
