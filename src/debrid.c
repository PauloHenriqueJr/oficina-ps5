#include "common.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static void url_encode(char *dst, size_t dst_sz, const char *src) {
    static const char hex[] = "0123456789ABCDEF";
    size_t j = 0;
    while (*src && j + 4 < dst_sz) {
        unsigned char c = (unsigned char)*src++;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') dst[j++] = (char)c;
        else { dst[j++] = '%'; dst[j++] = hex[(c >> 4) & 0xF]; dst[j++] = hex[c & 0xF]; }
    }
    dst[j] = '\0';
}

void debrid_load(void) {
    memset(&g_debrid, 0, sizeof(g_debrid));
    strcpy(g_debrid.active_provider, "realdebrid");
    size_t len = 0;
    char *raw = read_file_alloc(OFICINA_DEBRID_FILE, &len);
    if (!raw) return;
    json_get_string(raw, "torbox_key", g_debrid.torbox_key, sizeof(g_debrid.torbox_key));
    json_get_string(raw, "realdebrid_key", g_debrid.realdebrid_key, sizeof(g_debrid.realdebrid_key));
    json_get_string(raw, "alldebrid_key", g_debrid.alldebrid_key, sizeof(g_debrid.alldebrid_key));
    json_get_string(raw, "premiumize_key", g_debrid.premiumize_key, sizeof(g_debrid.premiumize_key));
    json_get_string(raw, "active_provider", g_debrid.active_provider, sizeof(g_debrid.active_provider));
    free(raw);
}

void debrid_save(void) {
    char tb[512], rd[512], ad[512], pm[512], ap[64];
    json_escape(tb, sizeof(tb), g_debrid.torbox_key);
    json_escape(rd, sizeof(rd), g_debrid.realdebrid_key);
    json_escape(ad, sizeof(ad), g_debrid.alldebrid_key);
    json_escape(pm, sizeof(pm), g_debrid.premiumize_key);
    json_escape(ap, sizeof(ap), g_debrid.active_provider);
    char buf[2560];
    int n = snprintf(buf, sizeof(buf),
        "{\n  \"torbox_key\": \"%s\",\n  \"realdebrid_key\": \"%s\",\n"
        "  \"alldebrid_key\": \"%s\",\n  \"premiumize_key\": \"%s\",\n"
        "  \"active_provider\": \"%s\"\n}\n", tb, rd, ad, pm, ap);
    if (n > 0) write_file_atomic(OFICINA_DEBRID_FILE, buf, (size_t)n);
}

bool debrid_has_key_for(const char *provider) {
    if (!provider || !provider[0]) provider = g_debrid.active_provider;
    if (strcmp(provider, "realdebrid") == 0) return g_debrid.realdebrid_key[0] != '\0';
    if (strcmp(provider, "torbox") == 0)     return g_debrid.torbox_key[0] != '\0';
    if (strcmp(provider, "alldebrid") == 0)  return g_debrid.alldebrid_key[0] != '\0';
    if (strcmp(provider, "premiumize") == 0) return g_debrid.premiumize_key[0] != '\0';
    return false;
}

static void format_debrid_error(const char *label, const char *raw_err, int status,
                                char *out_err, size_t out_err_sz) {
    if (status == 0) {
        snprintf(out_err, out_err_sz, "Sem resposta de rede/SSL ao contatar %s. Desmarque 'Usar Debrid' para baixar direto.", label);
        return;
    }
    if (raw_err && (strcasestr(raw_err, "too big") || strcasestr(raw_err, "file size") || strcasestr(raw_err, "size limit"))) {
        snprintf(out_err, out_err_sz, "O %s nao aceita arquivos desse tamanho (limite do plano). Use 'Baixar sem Debrid'.", label);
        return;
    }
    if (status == 401 || status == 403 || (raw_err && (strcasestr(raw_err, "bad token") || strcasestr(raw_err, "invalid api")))) {
        snprintf(out_err, out_err_sz, "API key do %s invalida ou expirada.", label);
        return;
    }
    if (raw_err && (strcasestr(raw_err, "unsupported") || strcasestr(raw_err, "not supported"))) {
        snprintf(out_err, out_err_sz, "O %s nao suporta este site. Use 'Baixar sem Debrid'.", label);
        return;
    }
    if (raw_err && raw_err[0]) { snprintf(out_err, out_err_sz, "%s: %s", label, raw_err); return; }
    snprintf(out_err, out_err_sz, "%s respondeu HTTP %d.", label, status);
}

#define MAX_TB_WATCH 8
typedef struct {
    bool active;
    int  id;
    int  web_id;
    char state[64];
    int  progress;
    char dir[MAX_PATH_LEN];
    char name[MAX_NAME_LEN];
    int  conns;
    bool insecure, auto_install, delete_after;
    volatile int cancel_req;
} TorboxWatch;

