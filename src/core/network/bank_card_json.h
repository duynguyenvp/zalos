#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QString>

#include "bank_catalog.h"

namespace Zalos::Core::Network::Detail {

struct BankCardFields {
    int binBank{0};
    QString bankName;
    QString accountNumber;
    QString accountHolder;
};

inline void scanBankJson(const QJsonValue& v, BankCardFields* out, int depth = 0) {
    if (!out || depth > 6) return;
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        if (out->binBank <= 0) {
            for (const char* k : {"binBank", "bin", "bankBin"}) {
                const int b = o.value(QLatin1String(k)).toVariant().toInt();
                if (b >= 100000) { out->binBank = b; break; }
            }
        }
        if (out->bankName.isEmpty()) {
            for (const char* k : {"bankName", "shortName", "short_name"}) {
                const QString s = o.value(QLatin1String(k)).toString().trimmed();
                if (!s.isEmpty()) { out->bankName = s; break; }
            }
        }
        if (out->accountNumber.isEmpty()) {
            for (const char* k : {"numAccBank", "accountNumber", "bank_number", "accNum", "accountNo"}) {
                const QString s = o.value(QLatin1String(k)).toVariant().toString().trimmed();
                if (!s.isEmpty()) { out->accountNumber = s; break; }
            }
        }
        if (out->accountHolder.isEmpty()) {
            for (const char* k : {"nameAccBank", "accountHolder", "holder_name", "holderName", "accountName",
                                  "bank_account_name", "account_holder_name", "accName", "ownerName"}) {
                const QString s = o.value(QLatin1String(k)).toString().trimmed();
                if (!s.isEmpty() && s != QLatin1String("---")) { out->accountHolder = s; break; }
            }
        }
        for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
            if (it.value().isObject() || it.value().isArray()) {
                scanBankJson(it.value(), out, depth + 1);
            } else if (it.key() == QLatin1String("zinstant_data") && it.value().isString()) {
                const QJsonDocument sub = QJsonDocument::fromJson(it.value().toString().toUtf8());
                if (!sub.isNull()) scanBankJson(sub.isObject() ? QJsonValue(sub.object()) : QJsonValue(sub.array()), out, depth + 1);
            }
        }
    } else if (v.isArray()) {
        for (const QJsonValue& item : v.toArray()) scanBankJson(item, out, depth + 1);
    }
}

inline BankCardFields extractBankCardFields(const QJsonValue& root, const QString& fallbackText = QString()) {
    BankCardFields out;
    scanBankJson(root, &out);
    if (out.bankName.isEmpty() && out.binBank > 0) {
        out.bankName = BankCatalog::shortNameForBin(out.binBank);
    }
    if (out.accountNumber.isEmpty() && !fallbackText.isEmpty()) {
        static const QRegularExpression accRe(QStringLiteral(R"(\b\d{6,20}\b)"));
        const QRegularExpressionMatch m = accRe.match(fallbackText);
        if (m.hasMatch()) out.accountNumber = m.captured(0);
    }
    return out;
}

inline QJsonObject embedBankCardInRaw(QJsonObject raw, const QString& msgId, const QString& cliMsgId,
                                        const QString& convId, qint64 ts, int binBank,
                                        const QString& bankName, const QString& accountNumber,
                                        const QString& accountHolder) {
    if (raw.isEmpty()) {
        raw.insert(QStringLiteral("msgId"), msgId);
        if (!cliMsgId.isEmpty()) raw.insert(QStringLiteral("cliMsgId"), cliMsgId);
        raw.insert(QStringLiteral("uidFrom"), QStringLiteral("0"));
        raw.insert(QStringLiteral("idTo"), convId);
        raw.insert(QStringLiteral("msgType"), QStringLiteral("chat.webcontent"));
        raw.insert(QStringLiteral("ts"), ts);
    }
    QJsonObject contentObj = raw.value(QStringLiteral("content")).toObject();
    const bool contentWasString = raw.value(QStringLiteral("content")).isString();
    if (contentObj.isEmpty() && contentWasString) {
        contentObj = QJsonDocument::fromJson(raw.value(QStringLiteral("content")).toString().toUtf8()).object();
    }
    contentObj.insert(QStringLiteral("action"), QStringLiteral("zinstant.bankcard"));
    contentObj.insert(QStringLiteral("zalosBankCard"), QJsonObject{
        {QStringLiteral("binBank"), binBank},
        {QStringLiteral("bankName"), bankName},
        {QStringLiteral("accountNumber"), accountNumber},
        {QStringLiteral("accountHolder"), accountHolder}
    });
    raw.insert(QStringLiteral("content"), contentWasString
        ? QJsonValue(QString::fromUtf8(QJsonDocument(contentObj).toJson(QJsonDocument::Compact)))
        : QJsonValue(contentObj));
    return raw;
}

}
