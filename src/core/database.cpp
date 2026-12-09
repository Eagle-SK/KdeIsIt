// SPDX-License-Identifier: GPL-2.0-or-later
#include "database.h"
#include "engine_api.h"

#include <vector>

// Signály enginu prichádzajú na predvolený GMainContext. Qt na Linuxe
// beží v hlavnom vlákne nad tým istým kontextom (glib event dispatcher), takže
// sa obslúžia priamo v Qt slučke bez ďalšieho vlákna.

namespace KdeIsIt {

namespace {

Database *d(void *user) { return static_cast<Database *>(user); }

const KisCallbacks callbacks = {
    [](void *u, uint32_t f, uint32_t dirs) { Q_EMIT d(u)->loadFinished(f, dirs); },
    [](void *u) { Q_EMIT d(u)->scanStarted(); },
    [](void *u, uint32_t f, uint32_t dirs) { Q_EMIT d(u)->scanFinished(f, dirs); },
    [](void *u, uint32_t f, uint32_t dirs) { Q_EMIT d(u)->changed(f, dirs); },
    [](void *u, const char *text) { Q_EMIT d(u)->progress(QString::fromUtf8(text)); },
    [](void *u, uint32_t view, uint32_t f, uint32_t dirs, int complete) {
        Q_EMIT d(u)->searchFinished(view, f, dirs, complete != 0);
    },
    [](void *u, uint32_t view, uint32_t f, uint32_t dirs) { Q_EMIT d(u)->sortFinished(view, f, dirs); },
    [](void *u, uint32_t view, uint32_t f, uint32_t dirs) { Q_EMIT d(u)->viewChanged(view, f, dirs); },
};

KisSort toKis(SortBy s)
{
    switch (s) {
    case SortBy::Path:
        return KIS_SORT_PATH;
    case SortBy::Size:
        return KIS_SORT_SIZE;
    case SortBy::Modified:
        return KIS_SORT_MODIFIED;
    case SortBy::Name:
        break;
    }
    return KIS_SORT_NAME;
}

} // namespace

Database::Database(const DatabaseOptions &options, QObject *parent)
    : QObject(parent)
    , m_options(options)
{
    // UTF-8 kópie musia žiť počas kis_db_new()
    std::vector<QByteArray> inc, exc;
    std::vector<const char *> incPtr, excPtr;
    for (const QString &s : options.includes)
        inc.push_back(s.toUtf8());
    for (const QString &s : options.excludePatterns)
        exc.push_back(s.toUtf8());
    for (const QByteArray &b : inc)
        incPtr.push_back(b.constData());
    for (const QByteArray &b : exc)
        excPtr.push_back(b.constData());
    const QByteArray file = options.databaseFile.toUtf8();
    std::vector<QByteArray> impStrings;
    std::vector<KisImport> imports;
    impStrings.reserve(options.imports.size() * 3); // adresy reťazcov sa nesmú posunúť
    for (const ImportedSource &src : options.imports) {
        impStrings.push_back(src.path.toUtf8());
        impStrings.push_back(src.sourceFile.toUtf8());
        impStrings.push_back(src.sourceRoot.toUtf8());
        const size_t n = impStrings.size();
        imports.push_back({impStrings[n - 3].constData(), impStrings[n - 2].constData(), impStrings[n - 1].constData()});
    }

    KisOptions o{};
    o.database_file = file.constData();
    o.includes = incPtr.data();
    o.num_includes = int(incPtr.size());
    o.exclude_patterns = excPtr.data();
    o.num_exclude_patterns = int(excPtr.size());
    o.exclude_hidden = options.excludeHidden;
    o.one_file_system = options.oneFileSystem;
    o.monitor = options.monitor;
    o.scan_after_load = options.scanAfterLoad;
    o.imports = imports.data();
    o.num_imports = int(imports.size());
    m_db = kis_db_new(&o, &callbacks, this);
}

Database::~Database()
{
    kis_db_free(m_db); // uloží index a ukončí vlákno jadra
}

void Database::load() { kis_db_load(m_db); }
void Database::scan() { kis_db_scan(m_db); }
void Database::save() { kis_db_save(m_db); }
void Database::rescanPath(const QString &path) { kis_db_rescan_index(m_db, path.toUtf8().constData()); }

void Database::search(quint32 viewId, const QString &query, SearchFlags flags, SortBy sort, Qt::SortOrder order)
{
    uint32_t f = 0;
    if (flags & SearchFlag::MatchCase)
        f |= KIS_SEARCH_MATCH_CASE;
    if (flags & SearchFlag::Regex)
        f |= KIS_SEARCH_REGEX;
    if (flags & SearchFlag::SearchInPath)
        f |= KIS_SEARCH_IN_PATH;
    if (flags & SearchFlag::FilesOnly)
        f |= KIS_SEARCH_FILES_ONLY;
    if (flags & SearchFlag::FoldersOnly)
        f |= KIS_SEARCH_FOLDERS_ONLY;
    kis_db_search(m_db, viewId, query.toUtf8().constData(), f, toKis(sort), order == Qt::DescendingOrder);
}

void Database::sort(quint32 viewId, SortBy sort, Qt::SortOrder order)
{
    kis_db_sort(m_db, viewId, toKis(sort), order == Qt::DescendingOrder);
}

std::optional<Entry> Database::entryAt(quint32 viewId, quint32 index) const
{
    KisEntry raw;
    if (!kis_db_entry_at(m_db, viewId, index, &raw))
        return std::nullopt;
    Entry e;
    e.name = QString::fromUtf8(raw.name);
    e.path = QString::fromUtf8(raw.path);
    e.size = raw.size;
    e.modified = QDateTime::fromSecsSinceEpoch(raw.mtime);
    e.isFolder = raw.is_folder != 0;
    kis_entry_clear(&raw);
    return e;
}

quint32 Database::resultCount(quint32 viewId) const
{
    return kis_db_result_count(m_db, viewId);
}

} // namespace KdeIsIt
