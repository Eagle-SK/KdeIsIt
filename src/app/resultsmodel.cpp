// SPDX-License-Identifier: GPL-2.0-or-later
#include "resultsmodel.h"

#include <KFormat>
#include <KLocalizedString>

#include <QLocale>
#include <QMimeData>

using namespace KdeIsIt;

ResultsModel::ResultsModel(Database *db, quint32 viewId, QObject *parent)
    : QAbstractTableModel(parent)
    , m_db(db)
    , m_viewId(viewId)
    , m_cache(4000)
{
    m_retry.setSingleShot(true);
    m_retry.setInterval(40);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        if (m_count > 0)
            Q_EMIT dataChanged(index(0, 0), index(int(m_count) - 1, ColumnCount - 1));
    });
}

void ResultsModel::reset(quint32 count)
{
    beginResetModel();
    m_cache.clear();
    m_count = count;
    endResetModel();
}

std::optional<Entry> ResultsModel::entry(int row) const
{
    if (row < 0 || quint32(row) >= m_count)
        return std::nullopt;
    if (Entry *cached = m_cache.object(row))
        return *cached;
    auto e = m_db->entryAt(m_viewId, quint32(row));
    if (!e) {
        if (!m_retry.isActive())
            m_retry.start();
        return std::nullopt;
    }
    m_cache.insert(row, new Entry(*e));
    return e;
}

QList<QUrl> ResultsModel::urls(const QModelIndexList &indexes) const
{
    QList<QUrl> out;
    QList<int> seen;
    for (const QModelIndex &idx : indexes) {
        if (seen.contains(idx.row()))
            continue;
        seen << idx.row();
        if (auto e = entry(idx.row()))
            out << QUrl::fromLocalFile(e->fullPath());
    }
    return out;
}

SortBy ResultsModel::sortByForColumn(int column)
{
    switch (column) {
    case Folder:
        return SortBy::Path;
    case Size:
        return SortBy::Size;
    case Modified:
        return SortBy::Modified;
    default:
        return SortBy::Name;
    }
}

int ResultsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_count);
}

int ResultsModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QIcon ResultsModel::iconFor(const Entry &e) const
{
    QString iconName;
    if (e.isFolder) {
        iconName = QStringLiteral("folder");
    } else {
        // len podľa prípony — bez prístupu na disk
        iconName = m_mimeDb.mimeTypeForFile(e.name, QMimeDatabase::MatchExtension).iconName();
    }
    auto it = m_icons.constFind(iconName);
    if (it != m_icons.constEnd())
        return *it;
    QIcon icon = QIcon::fromTheme(iconName, QIcon::fromTheme(QStringLiteral("unknown")));
    m_icons.insert(iconName, icon);
    return icon;
}

QVariant ResultsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};
    if (role != Qt::DisplayRole && role != Qt::DecorationRole && role != Qt::ToolTipRole && role != Qt::TextAlignmentRole)
        return {};
    if (role == Qt::TextAlignmentRole)
        return index.column() == Size ? QVariant(Qt::AlignRight | Qt::AlignVCenter) : QVariant();

    const auto e = entry(index.row());
    if (!e)
        return {};

    switch (role) {
    case Qt::DisplayRole:
        switch (index.column()) {
        case Name:
            return e->name;
        case Folder:
            return e->path;
        case Size:
            return KFormat().formatByteSize(double(e->size));
        case Modified:
            return QLocale().toString(e->modified, QLocale::ShortFormat);
        }
        break;
    case Qt::DecorationRole:
        if (index.column() == Name)
            return iconFor(*e);
        break;
    case Qt::ToolTipRole:
        return e->fullPath();
    }
    return {};
}

QVariant ResultsModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case Name:
        return i18ndc("kio6", "@title:column", "Name"); // preklad z KDE (KIO)
    case Folder:
        return i18nc("@title:column", "Folder");
    case Size:
        return i18ndc("kio6", "@title:column", "Size"); // preklad z KDE (KIO)
    case Modified:
        return i18nc("@title:column", "Modified");
    }
    return {};
}

Qt::ItemFlags ResultsModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;
}

void ResultsModel::sort(int column, Qt::SortOrder order)
{
    // triedi engine (má predpripravené poradia), výsledok príde cez sortFinished
    Q_EMIT sortRequested(sortByForColumn(column), order);
}

QStringList ResultsModel::mimeTypes() const
{
    return {QStringLiteral("text/uri-list")};
}

QMimeData *ResultsModel::mimeData(const QModelIndexList &indexes) const
{
    auto *mime = new QMimeData;
    mime->setUrls(urls(indexes));
    return mime;
}

Qt::DropActions ResultsModel::supportedDragActions() const
{
    return Qt::CopyAction | Qt::MoveAction | Qt::LinkAction;
}
