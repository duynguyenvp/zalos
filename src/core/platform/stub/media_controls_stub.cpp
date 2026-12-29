#include "../media_controls.h"

namespace Zalos::Core::Platform {

namespace {

const QString kTrackPath = QStringLiteral("/org/mpris/MediaPlayer2/Track/current");
const QString kNoTrackPath = QStringLiteral("/org/mpris/MediaPlayer2/TrackList/NoTrack");

}

MediaControls::~MediaControls() = default;

bool MediaControls::start() {
    return false;
}

QVariantMap MediaControls::metadataFor(const QString& title, qint64 durationMs) {
    if (title.isEmpty()) return {{QStringLiteral("mpris:trackid"), kNoTrackPath}};
    return {
        {QStringLiteral("mpris:trackid"), kTrackPath},
        {QStringLiteral("mpris:length"), qlonglong(qMax<qint64>(0, durationMs) * 1000)},
        {QStringLiteral("xesam:title"), title},
    };
}

void MediaControls::emitPropertiesChanged(const QVariantMap& changed) {
    Q_UNUSED(changed);
}

}
