#include "base/epoch_time.h"
#include "network/conversation_actions.h"
#include "network/group_admin.h"
#include "network/zalo_api_client.h"
#include "offline/media_archive.h"
#include "zalo_client_internal.h"
#include "base/background_job.h"
#include "bank_catalog.h"
#include "message_removal.h"
#include "read_state.h"
#include "base/app_settings.h"
#include "base/json_view.h"
#include "guarded_network_access_manager.h"

#include <QPointer>

#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace Zalos::Core::Network {

using namespace Detail;

bool ZaloClient::currentConversationIsGroup() const {
    return !m_currentConvId.isEmpty() &&
           (m_groupIds.contains(m_currentConvId) || m_conversationModel->conversation(m_currentConvId).isGroup);
}

int ZaloClient::currentConversationMemberCount() const {
    return m_groups.value(m_currentConvId).memberCount;
}

int ZaloClient::currentGroupPendingCount() const {
    return m_groupAdmin->pendingCountFor(m_currentConvId);
}

bool ZaloClient::currentConversationPinned() const {
    return m_conversationModel->conversation(m_currentConvId).isPinned;
}

bool ZaloClient::currentConversationMuted() const {
    return m_conversationActions->isMuted(m_currentConvId);
}

QString ZaloClient::myCloudId() const {
    return m_apiClient->session()->send2meId();
}

QString ZaloClient::myCloudAvatar() const {
    const QString id = myCloudId();
    if (id.isEmpty()) return {};
    const QString u = m_users.value(id).avatar;
    if (!u.isEmpty()) return u;
    if (m_conversationModel) {
        const QString c = m_conversationModel->conversation(id).avatarUrl;
        if (!c.isEmpty()) return c;
    }
    return currentConversationIsCloud() ? m_currentConvAvatar : QString();
}

void ZaloClient::openMyCloud() {
    const QString id = myCloudId();
    if (id.isEmpty()) {
        emit notice(L("My Documents chưa sẵn sàng.", "My Documents isn't available yet."));
        return;
    }
    openConversationWithContact(id, L("My Documents", "My Documents"), m_users.value(id).avatar);
}

void ZaloClient::openMessagesTab() {
    setCurrentNavigationTab(QStringLiteral("messages"));
    const QString cloud = myCloudId();
    if (m_currentConvId.isEmpty() || cloud.isEmpty() || m_currentConvId != cloud) return;
    if (!m_lastChatId.isEmpty() && m_lastChatId != cloud && m_conversationModel->contains(m_lastChatId)) {
        selectConversation(m_lastChatId, QString(), QString());
    } else {
        openWelcomeScreen();
    }
}

void ZaloClient::openConversationWithContact(const QString& id, const QString& name, const QString& avatarUrl) {
    if (!id.isEmpty() && id == m_myUid) {
        openMyCloud();
        return;
    }
    const bool isGroup = isGroupThread(id);
    if (!m_conversationModel->contains(id)) {
        ensureConversation(id, isGroup);
        m_conversationModel->updateProfile(id, name, avatarUrl);
        if (m_offlineStore && m_conversationModel->contains(id)) m_offlineStore->saveConversation(m_conversationModel->conversation(id));
    }
    setCurrentNavigationTab("messages");
    selectConversation(id, name, avatarUrl);
}

void ZaloClient::openContactAtRow(int row) {
    if (!m_contactModel) return;
    const QString id = m_contactModel->idAtRow(row);
    if (id.isEmpty()) return;
    if (id != myCloudId() && m_contactModel->isPersonAtRow(row)) {
        viewProfile(id);
        return;
    }
    openConversationWithContact(id, m_contactModel->nameAtRow(row), m_contactModel->avatarAtRow(row));
}

void ZaloClient::openConversationAtRow(int row) {
    if (!m_conversationModel) return;
    const QString targetId = m_conversationModel->idAtRow(row);
    if (targetId.isEmpty()) return;
    if (needsHiddenPin(targetId)) {
        requestHiddenFlow(QStringLiteral("open"), targetId, false);
        return;
    }
    selectConversation(targetId, QString(), QString());
}

