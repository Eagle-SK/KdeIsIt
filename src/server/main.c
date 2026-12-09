/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * kdeisit-server — index pre KdeIsIt na serveri. Prejde priečinky lokálne (rýchlo), sleduje
 * zmeny naživo a index priebežne ukladá do súboru. KdeIsIt na počítači si súbor stiahne
 * (rsync cez SSH) a zobrazí jeho obsah pod miestnymi cestami pripojených diskov (sshfs).
 * Bez Qt a KDE — len engine (GLib), aby bežal aj na serveri bez grafiky.
 *
 *   kdeisit-server --db /var/lib/kdeisit/eagle/index.db [--save-interval 120]
 *                  [--exclude VZOR]… [--exclude-path VZOR]… PRIEČINOK…
 *   kdeisit-server --db … --config /etc/kdeisit/server.conf
 *
 * S --config sa priečinky a vylúčenia čítajú zo skupiny pomenovanej podľa používateľa, pod
 * ktorým služba beží (kdeisit-server@eagle → [eagle]); voľby na príkazovom riadku sa pridajú.
 */
#include "engine_api.h"

#include <glib-unix.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

typedef struct {
    KisDb *db;
    GMainLoop *loop;
    gboolean ready;
} Server;

static void
on_load_finished(void *user, uint32_t files, uint32_t folders) {
    /* sken pri štarte (aj pri chýbajúcom indexe) spustí engine sám (scan_after_load) —
     * kis_db_scan() by ho tu zrušil */
    g_message("index loaded: %u files, %u folders", files, folders);
}

static void
on_scan_finished(void *user, uint32_t files, uint32_t folders) {
    Server *s = user;
    s->ready = TRUE; /* až potom sa oplatí ukladať (pred prvým skenom by sa uložil prázdny index) */
    g_message("scan finished: %u files, %u folders", files, folders);
    kis_db_save(s->db);
}

static gboolean
on_save_timer(gpointer user) {
    Server *s = user;
    if (s->ready) {
        kis_db_save(s->db); /* engine ukladá len zmenený index */
    }
    return G_SOURCE_CONTINUE;
}

/* doplní voľby zo skupiny [používateľ] konfiguračného súboru */
static gboolean
read_config(const char *file, GStrv *folders, GStrv *excludes, GStrv *exclude_paths, int *save_interval) {
    g_autoptr(GKeyFile) kf = g_key_file_new();
    g_autoptr(GError) error = NULL;
    if (!g_key_file_load_from_file(kf, file, G_KEY_FILE_NONE, &error)) {
        fprintf(stderr, "%s: %s\n", file, error->message);
        return FALSE;
    }
    const char *group = g_get_user_name();
    if (!g_key_file_has_group(kf, group)) {
        fprintf(stderr, "%s: no [%s] section — add the folders for user %s\n", file, group, group);
        return FALSE;
    }
    struct {
        const char *key;
        GStrv *list;
    } lists[] = {{"Folders", folders}, {"Exclude", excludes}, {"ExcludePath", exclude_paths}};
    for (size_t i = 0; i < G_N_ELEMENTS(lists); i++) {
        g_auto(GStrv) values = g_key_file_get_string_list(kf, group, lists[i].key, NULL, NULL);
        if (!values) {
            continue;
        }
        g_autoptr(GStrvBuilder) b = g_strv_builder_new();
        if (*lists[i].list) {
            g_strv_builder_addv(b, (const char **)*lists[i].list);
        }
        for (char **v = values; *v; v++) {
            g_strstrip(*v);
            if (**v) {
                g_strv_builder_add(b, *v);
            }
        }
        g_strfreev(*lists[i].list);
        *lists[i].list = g_strv_builder_end(b);
    }
    if (g_key_file_has_key(kf, group, "SaveInterval", NULL)) {
        *save_interval = g_key_file_get_integer(kf, group, "SaveInterval", NULL);
    }
    return TRUE;
}

