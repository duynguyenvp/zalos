#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

#include "base/bounded_hash.h"
#include "models/message_model.h"
#include "session_service.h"

namespace Zalos::Core::Models { class ConversationModel; }
namespace Zalos::Core::Offline { class ZaloOfflineStore; }

namespace Zalos::Core::Network {

class BankAccounts;
class BankDirectory;
namespace Detail { struct BankCardFields; }

class BankCards : public SessionService {
    Q_OBJECT
    QML_ANONYMOUS

public:
    struct Hooks : ServiceHooks {
        std::function<QString()> currentConversation;
        std::function<QStringList()> openThreads;
        std::function<bool(const QString& convId)> isGroup;
        std::function<bool()> cacheUsable;
        std::function<Models::MessageItem(const QString& convId)> newOutgoing;
        std::function<QJsonObject(const QString& msgId)> rawMessage;
        std::function<void(const QString& msgId, const QJsonObject& raw)> rememberRaw;
        std::function<void(const QString& url, std::function<void(const QByteArray&, const QString&)> done)> fetchBytes;
    };

    BankCards(Hooks hooks, BankAccounts* accounts, BankDirectory* directory, Models::MessageModel* messages,
              Models::ConversationModel* conversations, Offline::ZaloOfflineStore* store, QObject* parent = nullptr);

    void reset() override;
    void trimMemory() { m_fetching.clear(); }

    Q_INVOKABLE void sendBankCard(int binBank, const QString& numAccBank, const QString& nameAccBank);
    void resolve(const QString& convId, const Models::MessageItem& item);
    void backfillHolders();
    void restoreHolder(const QString& convId, Models::MessageItem* row, const QJsonObject& raw);
    void keepMerged(const QString& convId, Models::MessageItem* item, QJsonObject* raw);

private:
    bool fillHolder(Models::MessageItem* item) const;
    void applyFetched(const QString& convId, const QString& msgId, const QByteArray& bytes);
    QJsonObject remember(const QString& convId, const Models::MessageItem& item, const QJsonObject& raw,
                         const Detail::BankCardFields& card) const;
    void save(const QString& convId, const Models::MessageItem& item, const QJsonObject& raw,
              const Detail::BankCardFields& card) const;

    Hooks m_hooks;
    BankAccounts* m_accounts;
    BankDirectory* m_directory;
    Models::MessageModel* m_messages;
    Models::ConversationModel* m_conversations;
    Offline::ZaloOfflineStore* m_store;
    QSet<QString> m_fetching;
    BoundedSet<QString> m_resolved;
};

}