static TorboxWatch g_tb_watch[MAX_TB_WATCH];
static int g_tb_next_wid = 1;

void debrid_pending_json(char *out, size_t out_sz) {
    pthread_mutex_lock(&g_mutex);
    size_t pos = (size_t)snprintf(out, out_sz, "[");
    bool first = true;
    for (int i = 0; i < MAX_TB_WATCH; i++) {
        if (!g_tb_watch[i].active) continue;
        char nesc[MAX_NAME_LEN * 2], sesc[128];
        json_escape(nesc, sizeof(nesc), g_tb_watch[i].name[0] ? g_tb_watch[i].name : "Preparando no TorBox...");
        json_escape(sesc, sizeof(sesc), g_tb_watch[i].state);
        int el = snprintf(out + pos, out_sz - pos,
            "%s{\"id\":%d,\"web_id\":%d,\"name\":\"%s\",\"state\":\"%s\",\"progress\":%d}",
            first ? "" : ",", g_tb_watch[i].id, g_tb_watch[i].web_id, nesc, sesc, g_tb_watch[i].progress);
        first = false;
        if (el > 0 && pos + (size_t)el + 8 < out_sz) pos += (size_t)el;
    }
    snprintf(out + pos, out_sz - pos, "]");
    pthread_mutex_unlock(&g_mutex);
}

void debrid_pending_cancel(int watch_id) {
    pthread_mutex_lock(&g_mutex);
    for (int i = 0; i < MAX_TB_WATCH; i++) {
        if (g_tb_watch[i].active && g_tb_watch[i].id == watch_id) g_tb_watch[i].cancel_req = 1;
    }
    pthread_mutex_unlock(&g_mutex);
}

static void *torbox_watch_thread(void *arg) {
    int slot = *(int *)arg;
    free(arg);
    char *resp = (char *)malloc(32768);
    char *url = (char *)malloc(1024);
    if (!resp || !url) {
        free(resp); free(url);
        pthread_mutex_lock(&g_mutex); g_tb_watch[slot].active = false; pthread_mutex_unlock(&g_mutex);
        return NULL;
    }
    int web_id = 0;
    pthread_mutex_lock(&g_mutex); web_id = g_tb_watch[slot].web_id; pthread_mutex_unlock(&g_mutex);

    for (int att = 0; att < 180 && g_running; att++) {
        usleep(5000 * 1000);
        pthread_mutex_lock(&g_mutex);
        bool creq = (g_tb_watch[slot].cancel_req != 0);
        char key[256]; snprintf(key, sizeof(key), "%s", g_debrid.torbox_key);
        pthread_mutex_unlock(&g_mutex);
        if (creq || !key[0]) break;

        snprintf(url, 1024, "https://api.torbox.app/v1/api/webdl/mylist?id=%d", web_id);
        int status = 0;
        if (http_get_text(url, key, resp, 32768, &status) != 0 || status != 200) continue;

        char st[64] = "", nm[MAX_NAME_LEN] = "";
        json_get_string(resp, "download_state", st, sizeof(st));
        json_get_string(resp, "name", nm, sizeof(nm));
        int pct = json_get_int(resp, "progress", 0);
        if (pct > 0 && pct <= 1) pct = 100;
        bool fin = json_get_bool(resp, "download_finished", false);
        bool cached = json_get_bool(resp, "cached", false);

        pthread_mutex_lock(&g_mutex);
        if (st[0]) snprintf(g_tb_watch[slot].state, sizeof(g_tb_watch[slot].state), "%s", st);
        if (nm[0] && !g_tb_watch[slot].name[0]) snprintf(g_tb_watch[slot].name, sizeof(g_tb_watch[slot].name), "%s", nm);
        g_tb_watch[slot].progress = pct;
        pthread_mutex_unlock(&g_mutex);

        if (strcasestr(st, "fail") || strcasestr(st, "error")) {
            log_msg("debrid", "torbox watch wid=%d failed (%s)", web_id, st);
            ps5_notify("TorBox falhou", st, false);
            break;
        }
        if (fin || cached || strcasecmp(st, "cached") == 0 || strcasecmp(st, "completed") == 0) {
            char dl_url[MAX_URL_LEN] = "";
            snprintf(url, 1024, "https://api.torbox.app/v1/api/webdl/requestdl?token=%s&web_id=%d", key, web_id);
            if (http_get_text(url, NULL, resp, 32768, &status) != 0 || status != 200 ||
                json_get_string(resp, "data", dl_url, sizeof(dl_url)) != 0 || strncmp(dl_url, "http", 4) != 0) {
                snprintf(url, 1024, "https://api.torbox.app/v1/api/webdl/requestdl?token=%s&web_id=%d&file_id=0", key, web_id);
                http_get_text(url, NULL, resp, 32768, &status);
                json_get_string(resp, "data", dl_url, sizeof(dl_url));
            }
            if (strncmp(dl_url, "http", 4) == 0) {
                TorboxWatch wcopy;
                pthread_mutex_lock(&g_mutex); wcopy = g_tb_watch[slot]; pthread_mutex_unlock(&g_mutex);
                char final_nm[MAX_NAME_LEN]; snprintf(final_nm, sizeof(final_nm), "%s", wcopy.name[0] ? wcopy.name : nm);
                if (!final_nm[0]) extract_filename_from_url(dl_url, final_nm, sizeof(final_nm));
                dl_add(dl_url, wcopy.dir, final_nm, "", wcopy.conns, wcopy.insecure, wcopy.auto_install, wcopy.delete_after);
                log_msg("debrid", "torbox watch wid=%d ready -> queued download %s", web_id, final_nm);
                ps5_notify("TorBox pronto!", final_nm, false);
            }
            break;
        }
    }
    free(resp); free(url);
    pthread_mutex_lock(&g_mutex); g_tb_watch[slot].active = false; pthread_mutex_unlock(&g_mutex);
    return NULL;
}

