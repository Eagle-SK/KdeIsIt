#pragma once

#include "fsearch_database_exclude_manager.h"
#include "fsearch_database_include_manager.h"
#include "fsearch_database_index_properties.h"
#include "fsearch_database_index_store.h"

#include <stdbool.h>

bool
fsearch_database_file_load(const char *file_path,
                           void (*status_cb)(const char *),
                           FsearchDatabaseIndexStore **store_out,
                           FsearchDatabaseIncludeManager *config_include_manager,
                           FsearchDatabaseExcludeManager *config_exclude_manager,
                           FsearchDatabaseIndexStoreEventFunc event_func,
                           void *event_func_user_data);

bool
fsearch_database_file_load_config(const char *file_path,
                                  FsearchDatabaseIncludeManager **include_manager_out,
                                  FsearchDatabaseExcludeManager **exclude_manager_out,
                                  FsearchDatabaseIndexPropertyFlags *flags_out);

// Načíta z cudzieho súboru indexu podstrom priečinka `source_root` a vloží ho do polí tak,
// akoby bol naskenovaný v `target_path` (koreň dostane meno `target_path`). Index musí mať
// rovnaké vlastnosti položiek (`flags`). Disk v `target_path` sa nečíta. Pri chybe sa
// do polí nepridá nič.
bool
fsearch_database_file_load_subtree(const char *file_path,
                                   const char *source_root,
                                   const char *target_path,
                                   FsearchDatabaseIndexPropertyFlags flags,
                                   DynamicArray *folders_out,
                                   DynamicArray *files_out);

bool
fsearch_database_file_save(FsearchDatabaseIndexStore *store, const char *file_path);
