#pragma once

#include <QString>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace Zalos::Core::Media {

struct FFmpegApi {
    bool loaded{false};
    QString error;

    AVFormatContext* (*avformat_alloc_context)(void){nullptr};
    int (*avformat_alloc_output_context2)(AVFormatContext**, const AVOutputFormat*, const char*, const char*){nullptr};
    void (*avformat_free_context)(AVFormatContext*){nullptr};
    int (*avformat_open_input)(AVFormatContext**, const char*, const AVInputFormat*, AVDictionary**){nullptr};
    void (*avformat_close_input)(AVFormatContext**){nullptr};
    int (*avformat_find_stream_info)(AVFormatContext*, AVDictionary**){nullptr};
    AVStream* (*avformat_new_stream)(AVFormatContext*, const AVCodec*){nullptr};
    int (*avformat_write_header)(AVFormatContext*, AVDictionary**){nullptr};
    int (*av_write_trailer)(AVFormatContext*){nullptr};
    int (*av_interleaved_write_frame)(AVFormatContext*, AVPacket*){nullptr};
    int (*av_read_frame)(AVFormatContext*, AVPacket*){nullptr};
    int (*av_seek_frame)(AVFormatContext*, int, int64_t, int){nullptr};
    int (*av_find_best_stream)(AVFormatContext*, enum AVMediaType, int, int, const AVCodec**, int){nullptr};
    AVIOContext* (*avio_alloc_context)(unsigned char*, int, int, void*,
                                       int (*)(void*, uint8_t*, int),
                                       int (*)(void*, const uint8_t*, int),
                                       int64_t (*)(void*, int64_t, int)){nullptr};
    void (*avio_context_free)(AVIOContext**){nullptr};
    int (*avio_open)(AVIOContext**, const char*, int){nullptr};
    int (*avio_closep)(AVIOContext**){nullptr};

    const AVCodec* (*avcodec_find_decoder)(enum AVCodecID){nullptr};
    const AVCodec* (*avcodec_find_encoder)(enum AVCodecID){nullptr};
    AVCodecContext* (*avcodec_alloc_context3)(const AVCodec*){nullptr};
    void (*avcodec_free_context)(AVCodecContext**){nullptr};
    int (*avcodec_parameters_to_context)(AVCodecContext*, const AVCodecParameters*){nullptr};
    int (*avcodec_parameters_from_context)(AVCodecParameters*, const AVCodecContext*){nullptr};
    int (*avcodec_open2)(AVCodecContext*, const AVCodec*, AVDictionary**){nullptr};
    int (*avcodec_send_packet)(AVCodecContext*, const AVPacket*){nullptr};
    int (*avcodec_receive_frame)(AVCodecContext*, AVFrame*){nullptr};
    int (*avcodec_send_frame)(AVCodecContext*, const AVFrame*){nullptr};
    int (*avcodec_receive_packet)(AVCodecContext*, AVPacket*){nullptr};
    void (*avcodec_flush_buffers)(AVCodecContext*){nullptr};

    AVPacket* (*av_packet_alloc)(void){nullptr};
    void (*av_packet_free)(AVPacket**){nullptr};
    void (*av_packet_unref)(AVPacket*){nullptr};
    void (*av_packet_move_ref)(AVPacket*, AVPacket*){nullptr};
    void (*av_packet_rescale_ts)(AVPacket*, AVRational, AVRational){nullptr};
    AVFrame* (*av_frame_alloc)(void){nullptr};
    void (*av_frame_free)(AVFrame**){nullptr};
    void (*av_frame_unref)(AVFrame*){nullptr};
    int (*av_frame_get_buffer)(AVFrame*, int){nullptr};
    int (*av_frame_make_writable)(AVFrame*){nullptr};
    int64_t (*av_frame_get_best_effort_timestamp)(const AVFrame*){nullptr};
    void* (*av_malloc)(size_t){nullptr};
    void (*av_free)(void*){nullptr};
    int (*av_channel_layout_default)(AVChannelLayout*, int){nullptr};
    void (*av_channel_layout_uninit)(AVChannelLayout*){nullptr};
    int (*av_channel_layout_copy)(AVChannelLayout*, const AVChannelLayout*){nullptr};
    int64_t (*av_rescale_q)(int64_t, AVRational, AVRational){nullptr};
    int (*av_strerror)(int, char*, size_t){nullptr};
    int (*av_dict_set)(AVDictionary**, const char*, const char*, int){nullptr};
    void (*av_dict_free)(AVDictionary**){nullptr};

    int (*swr_alloc_set_opts2)(SwrContext**, const AVChannelLayout*, enum AVSampleFormat, int,
                               const AVChannelLayout*, enum AVSampleFormat, int, int, void*){nullptr};
    int (*swr_init)(SwrContext*){nullptr};
    void (*swr_free)(SwrContext**){nullptr};
    int (*swr_convert)(SwrContext*, uint8_t* const*, int, const uint8_t* const*, int){nullptr};
    int64_t (*swr_get_delay)(SwrContext*, int64_t){nullptr};

    SwsContext* (*sws_getContext)(int, int, enum AVPixelFormat, int, int, enum AVPixelFormat,
                                  int, SwsFilter*, SwsFilter*, const double*){nullptr};
    void (*sws_freeContext)(SwsContext*){nullptr};
    int (*sws_scale)(SwsContext*, const uint8_t* const[], const int[], int, int,
                     uint8_t* const[], const int[]){nullptr};
};

const FFmpegApi& loadFFmpeg();
bool ffmpegAvailable();

}