static bool start_torbox_watch(int web_id, const char *init_state, const char *dir, const char *name,
                               int conns, bool insecure, bool auto_install, bool delete_after) {
    pthread_mutex_lock(&g_mutex);
    int slot = -1;
    for (int i = 0; i < MAX_TB_WATCH; i++) if (!g_tb_watch[i].active) { slot = i; break; }
    if (slot < 0) { pthread_mutex_unlock(&g_mutex); return false; }
    memset(&g_tb_watch[slot], 0, sizeof(TorboxWatch));
    g_tb_watch[slot].active = true;
    g_tb_watch[slot].id = g_tb_next_wid++;
    g_tb_watch[slot].web_id = web_id;
    snprintf(g_tb_watch[slot].state, sizeof(g_tb_watch[slot].state), "%s", init_state && init_state[0] ? init_state : "downloading");
    if (dir) snprintf(g_tb_watch[slot].dir, sizeof(g_tb_watch[slot].dir), "%s", dir);
    if (name) snprintf(g_tb_watch[slot].name, sizeof(g_tb_watch[slot].name), "%s", name);
    g_tb_watch[slot].conns = conns;
    g_tb_watch[slot].insecure = insecure;
    g_tb_watch[slot].auto_install = auto_install;
    g_tb_watch[slot].delete_after = delete_after;
    pthread_mutex_unlock(&g_mutex);

    int *arg = (int *)malloc(sizeof(int));
    if (!arg) { pthread_mutex_lock(&g_mutex); g_tb_watch[slot].active = false; pthread_mutex_unlock(&g_mutex); return false; }
    *arg = slot;
    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, WORKER_STACK_SZ);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, torbox_watch_thread, arg) != 0) {
        free(arg);
        pthread_mutex_lock(&g_mutex); g_tb_watch[slot].active = false; pthread_mutex_unlock(&g_mutex);
        pthread_attr_destroy(&attr);
        return false;
    }
    pthread_attr_destroy(&attr);
    return true;
}

int debrid_unrestrict(const char *provider, const char *link,
                      char *out_url, size_t out_url_sz,
                      char *out_name, size_t out_name_sz,
                      char *out_err, size_t out_err_sz) {
    return debrid_unrestrict_ex(provider, link, false, "", "", 0, true, false, false,
                                out_url, out_url_sz, out_name, out_name_sz, NULL, out_err, out_err_sz);
}

