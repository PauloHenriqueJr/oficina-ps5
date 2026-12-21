#ifndef OFICINA_COMMON_H
#define OFICINA_COMMON_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <pthread.h>

#define OFICINA_NAME           "Oficina"
#define OFICINA_VERSION        "1.0.1"
#define OFICINA_PORT           8136
#define OFICINA_TITLE_ID       "OFIC00001"
#define OFICINA_DATA_DIR       "/data/oficina"
#define OFICINA_QUEUE_FILE     "/data/oficina/queue.json"
#define OFICINA_HISTORY_FILE   "/data/oficina/history.json"
#define OFICINA_SETTINGS_FILE  "/data/oficina/settings.json"
#define OFICINA_DEBRID_FILE    "/data/oficina/debrid.json"
#define OFICINA_LOG_FILE       "/data/oficina/oficina.log"
#define OFICINA_PID_FILE       "/data/oficina/oficina.pid"
#define OFICINA_STOP_FILE      "/data/oficina/stop"
#define OFICINA_SAVE_MARKER         "OficinaSaves.id"
#define OFICINA_SAVE_MARKER_LEGACY  "PS5SavesBackup.id"
#define OFICINA_DL_MARKER           "OficinaDownloads.id"
#define OFICINA_ICON_DIR       "/user/data/oficina"
#define OFICINA_ICON_PATH      "/user/data/oficina/icon0.png"

#define MAX_DOWNLOADS          64
#define MAX_HISTORY            128
#define MAX_PKG_QUEUE          32
#define MAX_CONNS              64
#define MAX_URL_LEN            2048
#define MAX_PATH_LEN           512
#define MAX_NAME_LEN           256
#define MAX_ERR_LEN            256
#define MAX_REFERER_LEN        512
#define MAX_DISKS              16
#define WORKER_STACK_SZ        (512 * 1024)

#define STREAM_BUF_SIZE        (1 * 1024 * 1024)
#define WIN_CHUNK_SIZE         (2 * 1024 * 1024)
#define MIN_MULTI_BYTES        (4 * 1024 * 1024)

typedef enum {
    DL_STATE_QUEUED = 0,
    DL_STATE_PROBING,
    DL_STATE_DOWNLOADING,
    DL_STATE_PAUSED,
    DL_STATE_DONE,
    DL_STATE_ERROR,
    DL_STATE_CANCELLED
} DlState;

typedef struct {
    int      id;
    char     url[MAX_URL_LEN];
    char     resolved_url[MAX_URL_LEN];
    char     dir[MAX_PATH_LEN];
    char     name[MAX_NAME_LEN];
    char     referer[MAX_REFERER_LEN];
    char     error[MAX_ERR_LEN];
    char     etag[128];

    int      requested_conns;
    int      active_conns;
    bool     insecure;
    bool     is_usb;
    bool     accept_ranges;
    bool     auto_install;
    bool     delete_after_install;

    DlState  state;
    int64_t  total_size;
    int64_t  downloaded;
    double   speed_bps;
    int64_t  created_at;
    int64_t  updated_at;

    volatile int pause_req;
    volatile int cancel_req;
    volatile int delete_file_req;
    volatile int active_req_id;
    volatile int worker_reqs[MAX_CONNS];
} DownloadItem;

typedef struct {
    char    name[MAX_NAME_LEN];
    char    dir[MAX_PATH_LEN];
    int64_t size;
    int64_t finished_at;
    bool    installed;
} HistoryItem;

typedef enum {
    PKG_IDLE = 0,
    PKG_QUEUED,
    PKG_INSTALLING,
    PKG_DONE,
    PKG_ERROR
} PkgState;

typedef struct {
    int      id;
    char     path[MAX_PATH_LEN + MAX_NAME_LEN];
    char     name[MAX_NAME_LEN];
    char     content_id[64];
    char     status_text[32];
    char     error[MAX_ERR_LEN];
    PkgState state;
    bool     delete_after;
    bool     already_installed;
    volatile int cancel_req;
    int      local_percent;
    int64_t  got;
    int64_t  total;
    int64_t  updated_at;
} PkgJob;

typedef struct {
    char    path[64];
    bool    is_usb;
    int64_t total;
    int64_t free_bytes;
    char    save_id[40];
    char    dl_id[40];
} DiskInfo;

typedef struct {
    char lang[16];                 /* pt-BR, en, es, fr, de, it, ja, zh-CN */
    char default_dir[MAX_PATH_LEN];
    char dl_usb_id[40];            /* OficinaDownloads.id marker binding */
    char dl_subpath[128];          /* e.g. homebrew or downloads */
    int  default_conns_internal;
    int  default_conns_usb;
    bool default_insecure;
    bool auto_resume_on_start;
    bool notify_toast;
    bool quiet_notifications;      /* hides progress % and deferred game alerts */
    bool prioritize_saves_usb;     /* pauses disk flush briefly if save copies on same USB */
} AppSettings;

typedef struct {
    char torbox_key[256];
    char realdebrid_key[256];
    char alldebrid_key[256];
    char premiumize_key[256];
    char active_provider[32];
} DebridConfig;

extern pthread_mutex_t g_mutex;
extern pthread_mutex_t g_appinst_mtx;
extern DownloadItem    g_items[MAX_DOWNLOADS];
extern int             g_item_count;
extern int             g_next_id;
extern HistoryItem     g_history[MAX_HISTORY];
extern int             g_history_count;
extern AppSettings     g_settings;
extern DebridConfig    g_debrid;
extern volatile int    g_running;
extern volatile int    g_active_dl_id;
extern char            g_local_ip[64];

