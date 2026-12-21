#include "common.h"

#include <dlfcn.h>
#include <ps5/kernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define AUTHID_SYSTEM    0x4801000000000013ULL
#define AUTHID_SHELLCORE 0x3800000000000010ULL
#define ERR_NO_SPACE_1   0x80940004U
#define ERR_NO_SPACE_2   0x80940007U

typedef struct {
    const char *uri, *ex_uri, *scenario, *content_id, *name, *icon;
    uint64_t rest[8];
} InstMeta;

typedef struct {
    char content_id[48];
    int  type;
    int  platform;
} InstInfo;

typedef struct {
    char bytes[0x2700];
} InstPlaygo;

typedef struct {
    char     status[16];
    char     source[8];
    uint32_t remaining;
    uint64_t got;
    uint64_t first_chunk;
    uint64_t total;
    uint32_t promote;
    struct {
        int32_t code;
        int32_t version;
        char    text[512];
        char    type[9];
    } error;
    int32_t  local_percent;
    bool     copy_only;
    char     rest[256];
} InstStatus;

static int (*fn_init)(void) = NULL;
static int (*fn_term)(void) = NULL;
static int (*fn_install)(InstMeta *, InstInfo *, InstPlaygo *) = NULL;
static int (*fn_status)(const char *, InstStatus *) = NULL;
static int (*fn_exists)(const char *, int *) = NULL;
static bool g_syms_loaded = false;

static pthread_mutex_t g_pkg_mtx = PTHREAD_MUTEX_INITIALIZER;
static PkgJob g_pkg_jobs[MAX_PKG_QUEUE];
static int    g_pkg_count = 0;
static int    g_pkg_next_id = 1;

static void *resolve_sym(const char *name) {
    uint32_t handle = 0;
    void *p = dlsym(RTLD_DEFAULT, name);
    if (!p && kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &handle) == 0) {
        p = (void *)kernel_dynlib_dlsym(-1, handle, name);
    }
    return p;
}

static bool load_pkg_syms(void) {
    if (g_syms_loaded) return (fn_init && fn_install && fn_status);
    g_syms_loaded = true;
    fn_init    = (int (*)(void))resolve_sym("sceAppInstUtilInitialize");
    fn_term    = (int (*)(void))resolve_sym("sceAppInstUtilTerminate");
    fn_install = (int (*)(InstMeta *, InstInfo *, InstPlaygo *))resolve_sym("sceAppInstUtilInstallByPackage");
    fn_status  = (int (*)(const char *, InstStatus *))resolve_sym("sceAppInstUtilGetInstallStatus");
    fn_exists  = (int (*)(const char *, int *))resolve_sym("sceAppInstUtilAppExists");
    log_msg("pkg", "libSceAppInstUtil symbols: init=%d term=%d install=%d status=%d exists=%d",
            fn_init ? 1 : 0, fn_term ? 1 : 0, fn_install ? 1 : 0, fn_status ? 1 : 0, fn_exists ? 1 : 0);
    return (fn_init && fn_install && fn_status);
}

static bool extract_title_id(const char *cid, char out[10]) {
    out[0] = '\0';
    if (!cid) return false;
    const char *dash = strchr(cid, '-');
    if (!dash || strlen(dash + 1) < 9) return false;
    memcpy(out, dash + 1, 9);
    out[9] = '\0';
    return true;
}

static bool check_app_already_installed(const char *cid) {
    char tid[10];
    if (!extract_title_id(cid, tid)) return false;
    char app_dir[64];
    snprintf(app_dir, sizeof(app_dir), "/user/app/%s", tid);
    if (access(app_dir, F_OK) == 0) return true;
    if (fn_exists) {
        int exists = 0;
        pthread_mutex_lock(&g_appinst_mtx);
        int rc = fn_exists(tid, &exists);
        pthread_mutex_unlock(&g_appinst_mtx);
        if (rc == 0 && exists != 0) return true;
    }
    return false;
}