int debrid_unrestrict_ex(const char *provider, const char *link, bool only_if_cached,
                         const char *dir, const char *name, int conns, bool insecure,
                         bool auto_install, bool delete_after,
                         char *out_url, size_t out_url_sz,
                         char *out_name, size_t out_name_sz,
                         bool *out_queued_watch,
                         char *out_err, size_t out_err_sz) {
    if (out_queued_watch) *out_queued_watch = false;
    out_url[0] = out_name[0] = out_err[0] = '\0';
    if (!provider || !provider[0]) provider = g_debrid.active_provider;
    if (!link || !link[0]) { snprintf(out_err, out_err_sz, "Informe um link."); return -1; }

    char *resp = (char *)malloc(32768), *enc = (char *)malloc(4096), *body = (char *)malloc(4608);
    if (!resp || !enc || !body) { free(resp); free(enc); free(body); snprintf(out_err, out_err_sz, "Sem memoria."); return -1; }
    url_encode(enc, 4096, link);
    int status = 0, rc = -1;

    if (strcmp(provider, "realdebrid") == 0) {
        if (!g_debrid.realdebrid_key[0]) { snprintf(out_err, out_err_sz, "Configure a API key do Real-Debrid em Ajustes."); goto done; }
        snprintf(body, 4608, "link=%s", enc);
        rc = http_post_form("https://api.real-debrid.com/rest/1.0/unrestrict/link", g_debrid.realdebrid_key,
                            "application/x-www-form-urlencoded", body, resp, 32768, &status);
        if (rc == 0 && status == 200 && json_get_string(resp, "download", out_url, out_url_sz) == 0 && out_url[0]) {
            json_get_string(resp, "filename", out_name, out_name_sz); rc = 0; goto done;
        }
        char raw_err[256] = ""; json_get_string(resp, "error", raw_err, sizeof(raw_err));
        format_debrid_error("Real-Debrid", raw_err, status, out_err, out_err_sz); rc = -1;
    } else if (strcmp(provider, "alldebrid") == 0) {
        if (!g_debrid.alldebrid_key[0]) { snprintf(out_err, out_err_sz, "Configure a API key do AllDebrid em Ajustes."); goto done; }
        snprintf(body, 4608, "https://api.alldebrid.com/v4/link/unlock?agent=Oficina&apikey=%s&link=%s", g_debrid.alldebrid_key, enc);
        rc = http_get_text(body, NULL, resp, 32768, &status);
        if (rc == 0 && status == 200 && json_get_string(resp, "link", out_url, out_url_sz) == 0 && out_url[0]) {
            json_get_string(resp, "filename", out_name, out_name_sz); rc = 0; goto done;
        }
        char raw_err[256] = ""; json_get_string(resp, "message", raw_err, sizeof(raw_err));
        format_debrid_error("AllDebrid", raw_err, status, out_err, out_err_sz); rc = -1;
    } else if (strcmp(provider, "premiumize") == 0) {
        if (!g_debrid.premiumize_key[0]) { snprintf(out_err, out_err_sz, "Configure a API key do Premiumize em Ajustes."); goto done; }
        snprintf(body, 4608, "apikey=%s&src=%s", g_debrid.premiumize_key, enc);
        rc = http_post_form("https://www.premiumize.me/api/transfer/directdl", NULL,
                            "application/x-www-form-urlencoded", body, resp, 32768, &status);
        if (rc == 0 && status == 200 && json_get_string(resp, "location", out_url, out_url_sz) == 0 && out_url[0]) {
            json_get_string(resp, "filename", out_name, out_name_sz); rc = 0; goto done;
        }
        char raw_err[256] = ""; json_get_string(resp, "message", raw_err, sizeof(raw_err));
        format_debrid_error("Premiumize", raw_err, status, out_err, out_err_sz); rc = -1;
    } else if (strcmp(provider, "torbox") == 0) {
        if (!g_debrid.torbox_key[0]) { snprintf(out_err, out_err_sz, "Configure a API key do TorBox em Ajustes."); goto done; }
        snprintf(body, 4608, only_if_cached ? "link=%s&add_only_if_cached=true" : "link=%s", enc);
        rc = http_post_form("https://api.torbox.app/v1/api/webdl/createwebdownload", g_debrid.torbox_key,
                            "application/x-www-form-urlencoded", body, resp, 32768, &status);
        char c_err[256] = "";
        if (json_get_string(resp, "detail", c_err, sizeof(c_err)) != 0 || !c_err[0]) {
            json_get_string(resp, "error", c_err, sizeof(c_err));
        }
        log_msg("debrid", "torbox create status=%d rc=%d only_cached=%d detail='%.120s'",
                status, rc, only_if_cached ? 1 : 0, c_err);
        if (rc == 0 && status == 200) {
            int wid = json_get_int(resp, "webdownload_id", -1);
            if (wid < 0) wid = json_get_int(resp, "id", -1);
            if (wid >= 0) {
                /* 1) Try immediate requestdl without file_id (works for cached links) */
                snprintf(body, 4608, "https://api.torbox.app/v1/api/webdl/requestdl?token=%s&web_id=%d",
                         g_debrid.torbox_key, wid);
                if (http_get_text(body, NULL, resp, 32768, &status) == 0 && status == 200 &&
                    json_get_string(resp, "data", out_url, out_url_sz) == 0 && strncmp(out_url, "http", 4) == 0) {
                    extract_filename_from_url(out_url, out_name, out_name_sz);
                    rc = 0; goto done;
                }
                char r_err[256] = "";
                if (json_get_string(resp, "detail", r_err, sizeof(r_err)) != 0 || !r_err[0]) {
                    json_get_string(resp, "error", r_err, sizeof(r_err));
                }
                log_msg("debrid", "torbox requestdl(imm) wid=%d status=%d detail='%.120s'", wid, status, r_err);

                /* 2) Quick check in mylist; if still preparing and allowed, watch in background */
                char state[64] = "";
                bool ready = false;
                for (int att = 0; att < 3; att++) {
                    usleep(1500 * 1000);
                    snprintf(body, 4608, "https://api.torbox.app/v1/api/webdl/mylist?id=%d", wid);
                    int mstatus = 0;
                    if (http_get_text(body, g_debrid.torbox_key, resp, 32768, &mstatus) != 0 || mstatus != 200) continue;
                    state[0] = '\0';
                    json_get_string(resp, "download_state", state, sizeof(state));
                    bool fin = json_get_bool(resp, "download_finished", false);
                    bool cached = json_get_bool(resp, "cached", false);
                    if (fin || cached || strcasecmp(state, "cached") == 0 || strcasecmp(state, "completed") == 0) {
                        json_get_string(resp, "name", out_name, out_name_sz);
                        ready = true;
                        break;
                    }
                    if (strcasestr(state, "fail") || strcasestr(state, "error")) {
                        snprintf(out_err, out_err_sz, "O TorBox falhou ao preparar o arquivo (estado: %s). Use 'Baixar sem Debrid'.", state);
                        rc = -1; goto done;
                    }
                }
                if (ready) {
                    snprintf(body, 4608, "https://api.torbox.app/v1/api/webdl/requestdl?token=%s&web_id=%d",
                             g_debrid.torbox_key, wid);
                    if (http_get_text(body, NULL, resp, 32768, &status) == 0 && status == 200 &&
                        json_get_string(resp, "data", out_url, out_url_sz) == 0 && strncmp(out_url, "http", 4) == 0) {
                        if (!out_name[0]) extract_filename_from_url(out_url, out_name, out_name_sz);
                        rc = 0; goto done;
                    }
                    snprintf(body, 4608, "https://api.torbox.app/v1/api/webdl/requestdl?token=%s&web_id=%d&file_id=0",
                             g_debrid.torbox_key, wid);
                    if (http_get_text(body, NULL, resp, 32768, &status) == 0 && status == 200 &&
                        json_get_string(resp, "data", out_url, out_url_sz) == 0 && strncmp(out_url, "http", 4) == 0) {
                        if (!out_name[0]) extract_filename_from_url(out_url, out_name, out_name_sz);
                        rc = 0; goto done;
                    }
                    format_debrid_error("TorBox", r_err, status, out_err, out_err_sz);
                    rc = -1; goto done;
                }
                if (only_if_cached) {
                    snprintf(out_err, out_err_sz, "Este arquivo nao esta em cache no TorBox (nenhum slot foi usado). Desmarque 'So em cache' ou use 'Baixar sem Debrid'.");
                    rc = -1; goto done;
                }
                if (start_torbox_watch(wid, state, dir, name, conns, insecure, auto_install, delete_after)) {
                    if (out_queued_watch) *out_queued_watch = true;
                    rc = 0; goto done;
                }
                snprintf(out_err, out_err_sz, "TorBox preparando na nuvem (estado: %s). Tente novamente em instantes.", state[0] ? state : "downloading");
                rc = -1; goto done;
            }
        }
        if (only_if_cached && c_err[0] && (strcasestr(c_err, "cache") || status == 404)) {
            snprintf(out_err, out_err_sz, "Este arquivo nao esta em cache no TorBox (nenhum slot foi usado). Use 'Baixar sem Debrid'.");
            rc = -1; goto done;
        }
        format_debrid_error("TorBox", c_err, status, out_err, out_err_sz); rc = -1;
    } else {
        snprintf(out_err, out_err_sz, "Provedor desconhecido.");
    }
done:
    log_msg("debrid", "provider=%s status=%d rc=%d", provider, status, rc);
    free(resp); free(enc); free(body);
    return rc;
}

