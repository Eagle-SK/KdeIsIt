# KdeIsIt engine — index a hľadanie. Vychádza z jadra FSearch (pozri NOTICE),
# odvtedy ho vyvíjame sami ako súčasť KdeIsIt. Žiadne GTK.

include(CheckCSourceRuns)
find_package(PkgConfig REQUIRED)
pkg_check_modules(ENGINE_DEPS REQUIRED IMPORTED_TARGET
    gio-unix-2.0>=2.72
    pango>=1.0
    libpcre2-8>=10.21
    icu-uc>=4.4
)

check_c_source_runs("
#include <malloc.h>
int main(void) { malloc_trim(0); return 0; }" HAVE_MALLOC_TRIM)

# fanotify bez CAP_SYS_ADMIN (jadro >= 5.13)
check_c_source_runs("
#include <sys/fanotify.h>
#include <fcntl.h>
int main(void) {
    int fd = fanotify_init(FAN_CLOEXEC|FAN_CLASS_NOTIF|FAN_REPORT_DFID_NAME, O_RDONLY);
    return fd < 0 ? 1 : 0;
}" HAVE_FANOTIFY)

check_c_source_runs("
#include <sys/inotify.h>
#include <fcntl.h>
int main(void) { int fd = inotify_init1(IN_NONBLOCK); return fd < 0 ? 1 : 0; }" HAVE_INOTIFY)

set(ENGINE_SOURCES
    fsearch_array.c
    fsearch_database.c
    fsearch_database_entry.c
    fsearch_database_entry_info.c
    fsearch_database_exclude.c
    fsearch_database_exclude_manager.c
    fsearch_database_file.c
    fsearch_database_chunked_array.c
    fsearch_database_include.c
    fsearch_database_include_manager.c
    fsearch_database_index.c
    fsearch_database_index_store.c
    fsearch_database_info.c
    fsearch_database_rescan_manager.c
    fsearch_database_scan.c
    fsearch_database_search_info.c
    fsearch_database_search_view.c
    fsearch_database_sort.c
    fsearch_database_work.c
    fsearch_file_utils.c
    fsearch_filter.c
    fsearch_filter_manager.c
    fsearch_folder_monitor_event.c
    fsearch_main_context_utils.c
    fsearch_query.c
    fsearch_query_lexer.c
    fsearch_query_match_data.c
    fsearch_query_matchers.c
    fsearch_query_node.c
    fsearch_query_parser.c
    fsearch_query_tree.c
    fsearch_selection.c
    fsearch_size_utils.c
    fsearch_string_utils.c
    fsearch_time_utils.c
    fsearch_utf.c
)
if(HAVE_INOTIFY)
    list(APPEND ENGINE_SOURCES fsearch_folder_monitor_inotify.c)
endif()
if(HAVE_FANOTIFY)
    list(APPEND ENGINE_SOURCES fsearch_folder_monitor_fanotify.c)
endif()

configure_file(config.h.in ${CMAKE_CURRENT_BINARY_DIR}/config.h)

add_library(kdeisit_engine STATIC ${ENGINE_SOURCES})
set_target_properties(kdeisit_engine PROPERTIES
    C_STANDARD 11
    C_EXTENSIONS ON
    POSITION_INDEPENDENT_CODE ON
)
target_compile_definitions(kdeisit_engine
    PRIVATE HAVE_CONFIG_H _GNU_SOURCE
    PUBLIC _FILE_OFFSET_BITS=64)
target_include_directories(kdeisit_engine
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR}
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kdeisit_engine PUBLIC PkgConfig::ENGINE_DEPS m)

message(STATUS "KdeIsIt engine: fanotify=${HAVE_FANOTIFY} inotify=${HAVE_INOTIFY} malloc_trim=${HAVE_MALLOC_TRIM}")