void ZaloClient::deleteConversation(const QString& id) {
    if (id.isEmpty()) return;
    if (m_readOnlyThreads.contains(id)) {
        purgeConversation(id, [this, id](bool) { m_removal->finishDelete(id); });
        if (!isGroupChatDeleted(id)) {
            m_readOnlyThreads.remove(id);
            saveReadOnlyThreads();
        }
        emit notice(L("Đã xóa hội thoại.", "Conversation deleted."));
        return;
    }
    auto restore = [this, id]() {
        m_removal->restoreConversation(id);
    };
    if (!m_isLoggedIn) {
        restore();
        return;
    }
    const QString lastId = m_messageModel->latestMessageId(id);
    const QJsonObject last = rawMessage(lastId);
    if (last.isEmpty()) {
        restore();
        emit notice(L("Chưa tải được tin nhắn mới nhất của hội thoại nên chưa thể xóa. Hãy mở hội thoại rồi thử lại.",
                      "The latest message of this chat isn't loaded yet. Open the chat and try again."));
        return;
    }
    m_apiClient->session()->deleteConversation(id, isGroupThread(id), last,
        [this, id, lastId, restore](bool ok, const QJsonValue&, const QString& error, int code) {
            if (!ok) {
                restore();
                failNotice("Không thể xóa hội thoại: ", "Couldn't delete the conversation: ", error, code);
                return;
            }
            const std::optional<Models::ConversationItem> staged = m_removal->takeDeletedConversation(id);
            const bool undoFlow = staged.has_value();
            m_messageModel->removeMessagesUpTo(id, lastId);
            const bool partial = m_messageModel->threadSize(id) > 0;
            if (partial) {
                if (staged) m_conversationModel->upsertConversation(*staged);
            } else {
                forgetConversation(id);
            }
            deleteLocalHistoryAsync(id, lastId, !partial, [this, id, undoFlow](bool localOk) {
                m_removal->finishDelete(id);
                if (!localOk) {
                    emit notice(L("Đã xóa trên Zalo nhưng chưa xóa được lịch sử trên máy.",
                                  "Deleted on Zalo, but its local history couldn't be cleared."));
                } else if (!undoFlow) {
                    emit notice(L("Đã xóa hội thoại.", "Conversation deleted."));
                }
            });
        });
}

void ZaloClient::forgetConversation(const QString& id) {
    if (id == m_currentConvId) openWelcomeScreen();
    m_messageModel->clearThread(id);
    m_conversationModel->removeConversation(id);
    m_historyLoaded.remove(id);
    m_historyExhausted.remove(id);
    m_cloudPageState.remove(id);
    m_readState->forgetMark(id);
    if (m_mediaArchive) m_mediaArchive->removeForConversation(id);
}

void ZaloClient::purgeConversation(const QString& id, std::function<void(bool)> done) {
    forgetConversation(id);
    m_groupIds.remove(id);
    m_groups.remove(id);
    m_groupVersions.remove(id);
    m_groupRosters.remove(id);
    m_groupMembersCache.remove(id);
    deleteLocalHistoryAsync(id, QString(), true, std::move(done));
    rebuildContacts();
}

void ZaloClient::deleteLeftGroupChat(const QString& groupId) {
    m_readOnlyThreads.insert(groupId, QStringLiteral("deleted"));
    saveReadOnlyThreads();
    dropLockedDraft(groupId);
    purgeConversation(groupId, [this](bool localOk) {
        emit notice(localOk ? L("Đã rời nhóm và xóa cuộc trò chuyện", "Left the group and deleted the chat")
                            : L("Đã rời nhóm nhưng chưa xóa được lịch sử trên máy.",
                                "Left the group, but its local history couldn't be cleared."));
    });
}

void ZaloClient::restoreDeletedGroupChat(const QString& groupId) {
    if (!isGroupChatDeleted(groupId)) return;
    m_readOnlyThreads.remove(groupId);
    saveReadOnlyThreads();
}

void ZaloClient::deleteLocalHistoryAsync(const QString& convId, const QString& lastMsgId, bool wholeConversation,
                                         std::function<void(bool)> done) {
    if (!m_offlineStore) {
        QMetaObject::invokeMethod(this, [done]() { done(true); }, Qt::QueuedConnection);
        return;
    }
    const QString path = m_offlineStore->databasePath();
    runInBackground<bool>(
        this,
        [path, convId, lastMsgId, wholeConversation]() {
            return Offline::ZaloOfflineStore::deleteMessagesUpToAt(path, convId, lastMsgId, wholeConversation);
        },
        [this, done](bool ok) {
            emit notificationSourcesChanged();
            done(ok);
        });
}


}