static gboolean
on_quit_signal(gpointer user) {
    g_main_loop_quit(((Server *)user)->loop);
    return G_SOURCE_REMOVE;
}

int
main(int argc, char *argv[]) {
    g_autofree char *db_file = NULL;
    int save_interval = 120;
    g_auto(GStrv) excludes = NULL;
    g_auto(GStrv) exclude_paths = NULL;
    g_auto(GStrv) folders = NULL;
    g_autofree char *config_file = NULL;

    const GOptionEntry entries[] = {
        {"db", 0, 0, G_OPTION_ARG_FILENAME, &db_file, "Index file (readable by the users who download it)", "FILE"},
        {"config", 'c', 0, G_OPTION_ARG_FILENAME, &config_file, "Read folders and excludes from the [user] section of FILE", "FILE"},
        {"save-interval", 0, 0, G_OPTION_ARG_INT, &save_interval, "Save changes at most this often (seconds, default 120)", "S"},
        {"exclude", 'x', 0, G_OPTION_ARG_STRING_ARRAY, &excludes, "Skip names matching the pattern (repeatable)", "PATTERN"},
        {"exclude-path", 0, 0, G_OPTION_ARG_STRING_ARRAY, &exclude_paths, "Skip full paths matching the pattern (repeatable)", "PATTERN"},
        {G_OPTION_REMAINING, 0, 0, G_OPTION_ARG_FILENAME_ARRAY, &folders, NULL, "FOLDER…"},
        {NULL},
    };
    g_autoptr(GOptionContext) ctx = g_option_context_new("FOLDER… — index folders for KdeIsIt");
    g_option_context_add_main_entries(ctx, entries, NULL);
    g_autoptr(GError) error = NULL;
    if (!g_option_context_parse(ctx, &argc, &argv, &error)) {
        fprintf(stderr, "%s\n", error->message);
        return 2;
    }
    if (config_file && !read_config(config_file, &folders, &excludes, &exclude_paths, &save_interval)) {
        return 2;
    }
    if (!db_file || !folders || !folders[0]) {
        fprintf(stderr, "Usage: kdeisit-server --db FILE [--config FILE] FOLDER…\n");
        return 2;
    }

    g_autofree char *db_dir = g_path_get_dirname(db_file);
    g_mkdir_with_parents(db_dir, 0700);

    Server s = {0};
    s.loop = g_main_loop_new(NULL, FALSE);

    const KisCallbacks cb = {
        .load_finished = on_load_finished,
        .scan_finished = on_scan_finished,
    };
    KisOptions o = {0};
    o.database_file = db_file;
    o.includes = (const char *const *)folders;
    o.num_includes = (int)g_strv_length(folders);
    o.exclude_patterns = (const char *const *)excludes;
    o.num_exclude_patterns = excludes ? (int)g_strv_length(excludes) : 0;
    o.exclude_paths = (const char *const *)exclude_paths;
    o.num_exclude_paths = exclude_paths ? (int)g_strv_length(exclude_paths) : 0;
    o.one_file_system = 1;
    o.monitor = 1;
    o.scan_after_load = 1;

    s.db = kis_db_new(&o, &cb, &s);
    g_timeout_add_seconds(MAX(save_interval, 10), on_save_timer, &s);
    g_unix_signal_add(SIGTERM, on_quit_signal, &s);
    g_unix_signal_add(SIGINT, on_quit_signal, &s);

    g_message("indexing %d folder(s) into %s", o.num_includes, db_file);
    kis_db_load(s.db);
    g_main_loop_run(s.loop);

    if (!s.ready) {
        /* nedokončený sken sa neukladá; uvoľňovanie miliónov položiek (aj z odkladacieho
         * priestoru) by pri vyťaženom disku trvalo dlhšie, ako systemd čaká */
        g_message("scan not finished, nothing to save — exiting");
        _exit(0);
    }
    g_message("saving and exiting");
    kis_db_free(s.db); /* uloží zmenený index */
    g_main_loop_unref(s.loop);
    return 0;
}