/* util.c */
void        log_msg(const char *tag, const char *fmt, ...);
void        logs_copy_filtered(const char *filter, char *out, size_t out_sz);
void        logs_clear(void);
void        ensure_dir_recursive(const char *path);
int         write_file_atomic(const char *path, const char *data, size_t len);
char       *read_file_alloc(const char *path, size_t *out_len);
bool        is_usb_path(const char *path);
int         get_disk_space(const char *path, int64_t *total_bytes, int64_t *free_bytes);
void        sanitize_filename(char *name);
void        url_decode(char *dst, const char *src, size_t dst_sz);
void        extract_filename_from_url(const char *url, char *out, size_t out_sz);
void        extract_filename_from_cd(const char *header_val, char *out, size_t out_sz);
void        json_escape(char *dst, size_t dst_sz, const char *src);
int         json_get_string(const char *json, const char *key, char *out, size_t out_sz);
int         json_get_int(const char *json, const char *key, int default_val);
int64_t     json_get_int64(const char *json, const char *key, int64_t default_val);
bool        json_get_bool(const char *json, const char *key, bool default_val);
void        detect_local_ip(char *out, size_t out_sz);
const char *tr_lang(const char *pt, const char *en, const char *es, const char *fr,
                    const char *de, const char *it, const char *ja, const char *zh);
void        ps5_notify(const char *title, const char *body, bool is_progress);
const char *state_to_str(DlState st);
DlState     str_to_state(const char *s);
int64_t     now_epoch_sec(void);
uint64_t    now_mono_ms(void);
bool        ends_with_ci(const char *s, const char *suffix);

/* disks.c */
int         disks_scan(DiskInfo *out, int max);
bool        disks_find_by_marker(const char *marker_name, const char *id, char *out_root, size_t out_sz);
int         disks_bind_marker(const char *usb_root, const char *marker_name, char *out_id, size_t out_sz);
bool        disks_resolve_dl_dir(char *out_dir, size_t out_sz);

/* dl_engine.c */
int         dl_engine_init(void);
void        dl_engine_term(void);
void        settings_load(void);
void        settings_save_locked(void);
void        queue_load(void);
void        queue_save_locked(void);
void        history_load(void);
void        history_save_locked(void);
void        history_add_locked(const char *name, const char *dir, int64_t size, bool installed);
int         dl_add(const char *url, const char *dir, const char *name, const char *referer,
                   int conns, bool insecure, bool auto_install, bool delete_after_install);
int         dl_pause(int id);
int         dl_resume(int id);
int         dl_replace_url(int id, const char *new_url);
int         dl_delete(int id, bool delete_file);
int         dl_active_usb_path(char *out, size_t out_sz);
void       *dl_worker_thread(void *arg);
int         http_get_text(const char *url, const char *auth_bearer, char *out_buf, size_t out_sz, int *out_status);
int         http_post_form(const char *url, const char *auth_bearer, const char *content_type,
                           const char *body, char *out_buf, size_t out_sz, int *out_status);
bool        http_probe_is_file(const char *url, const char *referer, int *out_status, int64_t *out_size);

/* catch.c */
int         ps5_open_browser_url(const char *url);
int         catch_start(int dl_id, const char *page_url);
void        catch_cancel(void);
bool        catch_is_active(void);
const char *catch_status_str(void);

/* debrid.c */
void        debrid_load(void);
void        debrid_save(void);
bool        debrid_has_key_for(const char *provider);
int         debrid_unrestrict(const char *provider, const char *link,
                              char *out_url, size_t out_url_sz,
                              char *out_name, size_t out_name_sz,
                              char *out_err, size_t out_err_sz);
int         debrid_unrestrict_ex(const char *provider, const char *link, bool only_if_cached,
                                 const char *dir, const char *name, int conns, bool insecure,
                                 bool auto_install, bool delete_after,
                                 char *out_url, size_t out_url_sz,
                                 char *out_name, size_t out_name_sz,
                                 bool *out_queued_watch,
                                 char *out_err, size_t out_err_sz);
void        debrid_pending_json(char *out, size_t out_sz);
void        debrid_pending_cancel(int watch_id);
int         debrid_auth_start(const char *provider, char *out_json, size_t out_sz);
int         debrid_auth_poll(char *out_json, size_t out_sz);
void        debrid_auth_cancel(void);

/* pkg_install.c */
int         pkg_enqueue(const char *path, bool delete_after, char *err, size_t err_sz);
int         pkg_cancel(int id);
void        pkg_status_json(char *out, size_t out_sz);
void        pkg_clear_finished(void);
void       *pkg_worker_thread(void *arg);

/* saves_engine.c */
int         saves_init(void);
void        saves_stop(void);
void        saves_wake(void);
void        saves_set_paused(bool paused);
bool        saves_is_paused(void);
bool        saves_is_copying_on(const char *usb_root);
void        saves_status_json(char *out, size_t out_sz);
void        saves_list_json(char *out, size_t out_sz);
void        saves_config_json(char *out, size_t out_sz);
int         saves_update_config(const char *json_body, char *err, size_t err_sz);
int         saves_bind_usb(const char *usb_root, char *err, size_t err_sz);
int         saves_submit_restore(const char *json_body, char *err, size_t err_sz);
int         saves_stream_zip(int client_fd, const char *ps, const char *uid, const char *title,
                             const char *save, const char *source);
void       *saves_worker_thread(void *arg);

/* launcher.c */
int         launcher_install_tile(bool force);

/* server.c */
void       *http_server_thread(void *arg);

#endif
