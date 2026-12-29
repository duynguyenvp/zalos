#include "composer_suggestions.h"

#include "sticker_store.h"
#include "base/json_view.h"
#include "profile_json.h"
#include "zalo_session.h"

#include <QJsonObject>
#include <QStringList>

#include <utility>

namespace Zalos::Core::Network {

using namespace Detail;

ComposerSuggestions::ComposerSuggestions(Hooks hooks, QObject* parent) : SessionService(hooks, parent), m_hooks(std::move(hooks)) {
    m_stickerTimer.setSingleShot(true);
    m_stickerTimer.setInterval(350);
    connect(&m_stickerTimer, &QTimer::timeout, this, &ComposerSuggestions::findStickers);
    m_phoneTimer.setSingleShot(true);
    m_phoneTimer.setInterval(700);
    connect(&m_phoneTimer, &QTimer::timeout, this, &ComposerSuggestions::lookUpPhone);
}

void ComposerSuggestions::reset() {
    dropPendingReplies();
    ++m_stickerSeq;
    m_stickerTimer.stop();
    m_phoneTimer.stop();
    m_stickerDraft.clear();
    m_draftPhone.clear();
    m_phoneCard.clear();
    m_phoneCardCache.clear();
    m_dismissedPhones.clear();
    m_phoneSearchLimited = false;
    const bool hadStickers = !m_stickers.isEmpty();
    m_stickers.clear();
    emit phoneCardChanged();
    if (hadStickers) emit stickersChanged();
}

QString ComposerSuggestions::stickerKeyword(const QString& draft) {
    const QString trimmed = draft.trimmed();
    if (trimmed.contains(QLatin1Char('\n'))) return {};
    const QStringList words = trimmed.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) return {};
    const QString word = words.constLast();
    return word.size() >= 2 && word.size() <= 32 ? word : QString();
}

void ComposerSuggestions::updateStickers(const QString& draft) {
    m_stickerDraft = draft;
    m_stickerTimer.start();
}

void ComposerSuggestions::findStickers() {
    constexpr int kSuggestionLimit = 12;
    StickerStore* store = session() ? m_hooks.stickerStore() : nullptr;
    const QString fallback = stickerKeyword(m_stickerDraft);
    const QString keyword = store ? store->suggestKeyword(m_stickerDraft, fallback) : fallback;
    const quint64 seq = ++m_stickerSeq;
    if (!m_stickers.isEmpty()) {
        m_stickers.clear();
        emit stickersChanged();
    }
    if (keyword.isEmpty() || !store) return;
    store->lookup(keyword, kSuggestionLimit, whileCurrent([this, seq](const QVariantList& list) {
        if (seq != m_stickerSeq || !session()) return;
        m_stickers = list;
        emit stickersChanged();
    }));
}

QString ComposerSuggestions::phoneCandidate(const QString& draft) {
    const QString trimmed = draft.trimmed();
    if (trimmed.isEmpty() || trimmed.size() > 20) return {};
    int digits = 0;
    for (qsizetype i = 0; i < trimmed.size(); ++i) {
        const QChar ch = trimmed.at(i);
        if (ch.isDigit() && ch.unicode() < 128) {
            ++digits;
        } else if (ch == QLatin1Char('+')) {
            if (i != 0) return {};
        } else if (ch != QLatin1Char(' ') && ch != QLatin1Char('.') && ch != QLatin1Char('-')) {
            return {};
        }
    }
    if (digits < 9 || digits > 13) return {};
    const QString normalized = ZaloSession::normalizePhoneForSearch(trimmed);
    if (!normalized.startsWith(QLatin1String("84")) || normalized.size() < 11 || normalized.size() > 12) return {};
    return normalized;
}

void ComposerSuggestions::setPhoneCard(const QVariantMap& card) {
    if (m_phoneCard == card) return;
    m_phoneCard = card;
    emit phoneCardChanged();
}

void ComposerSuggestions::clearPhoneCard() {
    m_phoneTimer.stop();
    m_draftPhone.clear();
    setPhoneCard({});
}

void ComposerSuggestions::updatePhoneCard(const QString& draft) {
    const QString phone = phoneCandidate(draft);
    m_draftPhone = phone;
    if (phone.isEmpty() || m_dismissedPhones.contains(phone)) {
        m_phoneTimer.stop();
        setPhoneCard({});
        return;
    }
    if (m_phoneCard.value("phone").toString() == phone) return;
    setPhoneCard({});
    m_phoneTimer.start();
}

void ComposerSuggestions::lookUpPhone() {
    const QString phone = m_draftPhone;
    if (phone.isEmpty() || !session()) return;
    const auto cached = m_phoneCardCache.constFind(phone);
    if (cached != m_phoneCardCache.cend()) {
        setPhoneCard(cached.value());
        return;
    }
    if (m_phoneSearchLimited) return;
    session()->findUserByPhone(phone, whileCurrent([this, phone](bool ok, const QJsonValue& data, const QString&, int code) {
        if (code == 312 || code == 313) {
            m_phoneSearchLimited = true;
            return;
        }
        const QJsonObject obj = data.toObject();
        const QString uid = idOf(obj.value("uid"));
        if (!ok && uid.isEmpty() && code != 216) return;
        QVariantMap card;
        if (!uid.isEmpty()) {
            card = QVariantMap{{"uid", uid}, {"name", pickName(obj)}, {"avatar", obj.value("avatar").toString()}, {"phone", phone}};
            if (card.value("name").toString().isEmpty()) card.insert("name", m_hooks.displayName(uid));
        }
        m_phoneCardCache.insert(phone, card);
        while (m_phoneCardCache.size() > 200) m_phoneCardCache.removeOldest();
        if (m_draftPhone == phone && !m_dismissedPhones.contains(phone)) setPhoneCard(card);
    }));
}

bool ComposerSuggestions::sendPhoneCard() {
    const QString uid = m_phoneCard.value("uid").toString();
    const QString threadId = m_hooks.currentThread();
    if (uid.isEmpty() || threadId.isEmpty()) return false;
    m_hooks.sendCard(threadId, uid, m_phoneCard.value("name").toString(),
                     normalizeDisplayPhone(m_phoneCard.value("phone").toString()));
    setPhoneCard({});
    return true;
}

void ComposerSuggestions::dismissPhoneCard() {
    const QString phone = m_phoneCard.value("phone").toString();
    if (!phone.isEmpty()) m_dismissedPhones.insert(phone);
    setPhoneCard({});
}

}
