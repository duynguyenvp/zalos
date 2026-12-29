#include "media_controls.h"

namespace Zalos::Core::Platform {

MediaControls::MediaControls(QObject* parent) : QObject(parent) {}

QString MediaControls::statusName(Status status) {
    switch (status) {
    case Status::Playing: return QStringLiteral("Playing");
    case Status::Paused: return QStringLiteral("Paused");
    case Status::Stopped: break;
    }
    return QStringLiteral("Stopped");
}

QVariantMap MediaControls::diffProperties(const QVariantMap& before, const QVariantMap& after) {
    QVariantMap changed;
    for (auto it = after.cbegin(); it != after.cend(); ++it) {
        if (!before.contains(it.key()) || before.value(it.key()) != it.value()) changed.insert(it.key(), it.value());
    }
    return changed;
}

void MediaControls::update(Status status, const QString& title, qint64 durationMs, qint64 positionMs) {
    m_status = status;
    m_title = title;
    m_durationMs = durationMs;
    m_positionMs = positionMs;
    if (!m_registered) return;
    QVariantMap current{
        {QStringLiteral("PlaybackStatus"), statusName(status)},
        {QStringLiteral("Metadata"), metadataFor(title, durationMs)},
    };
    const QVariantMap changed = diffProperties(m_lastProperties, current);
    m_lastProperties = current;
    if (!changed.isEmpty()) emitPropertiesChanged(changed);
}

}
