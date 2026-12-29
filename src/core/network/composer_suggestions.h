#pragma once

#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

#include "base/bounded_hash.h"
#include "session_service.h"

namespace Zalos::Core::Network {

class StickerStore;

class ComposerSuggestions : public SessionService {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QVariantList stickers READ stickers NOTIFY stickersChanged FINAL)
    Q_PROPERTY(QString phoneCardUid READ phoneCardUid NOTIFY phoneCardChanged FINAL)
    Q_PROPERTY(QString phoneCardName READ phoneCardName NOTIFY phoneCardChanged FINAL)
    Q_PROPERTY(QString phoneCardAvatar READ phoneCardAvatar NOTIFY phoneCardChanged FINAL)

public:
    struct Hooks : ServiceHooks {
        std::function<StickerStore*()> stickerStore;
        std::function<QString()> currentThread;
        std::function<QString(const QString& uid)> displayName;
        std::function<void(const QString& threadId, const QString& uid, const QString& name, const QString& phone)> sendCard;
    };

    explicit ComposerSuggestions(Hooks hooks, QObject* parent = nullptr);

    static QString stickerKeyword(const QString& draft);
    static QString phoneCandidate(const QString& draft);

    QVariantList stickers() const { return m_stickers; }
    QString phoneCardUid() const { return m_phoneCard.value("uid").toString(); }
    QString phoneCardName() const { return m_phoneCard.value("name").toString(); }
    QString phoneCardAvatar() const { return m_phoneCard.value("avatar").toString(); }
    void clearPhoneCard();
    void trimMemory() { m_phoneCardCache.clear(); }
    void reset();

    Q_INVOKABLE void updateStickers(const QString& draft);
    Q_INVOKABLE void updatePhoneCard(const QString& draft);
    Q_INVOKABLE bool sendPhoneCard();
    Q_INVOKABLE void dismissPhoneCard();

signals:
    void stickersChanged();
    void phoneCardChanged();

private:
    void findStickers();
    void lookUpPhone();
    void setPhoneCard(const QVariantMap& card);

    Hooks m_hooks;
    QTimer m_stickerTimer;
    QTimer m_phoneTimer;
    QVariantList m_stickers;
    QString m_stickerDraft;
    quint64 m_stickerSeq{0};
    QVariantMap m_phoneCard;
    QString m_draftPhone;
    BoundedHash<QString, QVariantMap> m_phoneCardCache;
    QSet<QString> m_dismissedPhones;
    bool m_phoneSearchLimited{false};
};

}
