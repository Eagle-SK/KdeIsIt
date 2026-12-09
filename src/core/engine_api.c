/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "engine_api.h"

#include <gio/gio.h>
#include <glib.h>
#include <string.h>

#include "fsearch_database.h"
#include "fsearch_database_entry_info.h"
#include "fsearch_database_exclude.h"
#include "fsearch_database_exclude_manager.h"
#include "fsearch_database_file.h"
#include "fsearch_database_include.h"
#include "fsearch_database_include_manager.h"
#include "fsearch_database_info.h"
#include "fsearch_database_search_info.h"
#include "fsearch_database_work.h"
#include "fsearch_filter_manager.h"
#include "fsearch_query.h"

struct KisDb {
    FsearchDatabase *db;
    FsearchDatabaseIncludeManager *includes;
    FsearchDatabaseExcludeManager *excludes;
    FsearchFilterManager *filters;
    KisCallbacks cb;
    void *user;
    gboolean loaded;
};

static void
info_counts(FsearchDatabaseInfo *info, uint32_t *files, uint32_t *folders) {
    *files = info ? fsearch_database_info_get_num_files(info) : 0;
    *folders = info ? fsearch_database_info_get_num_folders(info) : 0;
}

static void
on_load_finished(FsearchDatabase *db, FsearchDatabaseInfo *info, KisDb *self) {
    self->loaded = TRUE;
    uint32_t f, d;
    info_counts(info, &f, &d);
    if (self->cb.load_finished)
        self->cb.load_finished(self->user, f, d);
}

static void
on_scan_started(FsearchDatabase *db, KisDb *self) {
    if (self->cb.scan_started)
        self->cb.scan_started(self->user);
}

static void
on_scan_finished(FsearchDatabase *db, FsearchDatabaseInfo *info, KisDb *self) {
    uint32_t f, d;
    info_counts(info, &f, &d);
    if (self->cb.scan_finished)
        self->cb.scan_finished(self->user, f, d);
}

static void
on_changed(FsearchDatabase *db, FsearchDatabaseInfo *info, KisDb *self) {
    uint32_t f, d;
    info_counts(info, &f, &d);
    if (self->cb.changed)
        self->cb.changed(self->user, f, d);
}

static void
on_progress(FsearchDatabase *db, const char *text, KisDb *self) {
    if (self->cb.progress)
        self->cb.progress(self->user, text);
}

static void
on_search_finished(FsearchDatabase *db, guint id, FsearchDatabaseSearchInfo *info, KisDb *self) {
    if (!self->cb.search_finished)
        return;
    self->cb.search_finished(self->user,
                             id,
                             info ? fsearch_database_search_info_get_num_files(info) : 0,
                             info ? fsearch_database_search_info_get_num_folders(info) : 0,
                             info ? fsearch_database_search_info_get_is_complete(info) : 0);
}

static void
on_sort_finished(FsearchDatabase *db, guint id, FsearchDatabaseSearchInfo *info, KisDb *self) {
    if (self->cb.sort_finished)
        self->cb.sort_finished(self->user,
                               id,
                               info ? fsearch_database_search_info_get_num_files(info) : 0,
                               info ? fsearch_database_search_info_get_num_folders(info) : 0);
}

static void
on_view_changed(FsearchDatabase *db, guint id, FsearchDatabaseSearchInfo *info, KisDb *self) {
    if (self->cb.view_changed)
        self->cb.view_changed(self->user,
                              id,
                              info ? fsearch_database_search_info_get_num_files(info) : 0,
                              info ? fsearch_database_search_info_get_num_folders(info) : 0);
}

static FsearchDatabaseIndexProperty
sort_property(KisSort sort) {
    switch (sort) {
    case KIS_SORT_PATH:
        return DATABASE_INDEX_PROPERTY_PATH;
    case KIS_SORT_SIZE:
        return DATABASE_INDEX_PROPERTY_SIZE;
    case KIS_SORT_MODIFIED:
        return DATABASE_INDEX_PROPERTY_MODIFICATION_TIME;
    case KIS_SORT_NAME:
    default:
        return DATABASE_INDEX_PROPERTY_NAME;
    }
}

