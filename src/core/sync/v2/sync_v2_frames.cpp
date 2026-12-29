#include "sync/v2/sync_v2_frames.h"

#include "core/base/zstd_util.h"

#include <utility>

namespace Zalos::Core::Sync::V2 {

namespace {

QString utf8(QByteArrayView bytes) {
    return QString::fromUtf8(bytes.data(), bytes.size());
}

bool readVarint(QByteArrayView data, qsizetype* pos, quint64* value) {
    quint64 result = 0;
    for (int shift = 0; shift < 64; shift += 7) {
        if (*pos >= data.size()) return false;
        const quint8 byte = static_cast<quint8>(data[(*pos)++]);
        result |= static_cast<quint64>(byte & 0x7f) << shift;
        if (!(byte & 0x80)) {
            *value = result;
            return true;
        }
    }
    return false;
}

}

bool splitFrames(const QByteArray& data, QVector<QByteArrayView>* frames) {
    frames->clear();
    qsizetype pos = 0;
    while (pos < data.size()) {
        if (data.size() - pos < 4) return false;
        const auto* p = reinterpret_cast<const uchar*>(data.constData() + pos);
        const quint32 length = static_cast<quint32>(p[0]) | (static_cast<quint32>(p[1]) << 8) |
                               (static_cast<quint32>(p[2]) << 16) | (static_cast<quint32>(p[3]) << 24);
        pos += 4;
        if (static_cast<quint64>(data.size() - pos) < length) return false;
        frames->append(QByteArrayView(data).sliced(pos, static_cast<qsizetype>(length)));
        pos += static_cast<qsizetype>(length);
    }
    return true;
}

bool readProtoField(QByteArrayView data, qsizetype* pos, ProtoField* out) {
    quint64 tag = 0;
    if (!readVarint(data, pos, &tag)) return false;
    out->number = static_cast<int>(tag >> 3);
    out->wireType = static_cast<int>(tag & 7);
    out->varint = 0;
    out->bytes = {};
    if (out->number <= 0) return false;
    switch (out->wireType) {
        case 0:
            return readVarint(data, pos, &out->varint);
        case 1:
            if (data.size() - *pos < 8) return false;
            out->bytes = QByteArrayView(data.data() + *pos, 8);
            *pos += 8;
            return true;
        case 2: {
            quint64 length = 0;
            if (!readVarint(data, pos, &length)) return false;
            if (static_cast<quint64>(data.size() - *pos) < length) return false;
            out->bytes = QByteArrayView(data.data() + *pos, static_cast<qsizetype>(length));
            *pos += static_cast<qsizetype>(length);
            return true;
        }
        case 5:
            if (data.size() - *pos < 4) return false;
            out->bytes = QByteArrayView(data.data() + *pos, 4);
            *pos += 4;
            return true;
        default:
            return false;
    }
}

std::optional<QVector<ProtoField>> parseProto(QByteArrayView data) {
    QVector<ProtoField> fields;
    if (!visitProto(data, [&fields](const ProtoField& field) {
            fields.append(field);
            return true;
        })) {
        return std::nullopt;
    }
    return fields;
}

ZstdStatus zstdDecompress(const QByteArray& compressed, QByteArray* out, QByteArray* detail) {
    if (!out) return ZstdStatus::Error;
    constexpr qsizetype kMaxZstdSize = 64 * 1024 * 1024;
    return ZstdUtil::decompress(compressed, kMaxZstdSize, out, detail, 26) == ZstdUtil::DecompressStatus::Ok
               ? ZstdStatus::Ok
               : ZstdStatus::Error;
}

namespace {

std::optional<ParsedSyncV2Attach> parseAttach(QByteArrayView data) {
    ParsedSyncV2Attach att;
    const bool ok = visitProto(data, [&att](const ProtoField& f) {
        if (f.wireType == 0) {
            if (f.number == 9) att.catId = static_cast<int>(f.varint);
            else if (f.number == 10) att.id = static_cast<int>(f.varint);
        } else if (f.wireType == 2) {
            if (f.number == 1) att.attachType = utf8(f.bytes);
            else if (f.number == 3) att.action = utf8(f.bytes);
            else if (f.number == 4) att.params = utf8(f.bytes);
            else if (f.number == 5) att.title = utf8(f.bytes);
            else if (f.number == 6) att.href = utf8(f.bytes);
            else if (f.number == 7) att.thumb = utf8(f.bytes);
            else if (f.number == 8) att.description = utf8(f.bytes);
        }
        return true;
    });
    if (!ok) return std::nullopt;
    return att;
}

std::optional<ParsedSyncV2Mention> parseMention(QByteArrayView data) {
    ParsedSyncV2Mention mention;
    const bool ok = visitProto(data, [&mention](const ProtoField& f) {
        if (f.wireType == 2 && f.number == 1) {
            mention.uid = utf8(f.bytes);
        } else if (f.wireType == 0) {
            if (f.number == 2) mention.pos = static_cast<int>(static_cast<qint32>(f.varint));
            else if (f.number == 3) mention.len = static_cast<int>(static_cast<qint32>(f.varint));
            else if (f.number == 4) mention.type = static_cast<int>(static_cast<qint32>(f.varint));
        }
        return true;
    });
    if (!ok) return std::nullopt;
    return mention;
}

std::optional<ParsedSyncV2Quote> parseQuote(QByteArrayView data) {
    ParsedSyncV2Quote quote;
    const bool ok = visitProto(data, [&quote](const ProtoField& f) {
        if (f.wireType == 2) {
            if (f.number == 1) quote.attach = utf8(f.bytes);
            else if (f.number == 2) quote.ownerId = utf8(f.bytes);
            else if (f.number == 4) quote.fromD = utf8(f.bytes);
            else if (f.number == 7) quote.msg = utf8(f.bytes);
        } else if (f.wireType == 0) {
            if (f.number == 3) quote.ts = f.varint;
            else if (f.number == 5) quote.cliMsgId = f.varint;
            else if (f.number == 6) quote.globalMsgId = f.varint;
            else if (f.number == 8) quote.cliMsgType = static_cast<int>(static_cast<qint32>(f.varint));
            else if (f.number == 9) quote.ttl = f.varint;
        }
        return true;
    });
    if (!ok) return std::nullopt;
    return quote;
}

std::optional<ParsedSyncV2Conversation> parseConversation(QByteArrayView data) {
    ParsedSyncV2Conversation conv;
    bool hasConvType = false;
    const bool ok = visitProto(data, [&conv, &hasConvType](const ProtoField& f) {
        if (f.wireType == 2 && f.number == 1) {
            conv.convId = utf8(f.bytes);
        } else if (f.wireType == 0) {
            if (f.number == 2) {
                conv.convType = static_cast<int>(static_cast<qint32>(f.varint));
                hasConvType = true;
            }
            else if (f.number == 3) conv.respondedByMe = f.varint != 0;
            else if (f.number == 4) conv.lastTs = f.varint;
            else if (f.number == 5) conv.lastGlobalId = f.varint;
            else if (f.number == 6) conv.lastClientId = f.varint;
        } else if (f.number == 2 && f.wireType == 2) {
            return false;
        }
        return true;
    });
    if (!ok || conv.convId.isEmpty() || !hasConvType || (conv.convType != 1 && conv.convType != 2)) {
        return std::nullopt;
    }
    return conv;
}

}

std::optional<ParsedSyncV2Message> parseSyncV2Message(QByteArrayView data) {
    ParsedSyncV2Message msg;
    const bool ok = visitProto(data, [&msg](const ProtoField& f) {
        if (f.wireType == 0) {
            if (f.number == 2) msg.clientId = f.varint;
            else if (f.number == 3) msg.msgStatus = static_cast<int>(f.varint);
            else if (f.number == 4) msg.msgType = static_cast<int>(f.varint);
            else if (f.number == 5) msg.timestamp = f.varint;
            else if (f.number == 6) msg.globalId = QString::number(f.varint);
        } else if (f.wireType == 2) {
            if (f.number == 1) msg.senderId = utf8(f.bytes);
            else if (f.number == 7) msg.content = utf8(f.bytes);
            else if (f.number == 8) {
                visitProto(f.bytes, [&msg](const ProtoField& mf) {
                    if (mf.wireType == 2) {
                        if (mf.number == 1) {
                            if (msg.attaches.size() < 64) {
                                if (const auto att = parseAttach(mf.bytes)) msg.attaches.append(*att);
                            }
                        } else if (mf.number == 2) {
                            if (msg.mentions.size() < 64) {
                                if (const auto mention = parseMention(mf.bytes)) msg.mentions.append(*mention);
                            }
                        } else if (mf.number == 4) {
                            if (const auto quote = parseQuote(mf.bytes)) msg.quote = quote;
                        }
                    } else if (mf.wireType == 0 && mf.number == 6) {
                        msg.ttl = mf.varint;
                    }
                    return true;
                });
            }
        }
        return true;
    });
    if (!ok) return std::nullopt;
    return msg;
}

bool splitSyncV2Chunk(QByteArrayView data, QVector<SyncV2PartitionView>* partitions) {
    if (!partitions) return false;
    return visitProto(data, [partitions](const ProtoField& f) {
        if (f.number != 2 || f.wireType != 2) return true;
        SyncV2PartitionView part;
        const bool ok = visitProto(f.bytes, [&part](const ProtoField& pf) {
            if (pf.number == 1 && pf.wireType == 2) part.id = utf8(pf.bytes);
            else if (pf.number == 2 && pf.wireType == 2) part.messages.append(pf.bytes);
            return true;
        });
        if (ok) partitions->append(std::move(part));
        return true;
    });
}

bool parseSyncV2Chunk(const QByteArray& data, QVector<ParsedSyncV2Partition>* partitions) {
    if (!partitions) return false;
    QVector<SyncV2PartitionView> views;
    if (!splitSyncV2Chunk(data, &views)) return false;
    for (const SyncV2PartitionView& view : std::as_const(views)) {
        ParsedSyncV2Partition part;
        part.id = view.id;
        for (const QByteArrayView bytes : view.messages) {
            if (const auto msg = parseSyncV2Message(bytes)) part.messages.append(*msg);
        }
        partitions->append(std::move(part));
    }
    return true;
}

bool parseSyncV2ConversationChunk(const QByteArray& data,
                                  QVector<ParsedSyncV2Conversation>* conversations) {
    if (!conversations) return false;
    return visitProto(data, [conversations](const ProtoField& f) {
        if (f.number == 2 && f.wireType == 2) {
            const auto conv = parseConversation(f.bytes);
            if (!conv.has_value()) return false;
            conversations->append(*conv);
        }
        return true;
    });
}

}
