#pragma once

#include <QString>

namespace Zalos::Core::Models {

enum class SharedKind : quint8 { Media, Video, File, Link, Voice, Map, Bank };

struct SharedItem {
    QString id;
    QString title;
    QString url;
    QString thumb;
    QString senderName;
    QString timeText;
    qint64 ts{0};
    qint64 fileSize{0};
    int binBank{0};
    SharedKind kind{SharedKind::Media};

    bool isVideo() const { return kind == SharedKind::Video; }
};

}
