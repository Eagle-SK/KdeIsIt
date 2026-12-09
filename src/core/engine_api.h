/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Hranica medzi enginom (C, GLib) a Qt časťou KdeIsIt. Hlavičky enginu obsahujú
 * C syntax, ktorú C++ nepreloží (designated initializers v static inline
 * funkciách), a ťahajú GLib/Pango/ICU — C++ preto vidí len toto malé API.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct KisDb KisDb;

typedef struct {
    void (*load_finished)(void *user, uint32_t files, uint32_t folders);
    void (*scan_started)(void *user);
    void (*scan_finished)(void *user, uint32_t files, uint32_t folders);
    void (*changed)(void *user, uint32_t files, uint32_t folders);
    void (*progress)(void *user, const char *text);
    void (*search_finished)(void *user, uint32_t view_id, uint32_t files, uint32_t folders, int complete);
    void (*sort_finished)(void *user, uint32_t view_id, uint32_t files, uint32_t folders);
    /* výsledky pohľadu sa zmenili zo sledovania naživo (pribudli/ubudli položky) */
    void (*view_changed)(void *user, uint32_t view_id, uint32_t files, uint32_t folders);
} KisCallbacks;

/* Importovaný zdroj: obsah priečinka `source_root` zo súboru indexu `source_file` (index zo
 * servera alebo z pomalého disku) sa zobrazí pod miestnou cestou `path`. Disk v `path` sa
 * nikdy nečíta ani nesleduje. Obnova zo súboru: kis_db_rescan_index(path). */
typedef struct {
    const char *path;
    const char *source_file;
    const char *source_root;
} KisImport;

typedef struct {
    const char *database_file;
    const char *const *includes;
    int num_includes;
    const char *const *exclude_patterns; /* zástupné znaky na meno položky */
    int num_exclude_patterns;
    const char *const *exclude_paths; /* zástupné znaky na celú cestu (napr. /mnt/x/Maps/tiles*) */
    int num_exclude_paths;
    int exclude_hidden;
    int one_file_system;
    int monitor;
    int scan_after_load; /* po načítaní indexu ho na pozadí obnoviť */
    const KisImport *imports;
    int num_imports;
} KisOptions;

enum {
    KIS_SEARCH_MATCH_CASE = 1 << 0,
    KIS_SEARCH_REGEX = 1 << 1,
    KIS_SEARCH_IN_PATH = 1 << 2,
    KIS_SEARCH_FILES_ONLY = 1 << 3,
    KIS_SEARCH_FOLDERS_ONLY = 1 << 4,
};

typedef enum {
    KIS_SORT_NAME = 0,
    KIS_SORT_PATH,
    KIS_SORT_SIZE,
    KIS_SORT_MODIFIED,
} KisSort;

typedef struct {
    char *name;
    char *path;
    int64_t size;
    int64_t mtime;
    int is_folder;
} KisEntry;

/* Callbacky sa volajú v hlavnom vlákne cez predvolený GMainContext. */
KisDb *kis_db_new(const KisOptions *options, const KisCallbacks *callbacks, void *user);
/* Uloží index do súboru a ukončí pracovné vlákno jadra. */
void kis_db_free(KisDb *db);

void kis_db_load(KisDb *db);
void kis_db_scan(KisDb *db);
void kis_db_save(KisDb *db);
/* Obnoví jeden zdroj (priečinok alebo importovaný zdroj) podľa jeho cesty. */
void kis_db_rescan_index(KisDb *db, const char *path);
void kis_db_search(KisDb *db, uint32_t view_id, const char *query, uint32_t flags, KisSort sort, int descending);
void kis_db_sort(KisDb *db, uint32_t view_id, KisSort sort, int descending);

/* Neblokuje. 1 = OK (uvoľniť cez kis_entry_clear), 0 = jadro je zaneprázdnené alebo index mimo rozsahu. */
int kis_db_entry_at(KisDb *db, uint32_t view_id, uint32_t index, KisEntry *out);
void kis_entry_clear(KisEntry *entry);
uint32_t kis_db_result_count(KisDb *db, uint32_t view_id);

#ifdef __cplusplus
}
#endif
