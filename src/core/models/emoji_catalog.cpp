// SPDX-License-Identifier: MIT
#include "models/emoji_catalog.h"
#include "models/emoji_catalog_data.h"
#include "base/text_fold.h"
#include "models/zalo_icon_emoticons.h"

#include <QSet>
#include <QVariantMap>

#include <algorithm>
#include <cctype>
#include <limits>
#include <string_view>

namespace Zalos::Core::Models {

namespace {

using namespace EmojiData;

int findCategoryPos(const QString& id) {
    const int n = static_cast<int>(sizeof(kCategories) / sizeof(kCategories[0]));
    for (int i = 0; i < n; ++i) {
        if (id == QLatin1String(kCategories[i].id)) return i;
    }
    return 1;
}

QString iconForZaloCode(const QString& code) {
    for (const ZaloIconEmoticon& emoticon : kZaloIconEmoticons) {
        if (code == QLatin1StringView(emoticon.code)) return QString(emoticon.icon);
    }
    return QString();
}

QVariantMap makeItem(const EmojiDef& e) {
    const QString glyph = QString::fromUtf8(e.glyph);
    const QString code = QString::fromLatin1(e.code);
    const bool zalo = e.cat == CatZalo && !code.isEmpty();
    return QVariantMap{
        {QStringLiteral("glyph"), glyph},
        {QStringLiteral("code"), code},
        {QStringLiteral("keywords"), QString::fromLatin1(e.keywords)},
        {QStringLiteral("insert"), zalo ? code : glyph},
        {QStringLiteral("icon"), zalo ? iconForZaloCode(code) : QString()},
    };
}

QString displayKey(const EmojiDef& e) {
    if (e.cat == CatZalo && e.code[0] != '\0') {
        const QString icon = iconForZaloCode(QString::fromLatin1(e.code));
        if (!icon.isEmpty()) return QStringLiteral("icon:") + icon;
    }
    return QString::fromUtf8(e.glyph);
}

int findZaloIndexByCode(const QString& code) {
    constexpr int count = static_cast<int>(sizeof(kEmojis) / sizeof(kEmojis[0]));
    for (int i = 0; i < count; ++i) {
        if (kEmojis[i].cat == CatZalo && code == QLatin1String(kEmojis[i].code)) return i;
    }
    return -1;
}

const QVector<QVector<quint16>>& categoryIndexCache() {
    static const QVector<QVector<quint16>> cache = []() {
        constexpr int count = static_cast<int>(sizeof(kEmojis) / sizeof(kEmojis[0]));
        static_assert(count <= std::numeric_limits<quint16>::max());
        constexpr int catCount = static_cast<int>(sizeof(kCategories) / sizeof(kCategories[0]));
        QVector<QVector<quint16>> buckets(qMax(0, catCount - 1));
        QVector<QSet<QString>> seen(buckets.size());
        for (int i = 0; i < count; ++i) {
            const EmojiDef& e = kEmojis[i];
            const int idx = static_cast<int>(e.cat);
            if (idx < 0 || idx >= buckets.size()) continue;
            const QString key = displayKey(e);
            if (seen[idx].contains(key)) continue;
            seen[idx].insert(key);
            buckets[idx].append(static_cast<quint16>(i));
        }
        return buckets;
    }();
    return cache;
}

QVariantList itemsFromIndices(const QVector<quint16>& indices) {
    QVariantList out;
    out.reserve(indices.size());
    for (quint16 idx : indices) out.append(makeItem(kEmojis[idx]));
    return out;
}

QVariantList buildRecentItems(const QStringList& recent) {
    QVariantList out;
    out.reserve(recent.size());
    for (const QString& entry : recent) {
        const int idx = findZaloIndexByCode(entry);
        if (idx >= 0) {
            out.append(makeItem(kEmojis[idx]));
            continue;
        }
        out.append(QVariantMap{
            {QStringLiteral("glyph"), entry},
            {QStringLiteral("code"), QString()},
            {QStringLiteral("keywords"), QString()},
            {QStringLiteral("insert"), entry},
            {QStringLiteral("icon"), QString()},
        });
    }
    return out;
}

bool containsAsciiCaseInsensitive(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) return true;
    if (needle.size() > haystack.size()) return false;
    const auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
                                [](unsigned char a, unsigned char b) {
                                    return std::tolower(a) == std::tolower(b);
                                });
    return it != haystack.end();
}

