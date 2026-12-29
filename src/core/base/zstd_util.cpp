#include "zstd_util.h"

#include <zstd.h>

namespace Zalos::Core::ZstdUtil {

namespace {

struct ZstdContexts {
    ZSTD_CCtx* cctx = nullptr;
    ZSTD_DCtx* dctx = nullptr;

    ZstdContexts() = default;
    ZstdContexts(const ZstdContexts&) = delete;
    ZstdContexts& operator=(const ZstdContexts&) = delete;

    ~ZstdContexts() { release(); }

    ZSTD_CCtx* ensureCCtx() {
        if (!cctx) cctx = ZSTD_createCCtx();
        return cctx;
    }

    ZSTD_DCtx* ensureDCtx() {
        if (!dctx) dctx = ZSTD_createDCtx();
        return dctx;
    }

    void release() {
        if (cctx) {
            ZSTD_freeCCtx(cctx);
            cctx = nullptr;
        }
        if (dctx) {
            ZSTD_freeDCtx(dctx);
            dctx = nullptr;
        }
    }
};

ZstdContexts& threadContexts() {
    thread_local ZstdContexts contexts;
    return contexts;
}

DecompressStatus fail(QByteArray* out, QByteArray* detail, DecompressStatus status, const QByteArray& why) {
    if (detail) *detail = why;
    if (out) out->clear();
    return status;
}

}

QByteArray compressLevel3(QByteArrayView input) {
    if (input.isEmpty()) return {};
    ZSTD_CCtx* cctx = threadContexts().ensureCCtx();
    if (!cctx) return {};
    const size_t bound = ZSTD_compressBound(static_cast<size_t>(input.size()));
    QByteArray out(static_cast<qsizetype>(bound), Qt::Uninitialized);
    const size_t written =
        ZSTD_compressCCtx(cctx, out.data(), bound, input.data(), static_cast<size_t>(input.size()), 3);
    if (ZSTD_isError(written)) return {};
    out.resize(static_cast<qsizetype>(written));
    return out;
}

DecompressStatus decompress(QByteArrayView compressed, qsizetype maxBytes, QByteArray* out,
                            QByteArray* errorDetail, int windowLogMax) {
    if (!out || maxBytes <= 0 || compressed.isEmpty()) {
        return fail(out, errorDetail, DecompressStatus::Error, QByteArrayLiteral("invalid zstd input"));
    }

    const unsigned long long limit = static_cast<unsigned long long>(maxBytes);
    const size_t srcSize = static_cast<size_t>(compressed.size());
    const unsigned long long contentSize = ZSTD_getFrameContentSize(compressed.data(), srcSize);
    if (contentSize == ZSTD_CONTENTSIZE_ERROR) {
        return fail(out, errorDetail, DecompressStatus::Error, QByteArrayLiteral("invalid zstd frame header"));
    }

    ZSTD_DCtx* dctx = threadContexts().ensureDCtx();
    if (!dctx) {
        return fail(out, errorDetail, DecompressStatus::Error, QByteArrayLiteral("zstd context allocation failed"));
    }

    if (contentSize != ZSTD_CONTENTSIZE_UNKNOWN) {
        const size_t frameSize = ZSTD_findFrameCompressedSize(compressed.data(), srcSize);
        if (!ZSTD_isError(frameSize) && frameSize == srcSize) {
            if (contentSize > limit) {
                return fail(out, errorDetail, DecompressStatus::TooLarge, QByteArrayLiteral("zstd frame too large"));
            }
            if (contentSize == 0) {
                out->clear();
                return DecompressStatus::Ok;
            }
            out->resize(static_cast<qsizetype>(contentSize));
            const size_t res = ZSTD_decompressDCtx(dctx, out->data(), static_cast<size_t>(contentSize),
                                                   compressed.data(), srcSize);
            if (ZSTD_isError(res)) {
                return fail(out, errorDetail, DecompressStatus::Error, QByteArray(ZSTD_getErrorName(res)));
            }
            out->resize(static_cast<qsizetype>(res));
            return DecompressStatus::Ok;
        }
    }

    ZSTD_DCtx_reset(dctx, ZSTD_reset_session_only);
    if (windowLogMax > 0) {
        ZSTD_DCtx_setParameter(dctx, ZSTD_d_windowLogMax, windowLogMax);
    }

    ZSTD_inBuffer in{compressed.data(), srcSize, 0};
    const unsigned long long initial =
        qMax<unsigned long long>(static_cast<unsigned long long>(srcSize) * 4ULL, 64ULL * 1024ULL);
    out->resize(static_cast<qsizetype>(qMin<unsigned long long>(initial, limit)));
    size_t produced = 0;
    size_t remaining = 1;
    while (remaining != 0 || in.pos < in.size) {
        if (produced == static_cast<size_t>(out->size())) {
            if (static_cast<unsigned long long>(out->size()) >= limit) {
                return fail(out, errorDetail, DecompressStatus::TooLarge, QByteArrayLiteral("zstd frame too large"));
            }
            out->resize(static_cast<qsizetype>(
                qMin<unsigned long long>(static_cast<unsigned long long>(out->size()) * 2ULL, limit)));
        }
        ZSTD_outBuffer outBuf{out->data(), static_cast<size_t>(out->size()), produced};
        const size_t inBefore = in.pos;
        remaining = ZSTD_decompressStream(dctx, &outBuf, &in);
        if (ZSTD_isError(remaining)) {
            return fail(out, errorDetail, DecompressStatus::Error, QByteArray(ZSTD_getErrorName(remaining)));
        }
        const bool progressed = outBuf.pos != produced || in.pos != inBefore;
        produced = outBuf.pos;
        if (!progressed && in.pos == in.size && remaining != 0) {
            return fail(out, errorDetail, DecompressStatus::Error, QByteArrayLiteral("truncated zstd frame"));
        }
        if (!progressed && in.pos < in.size && produced < static_cast<size_t>(out->size())) {
            return fail(out, errorDetail, DecompressStatus::Error, QByteArrayLiteral("stalled zstd stream"));
        }
    }
    out->resize(static_cast<qsizetype>(produced));
    return DecompressStatus::Ok;
}

void releaseThreadZstdContexts() {
    threadContexts().release();
}

}
