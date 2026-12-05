// SPDX-License-Identifier: GPL-2.0-or-later
// Model výsledkov nad pohľadom enginu. Riadky sa nekopírujú — číta sa len to,
// čo je práve na obrazovke (cache niekoľko tisíc riadkov), takže aj milión
// výsledkov sa zobrazí bez sekania.
#pragma once

#include "database.h"

#include <QAbstractTableModel>
#include <QCache>
#include <QHash>
#include <QIcon>
#include <QMimeDatabase>
#include <QTimer>
#include <QUrl>

class ResultsModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column { Name, Folder, Size, Modified, ColumnCount };

    ResultsModel(KdeIsIt::Database *db, quint32 viewId, QObject *parent = nullptr);

    quint32 viewId() const { return m_viewId; }

    // Nový počet výsledkov po hľadaní / triedení / zmene na disku.
    void reset(quint32 count);

    std::optional<KdeIsIt::Entry> entry(int row) const;
    QList<QUrl> urls(const QModelIndexList &indexes) const;

    static KdeIsIt::SortBy sortByForColumn(int column);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    void sort(int column, Qt::SortOrder order) override;

    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    Qt::DropActions supportedDragActions() const override;

Q_SIGNALS:
    void sortRequested(KdeIsIt::SortBy sort, Qt::SortOrder order);

private:
    QIcon iconFor(const KdeIsIt::Entry &e) const;

    KdeIsIt::Database *m_db;
    quint32 m_viewId;
    quint32 m_count = 0;
    mutable QCache<int, KdeIsIt::Entry> m_cache;
    mutable QHash<QString, QIcon> m_icons;
    mutable QMimeDatabase m_mimeDb;
    // engine bol zaneprázdnený → riadky sa dočítajú o chvíľu
    mutable QTimer m_retry;
};
