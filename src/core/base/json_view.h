#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLatin1StringView>
#include <QString>
#include <QVariant>

namespace Zalos::Core {

inline bool jsonStringIs(const QJsonValue& value, QLatin1StringView text) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    return value.toStringView() == QAnyStringView(text);
#else
    return value.toString() == text;
#endif
}


inline QString compactJson(const QJsonObject& obj) {
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

inline QString compactJsonArray(const QJsonArray& arr) {
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

inline QString jsonIdText(const QJsonValue& value) {
    if (value.isString()) return value.toString();
    if (!value.isDouble()) return {};
    const double number = value.toDouble();
    if (number >= -9.2e18 && number <= 9.2e18) return QString::number(value.toInteger(qint64(number)));
    return QString::number(number, 'f', 0);
}

inline qint64 jsonInt64(const QJsonValue& v, qint64 fallback = 0) {
    if (v.isDouble()) return v.toInteger(fallback);
    if (v.isString()) {
        bool ok = false;
        const qint64 n = v.toString().toLongLong(&ok);
        return ok ? n : fallback;
    }
    if (v.isBool()) return v.toBool() ? 1 : 0;
    return fallback;
}

inline int jsonInt32(const QJsonValue& v, int fallback = 0) {
    return static_cast<int>(jsonInt64(v, fallback));
}

inline QString jsonStr(const QJsonValue& v) {
    if (v.isString()) return v.toString();
    if (v.isDouble()) return jsonIdText(v);
    if (v.isBool()) return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    return {};
}

inline QJsonObject jsonObjectOf(const QJsonValue& value) {
    return value.isString() ? QJsonDocument::fromJson(value.toString().toUtf8()).object() : value.toObject();
}

inline QJsonValue parseMaybeJsonString(const QJsonValue& value) {
    if (!value.isString()) return value;
    const QJsonDocument doc = QJsonDocument::fromJson(value.toString().toUtf8());
    if (doc.isObject()) return doc.object();
    if (doc.isArray()) return doc.array();
    return value;
}

inline QString idOf(const QJsonValue& v) {
    if (v.isString()) return v.toString();
    return v.isDouble() ? jsonIdText(v) : v.toVariant().toString();
}

}