QVector<quint16> buildSearchIndices(const QString& rawQuery) {
    QVector<quint16> out;
    const QString trimmed = rawQuery.trimmed();
    const QString q = foldForSearch(trimmed);
    if (q.isEmpty()) return out;
    const QByteArray qUtf8 = q.toUtf8();
    const std::string_view qView(qUtf8.constData(), size_t(qUtf8.size()));
    const QByteArray trimmedUtf8 = trimmed.toUtf8();
    const std::string_view trimmedView(trimmedUtf8.constData(), size_t(trimmedUtf8.size()));
    constexpr int count = static_cast<int>(sizeof(kEmojis) / sizeof(kEmojis[0]));
    QSet<QString> seen;
    for (int i = 0; i < count; ++i) {
        if (out.size() >= EmojiCatalog::kMaxSearch) break;
        const EmojiDef& e = kEmojis[i];
        const std::string_view codeView(e.code);
        const std::string_view kwView(e.keywords);
        const std::string_view glyphView(e.glyph);
        if (!containsAsciiCaseInsensitive(codeView, qView)
            && !containsAsciiCaseInsensitive(kwView, qView)
            && glyphView != trimmedView) {
            continue;
        }
        const QString key = displayKey(e);
        if (seen.contains(key)) continue;
        seen.insert(key);
        out.append(static_cast<quint16>(i));
    }
    return out;
}

QVariantList buildSearchItems(const QString& rawQuery) {
    return itemsFromIndices(buildSearchIndices(rawQuery));
}

QVariantMap makeSection(const char* id, const char* nameVi, const char* nameEn, const QVariantList& items) {
    return QVariantMap{
        {QStringLiteral("id"), QString::fromLatin1(id)},
        {QStringLiteral("nameVi"), QString::fromUtf8(nameVi)},
        {QStringLiteral("nameEn"), QString::fromUtf8(nameEn)},
        {QStringLiteral("items"), items},
    };
}

}

EmojiCatalog::EmojiCatalog(QObject* parent) : QObject(parent) {}

EmojiCatalog::EmojiCatalog(RecentStore store, QObject* parent) : QObject(parent), m_store(std::move(store)) {}

int EmojiCatalog::totalCount() {
    return static_cast<int>(sizeof(kEmojis) / sizeof(kEmojis[0]));
}

int EmojiCatalog::categoryCount() {
    return static_cast<int>(sizeof(kCategories) / sizeof(kCategories[0]));
}

QVariantList EmojiCatalog::categories() const {
    QVariantList out;
    out.reserve(categoryCount());
    for (const CategoryDef& c : kCategories) {
        out.append(QVariantMap{
            {QStringLiteral("id"), QString::fromLatin1(c.id)},
            {QStringLiteral("glyph"), QString::fromUtf8(c.glyph)},
            {QStringLiteral("nameVi"), QString::fromUtf8(c.nameVi)},
            {QStringLiteral("nameEn"), QString::fromUtf8(c.nameEn)},
        });
    }
    return out;
}

void EmojiCatalog::ensureRecentLoaded() const {
    if (m_recentLoaded) return;
    m_recentLoaded = true;
    if (m_store.load) m_recent = m_store.load();
    if (m_recent.size() > kMaxRecent) m_recent = m_recent.mid(0, kMaxRecent);
}

void EmojiCatalog::saveRecent() const {
    if (m_store.save) m_store.save(m_recent);
}

QVariantList EmojiCatalog::items() const {
    if (!m_searchQuery.trimmed().isEmpty()) return buildSearchItems(m_searchQuery);

    if (m_currentCategory == QLatin1String("recent")) {
        ensureRecentLoaded();
        return buildRecentItems(m_recent);
    }

    const int pos = findCategoryPos(m_currentCategory);
    if (pos <= 0) return {};
    const auto& cached = categoryIndexCache();
    return pos - 1 < cached.size() ? itemsFromIndices(cached.at(pos - 1)) : QVariantList{};
}

QVariantList EmojiCatalog::sections() const {
    QVariantList out;
    if (!m_searchQuery.trimmed().isEmpty()) {
        const QVariantList matched = buildSearchItems(m_searchQuery);
        if (!matched.isEmpty())
            out.append(makeSection("search", "Kết quả tìm kiếm", "Search results", matched));
        return out;
    }

    ensureRecentLoaded();
    if (!m_recent.isEmpty())
        out.append(makeSection(kCategories[0].id, kCategories[0].nameVi, kCategories[0].nameEn, buildRecentItems(m_recent)));

    const auto& cached = categoryIndexCache();
    const int catCount = categoryCount();
    for (int i = 1; i < catCount; ++i) {
        if (i - 1 >= cached.size()) continue;
        const QVector<quint16>& indices = cached.at(i - 1);
        if (!indices.isEmpty())
            out.append(makeSection(kCategories[i].id, kCategories[i].nameVi, kCategories[i].nameEn, itemsFromIndices(indices)));
    }
    return out;
}

void EmojiCatalog::selectCategory(const QString& categoryId) {
    const QString next = QString::fromLatin1(kCategories[findCategoryPos(categoryId)].id);
    if (m_currentCategory == next && m_searchQuery.isEmpty()) return;
    m_currentCategory = next;
    m_searchQuery.clear();
    ++m_revision;
    emit itemsChanged();
}