/* Device-code / PIN QR login for Real-Debrid and AllDebrid */
#define RD_CLIENT_ID "X245A4XAIBGVM"

static struct {
    bool active;
    char provider[32];
    char device_code[256];
    char user_code[64];
    char check_token[256];
    char verify_url[512];
} g_deb_auth;

void debrid_auth_cancel(void) {
    pthread_mutex_lock(&g_mutex);
    memset(&g_deb_auth, 0, sizeof(g_deb_auth));
    pthread_mutex_unlock(&g_mutex);
}

int debrid_auth_start(const char *provider, char *out_json, size_t out_sz) {
    if (!provider) provider = "";
    char *resp = (char *)malloc(16384);
    if (!resp) { snprintf(out_json, out_sz, "{\"error\":\"Sem memoria.\"}"); return -1; }
    int status = 0;

    if (strcmp(provider, "torbox") == 0) {
        int rc = http_get_text("https://api.torbox.app/v1/api/user/auth/device/start?app=Oficina", NULL, resp, 16384, &status);
        char dcode[256] = "", code[64] = "", vurl[512] = "", fvurl[256] = "";
        if (rc != 0 || status != 200 ||
            json_get_string(resp, "device_code", dcode, sizeof(dcode)) != 0 || !dcode[0] ||
            json_get_string(resp, "code", code, sizeof(code)) != 0 || !code[0]) {
            free(resp);
            snprintf(out_json, out_sz, "{\"error\":\"Falha ao iniciar login no TorBox (HTTP %d).\"}", status);
            return -1;
        }
        json_get_string(resp, "verification_url_complete", vurl, sizeof(vurl));
        json_get_string(resp, "friendly_verification_url", fvurl, sizeof(fvurl));
        const char *qr_url = (vurl[0] && strlen(vurl) <= 78) ? vurl :
                             (fvurl[0] && strlen(fvurl) <= 78) ? fvurl : "https://tor.box/link";
        pthread_mutex_lock(&g_mutex);
        memset(&g_deb_auth, 0, sizeof(g_deb_auth));
        g_deb_auth.active = true;
        strcpy(g_deb_auth.provider, "torbox");
        snprintf(g_deb_auth.device_code, sizeof(g_deb_auth.device_code), "%s", dcode);
        snprintf(g_deb_auth.user_code, sizeof(g_deb_auth.user_code), "%s", code);
        snprintf(g_deb_auth.verify_url, sizeof(g_deb_auth.verify_url), "%s", qr_url);
        pthread_mutex_unlock(&g_mutex);
        char uesc[1024], cesc[128], fesc[512];
        json_escape(uesc, sizeof(uesc), qr_url);
        json_escape(cesc, sizeof(cesc), code);
        json_escape(fesc, sizeof(fesc), fvurl[0] ? fvurl : "https://tor.box/link");
        snprintf(out_json, out_sz,
                 "{\"ok\":true,\"provider\":\"torbox\",\"user_code\":\"%s\",\"url\":\"%s\",\"short_url\":\"%s\"}",
                 cesc, uesc, fesc);
        free(resp);
        return 0;
    }

    if (strcmp(provider, "realdebrid") == 0) {
        int rc = http_get_text("https://api.real-debrid.com/oauth/v2/device/code?client_id=" RD_CLIENT_ID "&new_credentials=yes",
                               NULL, resp, 16384, &status);
        char dcode[256] = "", ucode[64] = "", vurl[512] = "", dvurl[512] = "";
        if (rc != 0 || status != 200 ||
            json_get_string(resp, "device_code", dcode, sizeof(dcode)) != 0 || !dcode[0]) {
            free(resp);
            snprintf(out_json, out_sz, "{\"error\":\"Falha ao iniciar login no Real-Debrid (HTTP %d).\"}", status);
            return -1;
        }
        json_get_string(resp, "user_code", ucode, sizeof(ucode));
        json_get_string(resp, "verification_url", vurl, sizeof(vurl));
        json_get_string(resp, "direct_verification_url", dvurl, sizeof(dvurl));
        const char *qr_url = (vurl[0] && strlen(vurl) <= 74) ? vurl : "https://real-debrid.com/device";
        if (dvurl[0] && strlen(dvurl) <= 74) qr_url = dvurl;
        pthread_mutex_lock(&g_mutex);
        memset(&g_deb_auth, 0, sizeof(g_deb_auth));
        g_deb_auth.active = true;
        strcpy(g_deb_auth.provider, "realdebrid");
        snprintf(g_deb_auth.device_code, sizeof(g_deb_auth.device_code), "%s", dcode);
        snprintf(g_deb_auth.user_code, sizeof(g_deb_auth.user_code), "%s", ucode);
        snprintf(g_deb_auth.verify_url, sizeof(g_deb_auth.verify_url), "%s", qr_url);
        pthread_mutex_unlock(&g_mutex);
        char uesc[1024], cesc[128];
        json_escape(uesc, sizeof(uesc), qr_url);
        json_escape(cesc, sizeof(cesc), ucode);
        snprintf(out_json, out_sz, "{\"ok\":true,\"provider\":\"realdebrid\",\"user_code\":\"%s\",\"url\":\"%s\"}", cesc, uesc);
        free(resp);
        return 0;
    }

    if (strcmp(provider, "alldebrid") == 0) {
        int rc = http_get_text("https://api.alldebrid.com/v4/pin/get?agent=Oficina", NULL, resp, 16384, &status);
        char pin[64] = "", chk[256] = "", uurl[512] = "";
        if (rc != 0 || status != 200 ||
            json_get_string(resp, "pin", pin, sizeof(pin)) != 0 || !pin[0] ||
            json_get_string(resp, "check", chk, sizeof(chk)) != 0 || !chk[0]) {
            free(resp);
            snprintf(out_json, out_sz, "{\"error\":\"Falha ao iniciar login no AllDebrid (HTTP %d).\"}", status);
            return -1;
        }
        json_get_string(resp, "user_url", uurl, sizeof(uurl));
        if (!uurl[0]) snprintf(uurl, sizeof(uurl), "https://alldebrid.com/pin?pin=%s", pin);
        pthread_mutex_lock(&g_mutex);
        memset(&g_deb_auth, 0, sizeof(g_deb_auth));
        g_deb_auth.active = true;
        strcpy(g_deb_auth.provider, "alldebrid");
        snprintf(g_deb_auth.user_code, sizeof(g_deb_auth.user_code), "%s", pin);
        snprintf(g_deb_auth.check_token, sizeof(g_deb_auth.check_token), "%s", chk);
        snprintf(g_deb_auth.verify_url, sizeof(g_deb_auth.verify_url), "%s", uurl);
        pthread_mutex_unlock(&g_mutex);
        char uesc[1024], cesc[128];
        json_escape(uesc, sizeof(uesc), uurl);
        json_escape(cesc, sizeof(cesc), pin);
        snprintf(out_json, out_sz, "{\"ok\":true,\"provider\":\"alldebrid\",\"user_code\":\"%s\",\"url\":\"%s\"}", cesc, uesc);
        free(resp);
        return 0;
    }

    free(resp);
    snprintf(out_json, out_sz, "{\"error\":\"Provedor nao suporta login OAuth direto.\"}");
    return -1;
}

