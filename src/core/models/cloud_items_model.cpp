#include "models/cloud_items_model.h"
#include "base/epoch_time.h"
#include "base/text_fold.h"

#include <QDateTime>

#include <algorithm>
#include <utility>

namespace Zalos::Core::Models {

namespace {

const QStringList kTabKeys{QStringLiteral("all"), QStringLiteral("media"), QStringLiteral("video"),
                           QStringLiteral("file"), QStringLiteral("link"), QStringLiteral("voice"),
                           QStringLiteral("map"), QStringLiteral("bank")};

const QString& tabKeyOf(SharedKind kind) {
    return kTabKeys.at(1 + int(kind));
}

QString cloudTimeText(const SharedItem& row) {
    if (!row.timeText.isEmpty() || row.ts < kMinPlausibleEpochMs) return row.timeText;
    return QDateTime::fromMSecsSinceEpoch(row.ts).toString(QStringLiteral("dd/MM/yyyy HH:mm"));
}

QString cloudDayKey(const SharedItem& row) {
    if (row.ts < kMinPlausibleEpochMs) return {};
    return QDateTime::fromMSecsSinceEpoch(row.ts).toString(QStringLiteral("yyyy-MM-dd"));
}

}

CloudItemsModel::CloudItemsModel(Provider provider, QObject* parent)
    : QAbstractListModel(parent), m_provider(std::move(provider)) {}

int CloudItemsModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_view.size());
}

QVariant CloudItemsModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_view.size()) return {};
    const SharedItem& row = m_source.at(m_view.at(index.row())).row;
    switch (role) {
    case MsgIdRole: return row.id;
    case ItemTypeRole: return tabKeyOf(row.kind);
    case TitleRole: return row.title;
    case ThumbRole: return row.thumb;
    case FileSizeRole: return double(row.fileSize);
    case BinBankRole: return row.binBank;
    case LabelRole: return row.title.isEmpty() ? row.url : row.title;
    case TimeTextRole: return cloudTimeText(row);
    case DayKeyRole: return groupedByDay() ? cloudDayKey(row) : QString();
    case PickedRole: return m_selected.contains(row.id);
    default: return {};
    }
}

QHash<int, QByteArray> CloudItemsModel::roleNames() const {
    static const QHash<int, QByteArray> kRoles{
        {MsgIdRole, "msgId"},
        {ItemTypeRole, "itemType"},
        {TitleRole, "title"},
        {ThumbRole, "thumb"},
        {FileSizeRole, "fileSize"},
        {BinBankRole, "binBank"},
        {LabelRole, "label"},
        {TimeTextRole, "timeText"},
        {DayKeyRole, "dayKey"},
        {PickedRole, "picked"}
    };
    return kRoles;
}

void CloudItemsModel::setActiveTab(int tab) {
    const int clamped = std::clamp(tab, 0, int(kTabKeys.size()) - 1);
    if (clamped == m_activeTab) return;
    m_activeTab = clamped;
    refresh();
}

void CloudItemsModel::setSortMode(int mode) {
    if (mode == m_sortMode) return;
    m_sortMode = mode;
    rebuildView();
}

void CloudItemsModel::setSearchText(const QString& text) {
    if (text == m_searchText) return;
    m_searchText = text;
    rebuildView();
}

void CloudItemsModel::refresh() {
    QVector<SharedItem> rows = m_provider(kTabKeys.at(0));
    QList<int> counts(kTabKeys.size(), 0);
    counts[0] = int(rows.size());
    for (const SharedItem& row : std::as_const(rows)) ++counts[1 + int(row.kind)];
    m_tabCounts = counts;
    emit countsChanged();

    if (m_activeTab != 0) rows = m_provider(kTabKeys.at(m_activeTab));
    QVector<Item> source;
    source.reserve(rows.size());
    for (SharedItem& row : rows) {
        const QString foldedTitle = foldForSearch(row.title);
        const QString foldedUrl = foldForSearch(row.url);
        source.append(Item{std::move(row), foldedTitle, foldedUrl});
    }
    setSource(std::move(source));

    QStringList kept;
    for (const Item& item : std::as_const(m_source)) {
        if (m_selected.contains(item.row.id)) kept.append(item.row.id);
    }
    m_selected = kept;
    emit selectionChanged();

    rebuildView();
}

void CloudItemsModel::reset() {
    m_activeTab = 0;
    m_sortMode = 0;
    m_searchText.clear();
    m_selected.clear();
    m_menuTargets.clear();
    emit menuChanged();
    refresh();
}

void CloudItemsModel::toggleSelected(const QString& msgId) {
    if (msgId.isEmpty()) return;
    if (m_selected.contains(msgId)) m_selected.removeAll(msgId);
    else m_selected.append(msgId);
    notifySelectionChanged();
}