void EmojiCatalog::search(const QString& query) {
    if (m_searchQuery == query) return;
    m_searchQuery = query;
    ++m_revision;
    emit itemsChanged();
}

void EmojiCatalog::recordRecent(const QString& entry) {
    const QString g = entry.trimmed();
    if (g.isEmpty()) return;
    ensureRecentLoaded();
    m_recent.removeAll(g);
    m_recent.prepend(g);
    if (m_recent.size() > kMaxRecent) m_recent = m_recent.mid(0, kMaxRecent);
    saveRecent();
    ++m_revision;
    emit itemsChanged();
}

EmojiRowModel::EmojiRowModel(QObject* parent) : QAbstractListModel(parent) {}

void EmojiRowModel::setCatalog(EmojiCatalog* catalog) {
    if (m_catalog == catalog) return;
    if (m_catalog) disconnect(m_catalog, &EmojiCatalog::itemsChanged, this, &EmojiRowModel::rebuild);
    m_catalog = catalog;
    if (m_catalog) connect(m_catalog, &EmojiCatalog::itemsChanged, this, &EmojiRowModel::rebuild);
    emit catalogChanged();
    rebuild();
}

void EmojiRowModel::setColumns(int columns) {
    const int clamped = qMax(1, columns);
    if (m_columns == clamped) return;
    m_columns = clamped;
    emit columnsChanged();
    rebuild();
}

int EmojiRowModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant EmojiRowModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) return {};
    const RowSlice& row = m_rows.at(index.row());
    switch (role) {
    case IsHeaderRole: return row.isHeader;
    case NameViRole: return row.nameVi;
    case NameEnRole: return row.nameEn;
    case CellCountRole: return row.count;
    default: return {};
    }
}

QHash<int, QByteArray> EmojiRowModel::roleNames() const {
    static const QHash<int, QByteArray> roles = {
        {IsHeaderRole, "isHeader"},
        {NameViRole, "nameVi"},
        {NameEnRole, "nameEn"},
        {CellCountRole, "cellCount"},
    };
    return roles;
}

const EmojiRowModel::CellEntry* EmojiRowModel::cellAt(int row, int col) const {
    if (row < 0 || row >= m_rows.size()) return nullptr;
    const RowSlice& slice = m_rows.at(row);
    if (slice.isHeader || col < 0 || col >= slice.count) return nullptr;
    return &m_cells.at(slice.start + col);
}

int EmojiRowModel::cellCountAt(int row) const {
    if (row < 0 || row >= m_rows.size()) return 0;
    const RowSlice& slice = m_rows.at(row);
    return slice.isHeader ? 0 : slice.count;
}

QString EmojiRowModel::glyphAt(int row, int col) const {
    const CellEntry* cell = cellAt(row, col);
    if (!cell) return {};
    if (cell->emojiIndex >= 0) return QString::fromUtf8(kEmojis[cell->emojiIndex].glyph);
    return cell->recentIndex >= 0 && cell->recentIndex < m_recentGlyphs.size()
        ? m_recentGlyphs.at(cell->recentIndex)
        : QString();
}

QString EmojiRowModel::codeAt(int row, int col) const {
    const CellEntry* cell = cellAt(row, col);
    if (!cell || cell->emojiIndex < 0) return {};
    return QString::fromLatin1(kEmojis[cell->emojiIndex].code);
}

QString EmojiRowModel::insertTextAt(int row, int col) const {
    const CellEntry* cell = cellAt(row, col);
    if (!cell) return {};
    if (cell->emojiIndex < 0) {
        return cell->recentIndex >= 0 && cell->recentIndex < m_recentGlyphs.size()
            ? m_recentGlyphs.at(cell->recentIndex)
            : QString();
    }
    const EmojiDef& e = kEmojis[cell->emojiIndex];
    const QString code = QString::fromLatin1(e.code);
    return (e.cat == CatZalo && !code.isEmpty()) ? code : QString::fromUtf8(e.glyph);
}

QString EmojiRowModel::iconAt(int row, int col) const {
    const CellEntry* cell = cellAt(row, col);
    if (!cell || cell->emojiIndex < 0) return {};
    const EmojiDef& e = kEmojis[cell->emojiIndex];
    if (e.cat != CatZalo) return {};
    const QString code = QString::fromLatin1(e.code);
    return code.isEmpty() ? QString() : iconForZaloCode(code);
}

QStringList EmojiRowModel::glyphsAt(int row) const {
    const int n = cellCountAt(row);
    QStringList out;
    out.reserve(n);
    for (int col = 0; col < n; ++col) out.append(glyphAt(row, col));
    return out;
}