KisDb *
kis_db_new(const KisOptions *o, const KisCallbacks *callbacks, void *user) {
    g_return_val_if_fail(o && o->database_file, NULL);

    KisDb *self = g_new0(KisDb, 1);
    if (callbacks)
        self->cb = *callbacks;
    self->user = user;

    /* Bez zadaných priečinkov sa nastavenie preberie z uloženého indexu —
     * jadro index s iným nastavením nenačíta (a pri ukončení by ho prepísalo prázdnym). */
    if (o->num_includes == 0 && o->num_imports == 0) {
        FsearchDatabaseIndexPropertyFlags flags = 0;
        if (!fsearch_database_file_load_config(o->database_file, &self->includes, &self->excludes, &flags)) {
            self->includes = NULL;
            self->excludes = NULL;
        }
    }

    if (!self->includes) {
        self->includes = fsearch_database_include_manager_new();
        for (int i = 0; i < o->num_includes; i++) {
            g_autoptr(FsearchDatabaseInclude) include = fsearch_database_include_new(o->includes[i],
                                                                                     TRUE, /* active */
                                                                                     o->one_file_system,
                                                                                     o->monitor,
                                                                                     o->scan_after_load,
                                                                                     0);    /* rescan_after */
            fsearch_database_include_manager_add(self->includes, include);
        }
        for (int i = 0; i < o->num_imports; i++) {
            const KisImport *imp = &o->imports[i];
            g_autoptr(FsearchDatabaseInclude) include =
                fsearch_database_include_new_imported(imp->path, imp->source_file, imp->source_root, TRUE, 0);
            fsearch_database_include_manager_add(self->includes, include);
        }

        self->excludes = fsearch_database_exclude_manager_new_with_defaults();
        fsearch_database_exclude_manager_set_exclude_hidden(self->excludes, o->exclude_hidden);
        for (int i = 0; i < o->num_exclude_patterns; i++) {
            g_autoptr(FsearchDatabaseExclude) exclude = fsearch_database_exclude_new(o->exclude_patterns[i],
                                                                                     TRUE,
                                                                                     FSEARCH_DATABASE_EXCLUDE_TYPE_WILDCARD,
                                                                                     FSEARCH_DATABASE_EXCLUDE_MATCH_SCOPE_BASENAME,
                                                                                     FSEARCH_DATABASE_EXCLUDE_TARGET_BOTH);
            fsearch_database_exclude_manager_add(self->excludes, exclude);
        }
        for (int i = 0; i < o->num_exclude_paths; i++) {
            g_autoptr(FsearchDatabaseExclude) exclude = fsearch_database_exclude_new(o->exclude_paths[i],
                                                                                     TRUE,
                                                                                     FSEARCH_DATABASE_EXCLUDE_TYPE_WILDCARD,
                                                                                     FSEARCH_DATABASE_EXCLUDE_MATCH_SCOPE_FULL_PATH,
                                                                                     FSEARCH_DATABASE_EXCLUDE_TARGET_BOTH);
            fsearch_database_exclude_manager_add(self->excludes, exclude);
        }
    }

    self->filters = fsearch_filter_manager_new_with_defaults();

    /* fsearch_database_new() preberá vlastníctvo GFile */
    self->db = fsearch_database_new(g_file_new_for_path(o->database_file), self->includes, self->excludes);

    g_signal_connect(self->db, "load-finished", G_CALLBACK(on_load_finished), self);
    g_signal_connect(self->db, "scan-started", G_CALLBACK(on_scan_started), self);
    g_signal_connect(self->db, "scan-finished", G_CALLBACK(on_scan_finished), self);
    g_signal_connect(self->db, "database-changed", G_CALLBACK(on_changed), self);
    g_signal_connect(self->db, "database-progress", G_CALLBACK(on_progress), self);
    g_signal_connect(self->db, "search-finished", G_CALLBACK(on_search_finished), self);
    g_signal_connect(self->db, "sort-finished", G_CALLBACK(on_sort_finished), self);
    /* engine hlási zmenu výsledkov pohľadu signálom selection-changed */
    g_signal_connect(self->db, "selection-changed", G_CALLBACK(on_view_changed), self);
    return self;
}

void
kis_db_free(KisDb *self) {
    if (!self)
        return;
    g_signal_handlers_disconnect_by_data(self->db, self);
    /* dispose v jadre zaradí QUIT → uloženie do súboru a ukončenie vlákna */
    g_clear_object(&self->db);
    g_clear_object(&self->includes);
    g_clear_object(&self->excludes);
    g_clear_pointer(&self->filters, fsearch_filter_manager_unref);
    g_free(self);
}

void
kis_db_load(KisDb *self) {
    g_autoptr(FsearchDatabaseWork) work = fsearch_database_work_new_load();
    fsearch_database_queue_work(self->db, work);
}

/* SCAN s rovnakým nastavením ako aktuálny index nerobí nič — vtedy RESCAN. */
void
kis_db_scan(KisDb *self) {
    fsearch_database_cancel_scan(self->db);

    gboolean same_config = FALSE;
    if (self->loaded) {
        FsearchDatabaseInfo *raw = NULL;
        if (fsearch_database_try_get_database_info(self->db, &raw) == FSEARCH_RESULT_SUCCESS && raw) {
            g_autoptr(FsearchDatabaseInfo) info = raw;
            g_autoptr(FsearchDatabaseIncludeManager) inc = fsearch_database_info_get_include_manager(info);
            g_autoptr(FsearchDatabaseExcludeManager) exc = fsearch_database_info_get_exclude_manager(info);
            same_config = fsearch_database_include_manager_equal(inc, self->includes)
                       && fsearch_database_exclude_manager_equal(exc, self->excludes);
        }
    }

    g_autoptr(FsearchDatabaseWork) work =
        same_config ? fsearch_database_work_new_rescan()
                    : fsearch_database_work_new_scan(self->includes, self->excludes, DATABASE_INDEX_PROPERTY_FLAG_DEFAULT);
    fsearch_database_queue_work(self->db, work);
}