static int submit_one(const char *path, const char *name, uint64_t authid,
                      char *content_id, size_t cid_sz) {
    static char s_uri[MAX_PATH_LEN + MAX_NAME_LEN + 16];
    static char s_name[MAX_NAME_LEN];
    static InstMeta   s_meta;
    static InstInfo   s_info;
    static InstPlaygo s_playgo;

    memset(&s_meta, 0, sizeof(s_meta));
    memset(&s_info, 0, sizeof(s_info));
    memset(&s_playgo, 0, sizeof(s_playgo));

    /* Installer sees /data/ as /user/data/ */
    snprintf(s_uri, sizeof(s_uri), "%s%s", (strncmp(path, "/data/", 6) == 0) ? "/user" : "", path);
    snprintf(s_name, sizeof(s_name), "%s", (name && name[0]) ? name : "Package");
    s_meta.uri = s_uri;
    s_meta.ex_uri = "";
    s_meta.scenario = "";
    s_meta.content_id = "";
    s_meta.icon = "";
    s_meta.name = s_name;

    pthread_mutex_lock(&g_appinst_mtx);
    int err = fn_init();
    if (err == 0) {
        uint64_t saved = authid ? kernel_get_ucred_authid(-1) : 0;
        if (saved) kernel_set_ucred_authid(-1, authid);
        err = fn_install(&s_meta, &s_info, &s_playgo);
        if (saved) kernel_set_ucred_authid(-1, saved);
        if (err == 0) {
            snprintf(content_id, cid_sz, "%.47s", s_info.content_id);
        } else if (fn_term) {
            fn_term(); /* reset library state after refusal */
        }
    }
    pthread_mutex_unlock(&g_appinst_mtx);
    return err;
}

static int install_submit(const char *path, const char *name, char *content_id, size_t cid_sz) {
    if (!load_pkg_syms()) return -1;
    unsigned fw = (unsigned)kernel_get_fw_version() >> 24;
    uint64_t primary = ((fw >> 4) * 10 + (fw & 15) >= 11) ? AUTHID_SYSTEM : AUTHID_SHELLCORE;
    int err = submit_one(path, name, primary, content_id, cid_sz);
    if (err == 0) return 0;
    if ((unsigned)err == ERR_NO_SPACE_1 || (unsigned)err == ERR_NO_SPACE_2) return err;
    log_msg("pkg", "primary submit returned 0x%08x, retrying with process authid", (unsigned)err);
    return submit_one(path, name, 0, content_id, cid_sz);
}

static int install_poll(const char *content_id, InstStatus *out) {
    if (!fn_status) return -1;
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g_appinst_mtx);
    int err = fn_status(content_id, out);
    pthread_mutex_unlock(&g_appinst_mtx);
    return err;
}

static void install_release(void) {
    pthread_mutex_lock(&g_appinst_mtx);
    if (fn_term) fn_term();
    pthread_mutex_unlock(&g_appinst_mtx);
}

int pkg_enqueue(const char *path, bool delete_after, char *err, size_t err_sz) {
    if (!path || !path[0]) { if (err) snprintf(err, err_sz, "Caminho invalido."); return -1; }
    if (!ends_with_ci(path, ".pkg")) { if (err) snprintf(err, err_sz, "Selecione um arquivo .pkg valido."); return -1; }
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 4096) {
        if (err) snprintf(err, err_sz, "Arquivo .pkg nao encontrado ou incompleto.");
        return -1;
    }

    int64_t free_b = 0;
    if (get_disk_space("/user", NULL, &free_b) == 0 && free_b > 0 && free_b < (int64_t)st.st_size / 2) {
        log_msg("pkg", "warning: /user free space is low (%lld MB) for %s",
                (long long)(free_b / (1024 * 1024)), path);
    }

    pthread_mutex_lock(&g_pkg_mtx);
    for (int i = 0; i < g_pkg_count; i++) {
        if (strcmp(g_pkg_jobs[i].path, path) == 0 &&
            (g_pkg_jobs[i].state == PKG_QUEUED || g_pkg_jobs[i].state == PKG_INSTALLING)) {
            pthread_mutex_unlock(&g_pkg_mtx);
            if (err) snprintf(err, err_sz, "Este PKG ja esta na fila de instalacao.");
            return -1;
        }
    }
    if (g_pkg_count >= MAX_PKG_QUEUE) {
        /* drop oldest finished job */
        int rm = -1;
        for (int i = 0; i < g_pkg_count; i++) {
            if (g_pkg_jobs[i].state == PKG_DONE || g_pkg_jobs[i].state == PKG_ERROR) { rm = i; break; }
        }
        if (rm < 0) {
            pthread_mutex_unlock(&g_pkg_mtx);
            if (err) snprintf(err, err_sz, "Fila de instalacao cheia.");
            return -1;
        }
        for (int i = rm; i < g_pkg_count - 1; i++) g_pkg_jobs[i] = g_pkg_jobs[i + 1];
        g_pkg_count--;
    }

    PkgJob *j = &g_pkg_jobs[g_pkg_count++];
    memset(j, 0, sizeof(*j));
    j->id = g_pkg_next_id++;
    snprintf(j->path, sizeof(j->path), "%s", path);
    const char *base = strrchr(path, '/');
    snprintf(j->name, sizeof(j->name), "%s", base ? base + 1 : path);
    j->state = PKG_QUEUED;
    j->delete_after = delete_after;
    j->total = (int64_t)st.st_size;
    j->updated_at = now_epoch_sec();
    int id = j->id;
    pthread_mutex_unlock(&g_pkg_mtx);

    log_msg("pkg", "queued #%d: %s (delete_after=%d)", id, j->name, delete_after ? 1 : 0);
    return id;
}