QStringList EmojiRowModel::codesAt(int row) const {
    const int n = cellCountAt(row);
    QStringList out;
    out.reserve(n);
    for (int col = 0; col < n; ++col) out.append(codeAt(row, col));
    return out;
}

QStringList EmojiRowModel::iconsAt(int row) const {
    const int n = cellCountAt(row);
    QStringList out;
    out.reserve(n);
    for (int col = 0; col < n; ++col) out.append(iconAt(row, col));
    return out;
}

QStringList EmojiRowModel::insertsAt(int row) const {
    const int n = cellCountAt(row);
    QStringList out;
    out.reserve(n);
    for (int col = 0; col < n; ++col) out.append(insertTextAt(row, col));
    return out;
}

int EmojiRowModel::nextContentRow(int start, int step) const {
    if (step == 0) return -1;
    for (int row = start; row >= 0 && row < m_rows.size(); row += step) {
        const RowSlice& slice = m_rows.at(row);
        if (!slice.isHeader && slice.count > 0) return row;
    }
    return -1;
}

void EmojiRowModel::setKeyCell(int row, int col) {
    if (m_keyRow == row && m_keyCol == col) return;
    m_keyRow = row;
    m_keyCol = col;
    emit keyCellChanged();
}

bool EmojiRowModel::moveKey(int rowStep, int colStep) {
    if (m_keyRow < 0) {
        const int first = nextContentRow(0, 1);
        if (first < 0) return false;
        setKeyCell(first, 0);
        return true;
    }
    if (colStep != 0) {
        const int col = m_keyCol + colStep;
        if (col >= 0 && col < cellCountAt(m_keyRow)) {
            setKeyCell(m_keyRow, col);
            return true;
        }
        const int step = col < 0 ? -1 : 1;
        const int row = nextContentRow(m_keyRow + step, step);
        if (row < 0) return false;
        setKeyCell(row, step < 0 ? cellCountAt(row) - 1 : 0);
        return true;
    }
    const int row = nextContentRow(m_keyRow + rowStep, rowStep);
    if (row < 0) return false;
    setKeyCell(row, qMin(m_keyCol, cellCountAt(row) - 1));
    return true;
}

void EmojiRowModel::rebuild() {
    const qsizetype oldRows = m_rows.size();
    beginResetModel();
    m_rows.clear();
    m_cells.clear();
    m_recentGlyphs.clear();

    if (m_catalog) {
        const int cols = qMax(1, m_columns);
        const auto appendChunked = [this, cols](const char* nameVi, const char* nameEn, int start, int count) {
            if (count <= 0) return;
            m_rows.append(RowSlice{true, QString::fromUtf8(nameVi), QString::fromUtf8(nameEn), 0, 0});
            for (int offset = 0; offset < count; offset += cols) {
                m_rows.append(RowSlice{false, QString(), QString(), start + offset, qMin(cols, count - offset)});
            }
        };
        const auto appendIndices = [this, &appendChunked](const char* nameVi, const char* nameEn, const QVector<quint16>& indices) {
            if (indices.isEmpty()) return;
            const int start = static_cast<int>(m_cells.size());
            m_cells.reserve(m_cells.size() + indices.size());
            for (quint16 idx : indices) m_cells.append(CellEntry{static_cast<int>(idx), -1});
            appendChunked(nameVi, nameEn, start, static_cast<int>(indices.size()));
        };

        if (!m_catalog->m_searchQuery.trimmed().isEmpty()) {
            appendIndices("Kết quả tìm kiếm", "Search results", buildSearchIndices(m_catalog->m_searchQuery));
        } else {
            m_catalog->ensureRecentLoaded();
            if (!m_catalog->m_recent.isEmpty()) {
                const int start = static_cast<int>(m_cells.size());
                m_cells.reserve(m_cells.size() + m_catalog->m_recent.size());
                for (const QString& entry : m_catalog->m_recent) {
                    const int idx = findZaloIndexByCode(entry);
                    if (idx >= 0) {
                        m_cells.append(CellEntry{idx, -1});
                    } else {
                        m_cells.append(CellEntry{-1, static_cast<int>(m_recentGlyphs.size())});
                        m_recentGlyphs.append(entry);
                    }
                }
                appendChunked(kCategories[0].nameVi, kCategories[0].nameEn, start, static_cast<int>(m_catalog->m_recent.size()));
            }

            const auto& cached = categoryIndexCache();
            const int catCount = EmojiCatalog::categoryCount();
            for (int i = 1; i < catCount; ++i) {
                if (i - 1 >= cached.size()) continue;
                appendIndices(kCategories[i].nameVi, kCategories[i].nameEn, cached.at(i - 1));
            }
        }
    }

    endResetModel();
    if (m_rows.size() != oldRows) setKeyCell(-1, 0);
    emit countChanged();
}

}