void CloudItemsModel::prepareMenu(const QString& msgId) {
    m_menuTargets = m_selected.contains(msgId) ? m_selected : QStringList{msgId};
    emit menuChanged();
}

void CloudItemsModel::open(int row) {
    if (row < 0 || row >= m_view.size()) return;
    const SharedItem item = m_source.at(m_view.at(row)).row;
    switch (item.kind) {
    case SharedKind::Link:
    case SharedKind::Map:
        if (!item.url.isEmpty()) emit linkPicked(item.url, item.title);
        break;
    case SharedKind::Bank:
        emit messagePicked(item.id);
        break;
    default:
        emit filePicked(item.url, item.title);
        break;
    }
}

void CloudItemsModel::click(int row) {
    if (row < 0 || row >= m_view.size()) return;
    if (m_selected.isEmpty()) open(row);
    else toggleSelected(QString(m_source.at(m_view.at(row)).row.id));
}

void CloudItemsModel::clearSelection() {
    if (m_selected.isEmpty()) return;
    m_selected.clear();
    notifySelectionChanged();
}

void CloudItemsModel::dropItems(const QStringList& msgIds) {
    if (msgIds.isEmpty()) return;
    QVector<Item> kept;
    kept.reserve(m_source.size());
    bool removed = false;
    for (const Item& item : std::as_const(m_source)) {
        if (!msgIds.contains(item.row.id)) {
            kept.append(item);
            continue;
        }
        removed = true;
        m_tabCounts[0] = std::max(0, m_tabCounts.at(0) - 1);
        const int idx = 1 + int(item.row.kind);
        m_tabCounts[idx] = std::max(0, m_tabCounts.at(idx) - 1);
    }
    const qsizetype selectedBefore = m_selected.size();
    const qsizetype menuBefore = m_menuTargets.size();
    for (const QString& id : msgIds) {
        m_selected.removeAll(id);
        m_menuTargets.removeAll(id);
    }
    if (m_menuTargets.size() != menuBefore) emit menuChanged();
    if (!removed) {
        if (m_selected.size() != selectedBefore) notifySelectionChanged();
        return;
    }
    emit countsChanged();
    setSource(std::move(kept));
    if (m_selected.size() != selectedBefore) emit selectionChanged();
    rebuildView();
}

void CloudItemsModel::setSource(QVector<Item> source) {
    m_source = std::move(source);
    m_titleRank.clear();
}

const QVector<int>& CloudItemsModel::titleRanks() {
    if (m_titleRank.size() == m_source.size()) return m_titleRank;
    QVector<int> order(m_source.size());
    for (int i = 0; i < order.size(); ++i) order[i] = i;
    const QVector<Item>& source = m_source;
    std::stable_sort(order.begin(), order.end(),
                     [&source](int a, int b) { return QString::localeAwareCompare(source.at(a).row.title, source.at(b).row.title) < 0; });
    m_titleRank.resize(m_source.size());
    for (int pos = 0; pos < order.size(); ++pos) m_titleRank[order.at(pos)] = pos;
    return m_titleRank;
}

void CloudItemsModel::rebuildView() {
    const QString needle = foldForSearch(m_searchText.trimmed());
    QVector<int> next;
    next.reserve(m_source.size());
    for (int i = 0; i < m_source.size(); ++i) {
        const Item& item = m_source.at(i);
        if (!needle.isEmpty() && !item.foldedTitle.contains(needle) && !item.foldedUrl.contains(needle)) continue;
        next.append(i);
    }

    const QVector<Item>& source = m_source;
    switch (m_sortMode) {
    case 0:
        std::stable_sort(next.begin(), next.end(), [&source](int a, int b) { return source.at(a).row.ts > source.at(b).row.ts; });
        break;
    case 1:
        std::stable_sort(next.begin(), next.end(), [&source](int a, int b) { return source.at(a).row.ts < source.at(b).row.ts; });
        break;
    case 2: {
        const QVector<int>& rank = titleRanks();
        std::sort(next.begin(), next.end(), [&rank](int a, int b) { return rank.at(a) < rank.at(b); });
        break;
    }
    case 4:
        std::stable_sort(next.begin(), next.end(),
                         [&source](int a, int b) { return source.at(a).row.fileSize < source.at(b).row.fileSize; });
        break;
    default:
        std::stable_sort(next.begin(), next.end(),
                         [&source](int a, int b) { return source.at(a).row.fileSize > source.at(b).row.fileSize; });
        break;
    }

    beginResetModel();
    m_view = std::move(next);
    endResetModel();
    emit viewChanged();
}

void CloudItemsModel::notifySelectionChanged() {
    if (rowCount() > 0) emit dataChanged(index(0), index(rowCount() - 1), {PickedRole});
    emit selectionChanged();
}

}