void pkg_clear_finished(void) {
    pthread_mutex_lock(&g_pkg_mtx);
    int w = 0;
    for (int i = 0; i < g_pkg_count; i++) {
        if (g_pkg_jobs[i].state == PKG_QUEUED || g_pkg_jobs[i].state == PKG_INSTALLING) {
            g_pkg_jobs[w++] = g_pkg_jobs[i];
        }
    }
    g_pkg_count = w;
    pthread_mutex_unlock(&g_pkg_mtx);
}

int pkg_cancel(int id) {
    int rc = -1;
    pthread_mutex_lock(&g_pkg_mtx);
    for (int i = 0; i < g_pkg_count; i++) {
        if (g_pkg_jobs[i].id == id) {
            if (g_pkg_jobs[i].state == PKG_QUEUED) {
                g_pkg_jobs[i].state = PKG_ERROR;
                snprintf(g_pkg_jobs[i].status_text, sizeof(g_pkg_jobs[i].status_text), "cancelled");
                snprintf(g_pkg_jobs[i].error, sizeof(g_pkg_jobs[i].error), "Cancelado pelo usuario.");
                g_pkg_jobs[i].updated_at = now_epoch_sec();
                rc = 0;
            } else if (g_pkg_jobs[i].state == PKG_INSTALLING) {
                g_pkg_jobs[i].cancel_req = 1;
                rc = 0;
            }
            break;
        }
    }
    pthread_mutex_unlock(&g_pkg_mtx);
    return rc;
}

void pkg_status_json(char *out, size_t out_sz) {
    pthread_mutex_lock(&g_pkg_mtx);
    size_t pos = (size_t)snprintf(out, out_sz, "[");
    for (int i = 0; i < g_pkg_count; i++) {
        PkgJob *j = &g_pkg_jobs[i];
        const char *st = "idle";
        if (j->state == PKG_QUEUED) st = "queued";
        else if (j->state == PKG_INSTALLING) st = "installing";
        else if (j->state == PKG_DONE) st = "done";
        else if (j->state == PKG_ERROR) st = "error";

        char nesc[MAX_NAME_LEN * 2], pesc[MAX_PATH_LEN * 2], eesc[MAX_ERR_LEN * 2], sesc[64];
        json_escape(nesc, sizeof(nesc), j->name);
        json_escape(pesc, sizeof(pesc), j->path);
        json_escape(eesc, sizeof(eesc), j->error);
        json_escape(sesc, sizeof(sesc), j->status_text);

        int el = snprintf(out + pos, out_sz - pos,
            "%s{\"id\":%d,\"name\":\"%s\",\"path\":\"%s\",\"content_id\":\"%s\","
            "\"state\":\"%s\",\"status_text\":\"%s\",\"local_percent\":%d,"
            "\"already_installed\":%s,\"delete_after\":%s,\"got\":%lld,\"total\":%lld,\"error\":\"%s\"}",
            i > 0 ? "," : "", j->id, nesc, pesc, j->content_id, st, sesc,
            j->local_percent, j->already_installed ? "true" : "false",
            j->delete_after ? "true" : "false",
            (long long)j->got, (long long)j->total, eesc);
        if (el > 0 && pos + (size_t)el + 8 < out_sz) pos += (size_t)el;
    }
    snprintf(out + pos, out_sz - pos, "]");
    pthread_mutex_unlock(&g_pkg_mtx);
}