void
kis_db_rescan_index(KisDb *self, const char *path) {
    g_return_if_fail(path);
    g_autoptr(FsearchDatabaseWork) work = fsearch_database_work_new_rescan_index(path);
    fsearch_database_queue_work(self->db, work);
}

void
kis_db_save(KisDb *self) {
    g_autoptr(FsearchDatabaseWork) work = fsearch_database_work_new_save();
    fsearch_database_queue_work(self->db, work);
}

void
kis_db_search(KisDb *self, uint32_t view_id, const char *query, uint32_t flags, KisSort sort, int descending) {
    FsearchQueryFlags qf = 0;
    qf |= (flags & KIS_SEARCH_MATCH_CASE) ? QUERY_FLAG_MATCH_CASE : QUERY_FLAG_AUTO_MATCH_CASE;
    qf |= (flags & KIS_SEARCH_IN_PATH) ? QUERY_FLAG_SEARCH_IN_PATH : QUERY_FLAG_AUTO_SEARCH_IN_PATH;
    if (flags & KIS_SEARCH_REGEX)
        qf |= QUERY_FLAG_REGEX;
    if (flags & KIS_SEARCH_FILES_ONLY)
        qf |= QUERY_FLAG_FILES_ONLY;
    if (flags & KIS_SEARCH_FOLDERS_ONLY)
        qf |= QUERY_FLAG_FOLDERS_ONLY;

    g_autoptr(FsearchQuery) q = fsearch_query_new(query ? query : "", NULL, self->filters, qf, "kdeisit");
    g_autoptr(FsearchDatabaseWork) work =
        fsearch_database_work_new_search(view_id,
                                         q,
                                         sort_property(sort),
                                         descending ? FSEARCH_SORT_DIRECTION_DESCENDING : FSEARCH_SORT_DIRECTION_ASCENDING);
    fsearch_database_queue_work(self->db, work);
}

void
kis_db_sort(KisDb *self, uint32_t view_id, KisSort sort, int descending) {
    g_autoptr(FsearchDatabaseWork) work = fsearch_database_work_new_sort(
        view_id,
        sort_property(sort),
        descending ? FSEARCH_SORT_DIRECTION_DESCENDING : FSEARCH_SORT_DIRECTION_ASCENDING);
    fsearch_database_queue_work(self->db, work);
}

int
kis_db_entry_at(KisDb *self, uint32_t view_id, uint32_t index, KisEntry *out) {
    g_return_val_if_fail(out, 0);
    memset(out, 0, sizeof(*out));

    FsearchDatabaseEntryInfo *raw = NULL;
    const FsearchDatabaseEntryInfoFlags flags = FSEARCH_DATABASE_ENTRY_INFO_FLAG_NAME | FSEARCH_DATABASE_ENTRY_INFO_FLAG_PATH
                                              | FSEARCH_DATABASE_ENTRY_INFO_FLAG_SIZE
                                              | FSEARCH_DATABASE_ENTRY_INFO_FLAG_MODIFICATION_TIME;
    if (fsearch_database_try_get_item_info(self->db, view_id, index, flags, &raw) != FSEARCH_RESULT_SUCCESS || !raw)
        return 0;
    g_autoptr(FsearchDatabaseEntryInfo) info = raw;

    GString *name = fsearch_database_entry_info_get_name(info);
    GString *path = fsearch_database_entry_info_get_path(info);
    out->name = g_strdup(name ? name->str : "");
    out->path = g_strdup(path ? path->str : "");
    out->size = fsearch_database_entry_info_get_size(info);
    out->mtime = fsearch_database_entry_info_get_mtime(info);
    out->is_folder = fsearch_database_entry_info_get_entry_type(info) == DATABASE_ENTRY_TYPE_FOLDER;
    return 1;
}

void
kis_entry_clear(KisEntry *entry) {
    if (!entry)
        return;
    g_clear_pointer(&entry->name, g_free);
    g_clear_pointer(&entry->path, g_free);
}

uint32_t
kis_db_result_count(KisDb *self, uint32_t view_id) {
    FsearchDatabaseSearchInfo *raw = NULL;
    if (fsearch_database_try_get_search_info(self->db, view_id, &raw) != FSEARCH_RESULT_SUCCESS || !raw)
        return 0;
    g_autoptr(FsearchDatabaseSearchInfo) info = raw;
    return fsearch_database_search_info_get_num_entries(info);
}