int debrid_auth_poll(char *out_json, size_t out_sz) {
    char prov[32] = "", dcode[256] = "", ucode[64] = "", chk[256] = "";
    pthread_mutex_lock(&g_mutex);
    if (!g_deb_auth.active) {
        pthread_mutex_unlock(&g_mutex);
        snprintf(out_json, out_sz, "{\"state\":\"idle\"}");
        return 0;
    }
    strcpy(prov, g_deb_auth.provider);
    strcpy(dcode, g_deb_auth.device_code);
    strcpy(ucode, g_deb_auth.user_code);
    strcpy(chk, g_deb_auth.check_token);
    pthread_mutex_unlock(&g_mutex);

    char *resp = (char *)malloc(16384);
    char *url = (char *)malloc(1024);
    char *body = (char *)malloc(1024);
    if (!resp || !url || !body) { free(resp); free(url); free(body); snprintf(out_json, out_sz, "{\"state\":\"pending\"}"); return 0; }
    int status = 0;

    if (strcmp(prov, "torbox") == 0) {
        char edcode[512];
        json_escape(edcode, sizeof(edcode), dcode);
        snprintf(body, 1024, "{\"device_code\":\"%s\"}", edcode);
        int rc = http_post_form("https://api.torbox.app/v1/api/user/auth/device/token", NULL,
                                "application/json", body, resp, 16384, &status);
        if (rc == 0 && status == 200) {
            char tok[256] = "";
            if ((json_get_string(resp, "access_token", tok, sizeof(tok)) == 0 && tok[0]) ||
                (json_get_string(resp, "auth", tok, sizeof(tok)) == 0 && tok[0]) ||
                (json_get_string(resp, "token", tok, sizeof(tok)) == 0 && tok[0]) ||
                (json_get_string(resp, "api_key", tok, sizeof(tok)) == 0 && tok[0])) {
                pthread_mutex_lock(&g_mutex);
                strncpy(g_debrid.torbox_key, tok, sizeof(g_debrid.torbox_key) - 1);
                strcpy(g_debrid.active_provider, "torbox");
                debrid_save();
                memset(&g_deb_auth, 0, sizeof(g_deb_auth));
                pthread_mutex_unlock(&g_mutex);
                log_msg("debrid", "TorBox connected via QR device login");
                snprintf(out_json, out_sz, "{\"state\":\"connected\",\"provider\":\"torbox\"}");
                free(resp); free(url); free(body);
                return 0;
            }
        }
        char err_code[128] = "";
        json_get_string(resp, "error", err_code, sizeof(err_code));
        if (err_code[0] &&
            strcmp(err_code, "DEVICE_CODE_NOT_USED") != 0 &&
            strcmp(err_code, "PENDING") != 0 &&
            strcmp(err_code, "AUTHORIZATION_PENDING") != 0 &&
            status == 400 && strcasestr(err_code, "EXPIRED") != NULL) {
            debrid_auth_cancel();
            snprintf(out_json, out_sz, "{\"state\":\"error\",\"error\":\"Codigo do TorBox expirado. Gere um novo QR Code.\"}");
            free(resp); free(url); free(body);
            return 0;
        }
        snprintf(out_json, out_sz, "{\"state\":\"pending\",\"provider\":\"torbox\"}");
        free(resp); free(url); free(body);
        return 0;
    }

    if (strcmp(prov, "realdebrid") == 0) {
        snprintf(url, 1024, "https://api.real-debrid.com/oauth/v2/device/credentials?client_id=" RD_CLIENT_ID "&code=%s", dcode);
        int rc = http_get_text(url, NULL, resp, 16384, &status);
        char cid[128] = "", csec[128] = "";
        if (rc == 0 && status == 200 &&
            json_get_string(resp, "client_id", cid, sizeof(cid)) == 0 && cid[0] &&
            json_get_string(resp, "client_secret", csec, sizeof(csec)) == 0 && csec[0]) {
            char ecid[256], ecsec[256], ecode[512];
            url_encode(ecid, sizeof(ecid), cid);
            url_encode(ecsec, sizeof(ecsec), csec);
            url_encode(ecode, sizeof(ecode), dcode);
            snprintf(body, 1024, "client_id=%s&client_secret=%s&code=%s&grant_type=http%%3A%%2F%%2Foauth.net%%2Fgrant_type%%2Fdevice%%2F1.0",
                     ecid, ecsec, ecode);
            int trc = http_post_form("https://api.real-debrid.com/oauth/v2/token", NULL,
                                     "application/x-www-form-urlencoded", body, resp, 16384, &status);
            char tok[256] = "";
            if (trc == 0 && status == 200 && json_get_string(resp, "access_token", tok, sizeof(tok)) == 0 && tok[0]) {
                pthread_mutex_lock(&g_mutex);
                strncpy(g_debrid.realdebrid_key, tok, sizeof(g_debrid.realdebrid_key) - 1);
                strcpy(g_debrid.active_provider, "realdebrid");
                debrid_save();
                memset(&g_deb_auth, 0, sizeof(g_deb_auth));
                pthread_mutex_unlock(&g_mutex);
                log_msg("debrid", "Real-Debrid connected via QR device login");
                snprintf(out_json, out_sz, "{\"state\":\"connected\",\"provider\":\"realdebrid\"}");
                free(resp); free(url); free(body);
                return 0;
            }
            snprintf(out_json, out_sz, "{\"state\":\"error\",\"error\":\"Falha ao obter token do Real-Debrid.\"}");
            free(resp); free(url); free(body);
            return 0;
        }
        snprintf(out_json, out_sz, "{\"state\":\"pending\",\"provider\":\"realdebrid\"}");
        free(resp); free(url); free(body);
        return 0;
    }

    if (strcmp(prov, "alldebrid") == 0) {
        snprintf(url, 1024, "https://api.alldebrid.com/v4/pin/check?agent=Oficina&check=%s&pin=%s", chk, ucode);
        int rc = http_get_text(url, NULL, resp, 16384, &status);
        char key[256] = "";
        if (rc == 0 && status == 200 &&
            json_get_bool(resp, "activated", false) &&
            json_get_string(resp, "apikey", key, sizeof(key)) == 0 && key[0]) {
            pthread_mutex_lock(&g_mutex);
            strncpy(g_debrid.alldebrid_key, key, sizeof(g_debrid.alldebrid_key) - 1);
            strcpy(g_debrid.active_provider, "alldebrid");
            debrid_save();
            memset(&g_deb_auth, 0, sizeof(g_deb_auth));
            pthread_mutex_unlock(&g_mutex);
            log_msg("debrid", "AllDebrid connected via QR PIN login");
            snprintf(out_json, out_sz, "{\"state\":\"connected\",\"provider\":\"alldebrid\"}");
            free(resp); free(url); free(body);
            return 0;
        }
        snprintf(out_json, out_sz, "{\"state\":\"pending\",\"provider\":\"alldebrid\"}");
        free(resp); free(url); free(body);
        return 0;
    }

    free(resp); free(url); free(body);
    snprintf(out_json, out_sz, "{\"state\":\"idle\"}");
    return 0;
}