void *pkg_worker_thread(void *arg) {
    (void)arg;
    log_msg("pkg", "FPKG installer worker ready");
    while (g_running) {
        int idx = -1;
        char path[MAX_PATH_LEN + MAX_NAME_LEN] = "";
        char name[MAX_NAME_LEN] = "";
        bool del_after = false;

        pthread_mutex_lock(&g_pkg_mtx);
        for (int i = 0; i < g_pkg_count; i++) {
            if (g_pkg_jobs[i].state == PKG_QUEUED) {
                idx = i;
                g_pkg_jobs[i].state = PKG_INSTALLING;
                g_pkg_jobs[i].updated_at = now_epoch_sec();
                snprintf(path, sizeof(path), "%s", g_pkg_jobs[i].path);
                snprintf(name, sizeof(name), "%s", g_pkg_jobs[i].name);
                del_after = g_pkg_jobs[i].delete_after;
                break;
            }
        }
        pthread_mutex_unlock(&g_pkg_mtx);

        if (idx < 0) { usleep(400 * 1000); continue; }

        char cid[64] = "";
        log_msg("pkg", "starting install: %s", path);
        ps5_notify(tr_lang("Instalando PKG", "Installing PKG", "Instalando PKG", "Installation PKG",
                           "PKG wird installiert", "Installazione PKG", "PKG インストール中", "正在安装 PKG"), name, true);
        int err = install_submit(path, name, cid, sizeof(cid));
        if (err != 0) {
            pthread_mutex_lock(&g_pkg_mtx);
            g_pkg_jobs[idx].state = PKG_ERROR;
            if ((unsigned)err == ERR_NO_SPACE_1 || (unsigned)err == ERR_NO_SPACE_2) {
                snprintf(g_pkg_jobs[idx].error, sizeof(g_pkg_jobs[idx].error),
                         "Espaco insuficiente no console para instalar (0x%08x).", (unsigned)err);
            } else {
                snprintf(g_pkg_jobs[idx].error, sizeof(g_pkg_jobs[idx].error),
                         "Falha ao iniciar instalacao (0x%08x).", (unsigned)err);
            }
            g_pkg_jobs[idx].updated_at = now_epoch_sec();
            pthread_mutex_unlock(&g_pkg_mtx);
            ps5_notify(tr_lang("Erro ao instalar PKG", "PKG install error", "Error al instalar PKG", "Erreur installation PKG",
                               "PKG-Installationsfehler", "Errore installazione PKG", "PKG インストールエラー", "PKG 安装失败"), name, false);
            log_msg("pkg", "submit failed for %s: 0x%08x", name, (unsigned)err);
            continue;
        }

        bool already = check_app_already_installed(cid);
        pthread_mutex_lock(&g_pkg_mtx);
        snprintf(g_pkg_jobs[idx].content_id, sizeof(g_pkg_jobs[idx].content_id), "%s", cid);
        g_pkg_jobs[idx].already_installed = already;
        pthread_mutex_unlock(&g_pkg_mtx);
        log_msg("pkg", "submitted %s (content_id=%s already_installed=%d)", name, cid, already ? 1 : 0);

        bool finished = false, ok = false, cancelled = false;
        char fail_msg[MAX_ERR_LEN] = "";
        char last_st[32] = "";
        int miss = 0, ticks = 0;
        int64_t last_got = -1;
        while (g_running && !finished) {
            usleep(1000 * 1000);
            ticks++;

            pthread_mutex_lock(&g_pkg_mtx);
            bool creq = (g_pkg_jobs[idx].cancel_req != 0);
            pthread_mutex_unlock(&g_pkg_mtx);
            if (creq) {
                cancelled = true;
                finished = true;
                ok = false;
                snprintf(fail_msg, sizeof(fail_msg), "Monitoramento cancelado pelo usuario (verifique a fila de Downloads do PS5).");
                break;
            }

            InstStatus st;
            int prc = install_poll(cid, &st);
            if (prc != 0) {
                if (miss == 0 || (miss % 5 == 0)) {
                    log_msg("pkg", "poll %s returned 0x%08x (miss=%d)", name, (unsigned)prc, miss + 1);
                }
                if (++miss >= 15) {
                    finished = true;
                    ok = true;
                }
                continue;
            }
            miss = 0;

            if (strcmp(last_st, st.status) != 0 || (ticks % 5 == 0 && (int64_t)st.got != last_got) || ticks == 1 || (ticks % 15 == 0)) {
                log_msg("pkg", "status %s: st='%s' src='%s' got=%llu total=%llu pct=%d promote=%u copy_only=%d err=0x%08x '%s'",
                        name, st.status, st.source,
                        (unsigned long long)st.got, (unsigned long long)st.total,
                        (int)st.local_percent, (unsigned)st.promote, st.copy_only ? 1 : 0,
                        (unsigned)st.error.code, st.error.text);
                snprintf(last_st, sizeof(last_st), "%.31s", st.status);
                last_got = (int64_t)st.got;
            }

            pthread_mutex_lock(&g_pkg_mtx);
            if (st.total > 0) g_pkg_jobs[idx].total = (int64_t)st.total;
            g_pkg_jobs[idx].local_percent = (int)st.local_percent;
            snprintf(g_pkg_jobs[idx].status_text, sizeof(g_pkg_jobs[idx].status_text), "%.31s", st.status);
            if (st.got > 0) {
                g_pkg_jobs[idx].got = (int64_t)st.got;
            } else if (st.local_percent > 0 && g_pkg_jobs[idx].total > 0) {
                g_pkg_jobs[idx].got = (g_pkg_jobs[idx].total * (int64_t)st.local_percent) / 100;
            } else {
                g_pkg_jobs[idx].got = 0;
            }
            g_pkg_jobs[idx].updated_at = now_epoch_sec();
            pthread_mutex_unlock(&g_pkg_mtx);

            bool active_st = (strcasecmp(st.status, "installing") == 0 ||
                              strcasecmp(st.status, "copying") == 0 ||
                              strcasecmp(st.status, "downloading") == 0 ||
                              strcasecmp(st.status, "preparing") == 0);
            if (strcasecmp(st.status, "installed") == 0 ||
                strcasecmp(st.status, "complete") == 0 ||
                strcasecmp(st.status, "completed") == 0 ||
                strcasecmp(st.status, "playable") == 0 ||
                (st.total > 0 && st.got >= st.total && st.error.code == 0 && !active_st)) {
                finished = true;
                ok = true;
            } else if (st.error.code != 0 ||
                       strcasecmp(st.status, "failed") == 0 ||
                       strcasecmp(st.status, "error") == 0 ||
                       strcasecmp(st.status, "canceled") == 0 ||
                       strcasecmp(st.status, "cancelled") == 0 ||
                       strcasecmp(st.status, "stopped") == 0) {
                finished = true;
                ok = false;
                snprintf(fail_msg, sizeof(fail_msg), "Erro de instalacao (0x%08x): %.120s",
                         (unsigned)st.error.code,
                         st.error.text[0] ? st.error.text : (st.status[0] ? st.status : "falha no AppInstUtil"));
            }
        }
        install_release();

        pthread_mutex_lock(&g_pkg_mtx);
        if (ok) {
            g_pkg_jobs[idx].state = PKG_DONE;
            g_pkg_jobs[idx].got = g_pkg_jobs[idx].total;
            g_pkg_jobs[idx].local_percent = 100;
            if (del_after && !cancelled) {
                if (unlink(path) == 0) log_msg("pkg", "deleted pkg after install: %s", path);
            }
        } else {
            g_pkg_jobs[idx].state = PKG_ERROR;
            snprintf(g_pkg_jobs[idx].error, sizeof(g_pkg_jobs[idx].error), "%s",
                     fail_msg[0] ? fail_msg : "Instalacao falhou.");
        }
        g_pkg_jobs[idx].updated_at = now_epoch_sec();
        pthread_mutex_unlock(&g_pkg_mtx);

        if (ok) {
            pthread_mutex_lock(&g_mutex);
            for (int i = 0; i < g_history_count; i++) {
                if (strcmp(g_history[i].name, name) == 0) {
                    g_history[i].installed = true;
                    history_save_locked();
                    break;
                }
            }
            pthread_mutex_unlock(&g_mutex);
            ps5_notify(tr_lang("PKG instalado!", "PKG installed!", "¡PKG instalado!", "PKG installé !",
                               "PKG installiert!", "PKG installato!", "PKG インストール完了!", "PKG 安装完成!"), name, false);
            log_msg("pkg", "DONE installing %s", name);
        } else {
            ps5_notify(tr_lang("Erro ao instalar PKG", "PKG install error", "Error al instalar PKG", "Erreur installation PKG",
                               "PKG-Installationsfehler", "Errore installazione PKG", "PKG インストールエラー", "PKG 安装失败"), name, false);
            log_msg("pkg", "FAILED %s: %s", name, fail_msg);
        }
    }
    return NULL;
}
