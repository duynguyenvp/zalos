#include "server_settings.h"

#include "models/conversation_model.h"
#include "zalo_session.h"

#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>

namespace Zalos::Core::Network {

namespace {

bool parseSettingScalar(const QJsonValue& v, int& out) {
    if (v.isBool()) {
        out = v.toBool() ? 1 : 0;
        return true;
    }
    if (v.isDouble()) {
        out = v.toInt();
        return true;
    }
    if (v.isString()) {
        const QString s = v.toString().trimmed();
        if (s.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0) {
            out = 1;
            return true;
        }
        if (s.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0) {
            out = 0;
            return true;
        }
        bool intOk = false;
        const int n = s.toInt(&intOk);
        if (intOk) {
            out = n;
            return true;
        }
    }
    return false;
}

QJsonObject toSettingsObject(const QJsonValue& value) {
    if (value.isObject()) return value.toObject();
    if (value.isString()) {
        const QJsonDocument doc = QJsonDocument::fromJson(value.toString().toUtf8());
        if (doc.isObject()) return doc.object();
    }
    return {};
}

void collectServerSettings(const QJsonObject& obj, QHash<QString, int>& out, int depth) {
    if (obj.isEmpty() || depth > 2) return;
    if (obj.contains(QLatin1String("data"))) {
        const QJsonObject inner = toSettingsObject(obj.value(QLatin1String("data")));
        if (!inner.isEmpty()) {
            collectServerSettings(inner, out, depth + 1);
        }
    }
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        const QString& key = it.key();
        if (key == QLatin1String("data") || key == QLatin1String("setting")
            || key == QLatin1String("settings") || key == QLatin1String("setting2")) {
            continue;
        }
        if (it.value().isObject()) {
            collectServerSettings(it.value().toObject(), out, depth + 1);
        }
    }
    for (const char* nestedKey : {"setting2", "settings", "setting"}) {
        const QLatin1String key(nestedKey);
        if (!obj.contains(key)) continue;
        const QJsonObject nested = toSettingsObject(obj.value(key));
        if (!nested.isEmpty()) {
            collectServerSettings(nested, out, depth + 1);
        }
    }
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        int val = 0;
        if (parseSettingScalar(it.value(), val)) {
            out[it.key()] = val;
        }
    }
}

}

ServerSettings::ServerSettings(const ServiceHooks& hooks, Models::ConversationModel* conversations, QObject* parent)
    : SessionService(hooks, parent), m_conversations(conversations) {}

void ServerSettings::reset() {
    dropPendingReplies();
    m_values.clear();
}

void ServerSettings::changed() {
    m_conversations->setSplitPriorityInbox(splitPriorityInbox());
    emit serverSettingsChanged();
}

void ServerSettings::applyServerSettings(const QJsonValue& data) {
    const QJsonObject root = toSettingsObject(data);
    if (root.isEmpty()) return;
    QHash<QString, int> parsed;
    collectServerSettings(root, parsed, 0);
    if (parsed.isEmpty()) return;
    m_values.insert(parsed);
    changed();
}

void ServerSettings::setSplitPriorityInbox(bool enabled) {
    setServerSetting(QStringLiteral("archivedChatStatus"), enabled ? 1 : 0);
}

void ServerSettings::loadServerSettings() {
    ZaloSession* s = session();
    if (!s) return;
    s->getSettings(whileCurrent([this](bool ok, const QJsonValue& data, const QString& error, int code) {
        if (ok) applyServerSettings(data);
        else qWarning() << "[ServerSettings] load failed:" << code << error;
    }));
}

void ServerSettings::setServerSetting(const QString& type, int value) {
    ZaloSession* s = session();
    if (!s || type.isEmpty()) return;
    const bool hadPrevious = m_values.contains(type);
    const int previous = m_values.value(type);
    m_values.insert(type, value);
    changed();
    s->updateSetting(type, value, whileCurrent([this, type, hadPrevious, previous](bool ok, const QJsonValue&, const QString& error, int code) {
        if (ok) return;
        if (hadPrevious) m_values.insert(type, previous);
        else m_values.remove(type);
        changed();
        failNotice("Không thể cập nhật cài đặt: ", "Couldn't update setting: ", error, code);
    }));
}

}
