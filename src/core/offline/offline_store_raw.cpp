#include "offline_store.h"

#include "core/base/zstd_util.h"
#include "offline_store_internal.h"

#include <QJsonDocument>
#include <QUrl>
#include <QtEndian>

namespace Zalos::Core::Offline {

using namespace StoreInternal;

QJsonObject ZaloOfflineStore::recalledRaw(const QJsonObject& raw) {
    static const QLatin1String keys[] = {QLatin1String("msgId"), QLatin1String("cliMsgId"), QLatin1String("globalMsgId"),
                                         QLatin1String("uidFrom"), QLatin1String("idTo"), QLatin1String("ts"),
                                         QLatin1String("msgType")};
    QJsonObject out;
    for (const QLatin1String& key : keys) {
        const QJsonValue value = raw.value(key);
        if (!value.isUndefined() && !value.isNull()) out.insert(key, value);
    }
    return out;
}

QByteArray ZaloOfflineStore::encodeRaw(const QJsonObject& raw) {
    if (raw.isEmpty()) return {};
    const QByteArray json = QJsonDocument(raw).toJson(QJsonDocument::Compact);
    return ZstdUtil::compressLevel3(json);
}

QJsonObject ZaloOfflineStore::decodeRaw(const QVariant& stored) {
    if (!stored.isValid() || stored.isNull()) return {};
    QByteArray bytes;
    if (stored.typeId() == QMetaType::QByteArray) {
        bytes = stored.toByteArray();
        if (!bytes.isEmpty() && bytes.at(0) != '{') {
            if (bytes.size() < 4) return {};
            const auto b0 = static_cast<unsigned char>(bytes.at(0));
            const auto b1 = static_cast<unsigned char>(bytes.at(1));
            const auto b2 = static_cast<unsigned char>(bytes.at(2));
            const auto b3 = static_cast<unsigned char>(bytes.at(3));
            if (b0 == 0x28 && b1 == 0xB5 && b2 == 0x2F && b3 == 0xFD) {
                constexpr qsizetype kMaxRawSize = 16 * 1024 * 1024;
                QByteArray decompressed;
                if (ZstdUtil::decompress(bytes, kMaxRawSize, &decompressed, nullptr, 24)
                    != ZstdUtil::DecompressStatus::Ok) {
                    return {};
                }
                bytes = std::move(decompressed);
            } else {
                const quint32 expectedSize = qFromBigEndian<quint32>(bytes.constData());
                if (expectedSize > 16u * 1024u * 1024u) return {};
                bytes = qUncompress(bytes);
            }
        }
    } else {
        bytes = stored.toString().toUtf8();
    }
    return bytes.isEmpty() ? QJsonObject() : QJsonDocument::fromJson(bytes).object();
}

bool ZaloOfflineStore::isAnimatedImageHref(const QString& msgType, const QString& href) {
    if (href.isEmpty()) return false;
    if (msgType == QLatin1String("chat.gif")) return true;
    const QUrl hrefUrl(href);
    const QString hrefPath = hrefUrl.path().toLower();
    const QString hrefHost = hrefUrl.host().toLower();
    return hrefPath.endsWith(QLatin1String(".gif")) || hrefPath.endsWith(QLatin1String("_gif"))
           || hrefHost.contains(QLatin1String("zgif")) || hrefHost.contains(QLatin1String("zalo-gif"));
}

qint64 ZaloOfflineStore::expiryOf(const QJsonObject& raw, qint64 ts) {
    static const QSet<QString> broadcast{QStringLiteral("chat.webcontent"), QStringLiteral("chat.webcontent.v2"),
                                         QStringLiteral("chat.list.action"), QStringLiteral("chat.ecard")};
    if (ts <= 0 || broadcast.contains(raw.value("msgType").toString())) return 0;
    const qint64 ttl = raw.value("ttl").toVariant().toLongLong();
    return ttl > 0 ? ts + ttl : 0;
}

}
