#include "common.h"
#include "web_ui.h"

#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

static void send_all(int fd, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, data + sent, len - sent, 0);
        if (n <= 0) break;
        sent += (size_t)n;
    }
}

static void send_resp(int fd, int status, const char *txt, const char *ctype, const char *body, size_t blen) {
    char hdr[512];
    int hl = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nAccess-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\nConnection: close\r\n\r\n",
        status, txt, ctype, blen);
    send_all(fd, hdr, (size_t)hl);
    if (body && blen > 0) send_all(fd, body, blen);
}

static void send_json(int fd, int status, const char *json) {
    send_resp(fd, status, status == 200 ? "OK" : "Error", "application/json; charset=utf-8", json, strlen(json));
}

static bool query_param(const char *query, const char *key, char *out, size_t out_sz) {
    out[0] = '\0';
    if (!query || !key) return false;
    size_t kl = strlen(key);
    const char *p = query;
    while (*p) {
        if (strncmp(p, key, kl) == 0 && p[kl] == '=') {
            const char *v = p + kl + 1;
            char enc[MAX_PATH_LEN]; size_t i = 0;
            while (*v && *v != '&' && i + 1 < sizeof(enc)) enc[i++] = *v++;
            enc[i] = '\0';
            url_decode(out, enc, out_sz);
            return true;
        }
        p = strchr(p, '&');
        if (!p) break;
        p++;
    }
    return false;
}

static void handle_get_status(int fd) {
    size_t cap = 131072;
    char *buf = (char *)malloc(cap);
    char *pkg_json = (char *)malloc(16384);
    char *sv_json = (char *)malloc(4096);
    char *entry = (char *)malloc(8192);
    char *u = (char *)malloc(MAX_URL_LEN * 2);
    char *d = (char *)malloc(MAX_PATH_LEN * 2);
    char *nm = (char *)malloc(MAX_NAME_LEN * 2);
    char *err = (char *)malloc(MAX_ERR_LEN * 2);
    if (!buf || !pkg_json || !sv_json || !entry || !u || !d || !nm || !err) {
        free(buf); free(pkg_json); free(sv_json); free(entry); free(u); free(d); free(nm); free(err);
        send_json(fd, 500, "{\"error\":\"oom\"}");
        return;
    }

    DiskInfo disks[MAX_DISKS];
    int ndisks = disks_scan(disks, MAX_DISKS);
    char resolved_dl[MAX_PATH_LEN];
    disks_resolve_dl_dir(resolved_dl, sizeof(resolved_dl));
    char deb_pend[4096];
    debrid_pending_json(deb_pend, sizeof(deb_pend));

    /* Detect USB port swap or missing target disk so user never downloads to the wrong place silently */
    char dl_warn[256] = "";
    char dl_warn_kind[16] = "";
    if (g_settings.dl_usb_id[0]) {
        char found[64] = "";
        if (!disks_find_by_marker(OFICINA_DL_MARKER, g_settings.dl_usb_id, found, sizeof(found))) {
            snprintf(dl_warn, sizeof(dl_warn),
                     "SSD vinculado para Downloads nao encontrado. Conecte o disco ou escolha outro destino antes de baixar (evita gravar no SSD interno por engano).");
            strcpy(dl_warn_kind, "warn");
        } else if (is_usb_path(g_settings.default_dir) && strncmp(g_settings.default_dir, found, strlen(found)) != 0) {
            snprintf(dl_warn, sizeof(dl_warn),
                     "O SSD de Downloads mudou de porta USB e foi ajustado automaticamente para %s/%s.",
                     found, g_settings.dl_subpath[0] ? g_settings.dl_subpath : "homebrew");
            strcpy(dl_warn_kind, "info");
        }
    } else if (is_usb_path(resolved_dl)) {
        char root[32] = "";
        const char *s1 = strchr(resolved_dl + 1, '/');
        const char *s2 = s1 ? strchr(s1 + 1, '/') : NULL;
        size_t rlen = s2 ? (size_t)(s2 - resolved_dl) : strlen(resolved_dl);
        if (rlen >= sizeof(root)) rlen = sizeof(root) - 1;
        memcpy(root, resolved_dl, rlen); root[rlen] = '\0';
        bool mounted = false; int64_t fbytes = 0;
        for (int i = 0; i < ndisks; i++) {
            if (strcmp(disks[i].path, root) == 0) { mounted = true; fbytes = disks[i].free_bytes; break; }
        }
        if (!mounted) {
            snprintf(dl_warn, sizeof(dl_warn),
                     "Pasta padrao %s nao encontrada (a porta USB pode ter mudado ao reiniciar). Selecione e vincule o SSD na aba Inicio.",
                     resolved_dl);
            strcpy(dl_warn_kind, "warn");
        } else if (fbytes < 1024LL * 1024LL * 1024LL) {
            snprintf(dl_warn, sizeof(dl_warn),
                     "O disco %s tem menos de 1 GB livre (a porta USB pode ter trocado ao reiniciar). Confirme o destino antes de baixar.",
                     root);
            strcpy(dl_warn_kind, "warn");
        }
    }
    pkg_status_json(pkg_json, 16384);
    saves_status_json(sv_json, 4096);

    pthread_mutex_lock(&g_mutex);
    char dl_esc[MAX_PATH_LEN * 2], rd_esc[MAX_PATH_LEN * 2], l_esc[32], sub_esc[256], w_esc[512];
    json_escape(dl_esc, sizeof(dl_esc), g_settings.default_dir);
    json_escape(rd_esc, sizeof(rd_esc), resolved_dl);
    json_escape(l_esc, sizeof(l_esc), g_settings.lang);
    json_escape(sub_esc, sizeof(sub_esc), g_settings.dl_subpath);
    json_escape(w_esc, sizeof(w_esc), dl_warn);

    size_t pos = (size_t)snprintf(buf, cap,
        "{\"name\":\"" OFICINA_NAME "\",\"version\":\"" OFICINA_VERSION "\","
        "\"ip\":\"%s\",\"port\":%d,\"active_id\":%d,"
        "\"catch_active\":%s,\"catch_status\":\"%s\","
        "\"resolved_dl_dir\":\"%s\",\"dl_disk_warning\":\"%s\",\"dl_disk_warning_kind\":\"%s\",\"debrid_pending\":%s,"
        "\"settings\":{\"lang\":\"%s\",\"default_dir\":\"%s\",\"dl_usb_id\":\"%s\",\"dl_subpath\":\"%s\","
        "\"default_conns_internal\":%d,\"default_conns_usb\":%d,"
        "\"default_insecure\":%s,\"auto_resume_on_start\":%s,"
        "\"notify_toast\":%s,\"quiet_notifications\":%s,\"prioritize_saves_usb\":%s},"
        "\"storage\":[",
        g_local_ip, OFICINA_PORT, (int)g_active_dl_id,
        catch_is_active() ? "true" : "false", catch_status_str(),
        rd_esc, w_esc, dl_warn_kind, deb_pend, l_esc, dl_esc, g_settings.dl_usb_id, sub_esc,
        g_settings.default_conns_internal, g_settings.default_conns_usb,
        g_settings.default_insecure ? "true" : "false",
        g_settings.auto_resume_on_start ? "true" : "false",
        g_settings.notify_toast ? "true" : "false",
        g_settings.quiet_notifications ? "true" : "false",
        g_settings.prioritize_saves_usb ? "true" : "false");

    for (int i = 0; i < ndisks; i++) {
        pos += (size_t)snprintf(buf + pos, cap - pos,
            "%s{\"path\":\"%s\",\"usb\":%s,\"total\":%lld,\"free\":%lld,\"save_id\":\"%s\",\"dl_id\":\"%s\"}",
            i > 0 ? "," : "", disks[i].path, disks[i].is_usb ? "true" : "false",
            (long long)disks[i].total, (long long)disks[i].free_bytes,
            disks[i].save_id, disks[i].dl_id);
    }

    pos += (size_t)snprintf(buf + pos, cap - pos, "],\"downloads\":[");
    for (int i = 0; i < g_item_count; i++) {
        DownloadItem *it = &g_items[i];
        json_escape(u, MAX_URL_LEN * 2, it->url);
        json_escape(d, MAX_PATH_LEN * 2, it->dir);
        json_escape(nm, MAX_NAME_LEN * 2, it->name);
        json_escape(err, MAX_ERR_LEN * 2, it->error);
        char full_chk[MAX_PATH_LEN + MAX_NAME_LEN + 8];
        snprintf(full_chk, sizeof(full_chk), "%s/%s", it->dir, it->name);
        bool fexists = (it->state == DL_STATE_DONE && access(full_chk, F_OK) == 0);
        int el = snprintf(entry, 8192,
            "%s{\"id\":%d,\"url\":\"%s\",\"dir\":\"%s\",\"name\":\"%s\",\"error\":\"%s\","
            "\"state\":\"%s\",\"is_usb\":%s,\"accept_ranges\":%s,"
            "\"auto_install\":%s,\"delete_after_install\":%s,"
            "\"conns\":%d,\"active_conns\":%d,\"total_size\":%lld,\"downloaded\":%lld,"
            "\"speed_bps\":%.1f,\"is_pkg\":%s,\"file_exists\":%s}",
            i > 0 ? "," : "", it->id, u, d, nm, err, state_to_str(it->state),
            it->is_usb ? "true" : "false", it->accept_ranges ? "true" : "false",
            it->auto_install ? "true" : "false", it->delete_after_install ? "true" : "false",
            it->requested_conns, it->active_conns,
            (long long)it->total_size, (long long)it->downloaded, it->speed_bps,
            ends_with_ci(it->name, ".pkg") ? "true" : "false",
            fexists ? "true" : "false");
        if (el > 0 && pos + (size_t)el + 256 < cap) { memcpy(buf + pos, entry, (size_t)el); pos += (size_t)el; }
    }

    pos += (size_t)snprintf(buf + pos, cap - pos, "],\"history\":[");
    int hstart = (g_history_count > 30) ? (g_history_count - 30) : 0;
    bool hf = true;
    for (int i = g_history_count - 1; i >= hstart; i--) {
        json_escape(nm, MAX_NAME_LEN * 2, g_history[i].name);
        json_escape(d, MAX_PATH_LEN * 2, g_history[i].dir);
        int el = snprintf(entry, 8192,
            "%s{\"name\":\"%s\",\"dir\":\"%s\",\"size\":%lld,\"finished_at\":%lld,\"installed\":%s}",
            hf ? "" : ",", nm, d, (long long)g_history[i].size,
            (long long)g_history[i].finished_at, g_history[i].installed ? "true" : "false");
        hf = false;
        if (el > 0 && pos + (size_t)el + 256 < cap) { memcpy(buf + pos, entry, (size_t)el); pos += (size_t)el; }
    }
    pthread_mutex_unlock(&g_mutex);

    pos += (size_t)snprintf(buf + pos, cap - pos, "],\"pkg_jobs\":%s,\"saves\":%s}", pkg_json, sv_json);
    send_resp(fd, 200, "OK", "application/json; charset=utf-8", buf, pos);
    free(buf); free(pkg_json); free(sv_json); free(entry); free(u); free(d); free(nm); free(err);
}

static void handle_get_files(int fd, const char *query) {
    char dir[MAX_PATH_LEN] = "/data";
    query_param(query, "dir", dir, sizeof(dir));
    if (dir[0] != '/') strcpy(dir, "/data");
    DIR *dp = opendir(dir);
    if (!dp) { send_json(fd, 404, "{\"error\":\"Pasta nao encontrada\"}"); return; }

    size_t cap = 65536;
    char *buf = (char *)malloc(cap);
    if (!buf) { closedir(dp); send_json(fd, 500, "{\"error\":\"oom\"}"); return; }
    char desc[MAX_PATH_LEN * 2]; json_escape(desc, sizeof(desc), dir);
    size_t pos = (size_t)snprintf(buf, cap, "{\"dir\":\"%s\",\"entries\":[", desc);
    bool first = true;
    struct dirent *ent;
    while ((ent = readdir(dp)) != NULL) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        char full[MAX_PATH_LEN + MAX_NAME_LEN + 8];
        snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name);
        struct stat st; if (stat(full, &st) != 0) continue;
        char nesc[MAX_NAME_LEN * 2]; json_escape(nesc, sizeof(nesc), ent->d_name);
        char item[1024];
        int il = snprintf(item, sizeof(item),
            "%s{\"name\":\"%s\",\"is_dir\":%s,\"size\":%lld,\"is_pkg\":%s,\"is_temp\":%s}",
            first ? "" : ",", nesc, S_ISDIR(st.st_mode) ? "true" : "false", (long long)st.st_size,
            ends_with_ci(ent->d_name, ".pkg") ? "true" : "false",
            ends_with_ci(ent->d_name, ".oficpart") ? "true" : "false");
        first = false;
        if (pos + (size_t)il + 32 >= cap) {
            cap *= 2; char *nb = (char *)realloc(buf, cap);
            if (!nb) break;
            buf = nb;
        }
        memcpy(buf + pos, item, (size_t)il); pos += (size_t)il;
    }
    closedir(dp);
    pos += (size_t)snprintf(buf + pos, cap - pos, "]}");
    send_resp(fd, 200, "OK", "application/json; charset=utf-8", buf, pos);
    free(buf);
}

static void handle_post_download(int fd, const char *body) {
    char url[MAX_URL_LEN] = "", dir[MAX_PATH_LEN] = "", name[MAX_NAME_LEN] = "";
    char referer[MAX_REFERER_LEN] = "", provider[32] = "";
    if (json_get_string(body, "url", url, sizeof(url)) != 0 || !url[0]) {
        send_json(fd, 400, "{\"error\":\"Informe uma URL valida.\"}");
        return;
    }
    json_get_string(body, "dir", dir, sizeof(dir));
    json_get_string(body, "name", name, sizeof(name));
    json_get_string(body, "referer", referer, sizeof(referer));
    json_get_string(body, "debrid_provider", provider, sizeof(provider));
    int conns = json_get_int(body, "conns", 0);
    bool insecure = json_get_bool(body, "insecure", g_settings.default_insecure);
    bool use_debrid = json_get_bool(body, "use_debrid", false);
    bool only_cached = json_get_bool(body, "only_if_cached", false);
    bool auto_inst = json_get_bool(body, "auto_install", false);
    bool del_after = json_get_bool(body, "delete_after_install", false);

    if (use_debrid && debrid_has_key_for(provider)) {
        char out_url[MAX_URL_LEN] = "", out_name[MAX_NAME_LEN] = "", out_err[MAX_ERR_LEN] = "";
        bool queued_watch = false;
        if (debrid_unrestrict_ex(provider, url, only_cached, dir, name, conns, insecure, auto_inst, del_after,
                                 out_url, sizeof(out_url), out_name, sizeof(out_name),
                                 &queued_watch, out_err, sizeof(out_err)) != 0) {
            char eesc[MAX_ERR_LEN * 2], resp[1024];
            json_escape(eesc, sizeof(eesc), out_err[0] ? out_err : "Falha no Debrid.");
            snprintf(resp, sizeof(resp), "{\"error\":\"%s\",\"code\":\"debrid_failed\"}", eesc);
            send_json(fd, 400, resp);
            return;
        }
        if (queued_watch) {
            send_json(fd, 200, "{\"ok\":true,\"queued_debrid\":true,\"message\":\"Acompanhando na nuvem do TorBox — o download iniciara automaticamente ao finalizar.\"}");
            return;
        }
        strncpy(url, out_url, sizeof(url) - 1);
        if (!name[0] && out_name[0]) strncpy(name, out_name, sizeof(name) - 1);
    }

    int id = dl_add(url, dir, name, referer, conns, insecure, auto_inst, del_after);
    if (id < 0) { send_json(fd, 400, "{\"error\":\"URL invalida ou fila cheia.\"}"); return; }
    char resp[64]; snprintf(resp, sizeof(resp), "{\"ok\":true,\"id\":%d}", id);
    send_json(fd, 200, resp);
}

static void handle_client(int fd) {
    struct timeval tv = { .tv_sec = 10, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    char *req = (char *)malloc(32768);
    if (!req) { close(fd); return; }
    ssize_t total = 0; char *hdr_end = NULL;
    while (total < 32767) {
        ssize_t n = recv(fd, req + total, (size_t)(32767 - total), 0);
        if (n <= 0) break;
        total += n; req[total] = '\0';
        hdr_end = strstr(req, "\r\n\r\n");
        if (hdr_end) break;
    }
    if (!hdr_end) { free(req); close(fd); return; }

    size_t content_length = 0;
    char *cl = strcasestr(req, "\r\nContent-Length:");
    if (cl) content_length = (size_t)strtoul(cl + 17, NULL, 10);
    char *body = hdr_end + 4;
    size_t got = (size_t)(total - (body - req));
    while (got < content_length && total < 32767) {
        ssize_t n = recv(fd, req + total, (size_t)(32767 - total), 0);
        if (n <= 0) break;
        total += n; got += (size_t)n; req[total] = '\0';
    }

    char method[16] = "", target[1024] = "";
    sscanf(req, "%15s %1023s", method, target);
    char *query = strchr(target, '?');
    if (query) { *query = '\0'; query++; }

    if (strcmp(method, "OPTIONS") == 0) {
        send_resp(fd, 200, "OK", "text/plain", "", 0);
    } else if (strcmp(method, "GET") == 0 && (strcmp(target, "/") == 0 || strcmp(target, "/index.html") == 0)) {
        send_resp(fd, 200, "OK", "text/html; charset=utf-8", WEB_UI_HTML, WEB_UI_HTML_LEN);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/status") == 0) {
        handle_get_status(fd);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/logs") == 0) {
        char filter[32] = "all"; query_param(query, "filter", filter, sizeof(filter));
        char *lbuf = (char *)malloc(65536);
        if (lbuf) { logs_copy_filtered(filter, lbuf, 65536); send_resp(fd, 200, "OK", "text/plain; charset=utf-8", lbuf, strlen(lbuf)); free(lbuf); }
        else send_json(fd, 500, "{\"error\":\"oom\"}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/logs/clear") == 0) {
        logs_clear(); send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/files") == 0) {
        handle_get_files(fd, query);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/files/delete") == 0) {
        char path[MAX_PATH_LEN + MAX_NAME_LEN] = "";
        json_get_string(body, "path", path, sizeof(path));
        if (!path[0] || (!ends_with_ci(path, ".pkg") && !ends_with_ci(path, ".oficpart"))) {
            send_json(fd, 400, "{\"error\":\"Apenas .pkg ou .oficpart podem ser removidos por aqui.\"}");
        } else if (unlink(path) != 0) {
            send_json(fd, 400, "{\"error\":\"Falha ao remover arquivo.\"}");
        } else {
            log_msg("sys", "deleted file: %s", path);
            send_json(fd, 200, "{\"ok\":true}");
        }
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/downloads") == 0) {
        handle_post_download(fd, body);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/downloads/clear-done") == 0) {
        int ids[MAX_DOWNLOADS], nc = 0;
        pthread_mutex_lock(&g_mutex);
        for (int i = 0; i < g_item_count; i++) {
            if (g_items[i].state == DL_STATE_DONE || g_items[i].state == DL_STATE_CANCELLED) ids[nc++] = g_items[i].id;
        }
        pthread_mutex_unlock(&g_mutex);
        for (int i = 0; i < nc; i++) dl_delete(ids[i], false);
        send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/history/clear") == 0) {
        pthread_mutex_lock(&g_mutex);
        g_history_count = 0;
        history_save_locked();
        pthread_mutex_unlock(&g_mutex);
        send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/debrid/pending/cancel") == 0) {
        debrid_pending_cancel(json_get_int(body, "id", 0));
        send_json(fd, 200, "{\"ok\":true}");
    } else if (strncmp(target, "/api/downloads/", 15) == 0) {
        int id = atoi(target + 15);
        const char *sub = strchr(target + 15, '/');
        if (strcmp(method, "POST") == 0 && sub && strcmp(sub, "/pause") == 0) { dl_pause(id); send_json(fd, 200, "{\"ok\":true}"); }
        else if (strcmp(method, "POST") == 0 && sub && (strcmp(sub, "/resume") == 0 || strcmp(sub, "/retry") == 0)) { dl_resume(id); send_json(fd, 200, "{\"ok\":true}"); }
        else if (strcmp(method, "POST") == 0 && sub && strcmp(sub, "/url") == 0) {
            char nu[MAX_URL_LEN] = "";
            if (json_get_string(body, "url", nu, sizeof(nu)) != 0 || dl_replace_url(id, nu) != 0) send_json(fd, 400, "{\"error\":\"URL invalida.\"}");
            else send_json(fd, 200, "{\"ok\":true}");
        } else if (strcmp(method, "DELETE") == 0 && !sub) {
            char df[16] = ""; query_param(query, "delete_file", df, sizeof(df));
            dl_delete(id, strcmp(df, "1") == 0 || strcmp(df, "true") == 0);
            send_json(fd, 200, "{\"ok\":true}");
        } else send_json(fd, 404, "{\"error\":\"Endpoint nao encontrado\"}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/pkg/install") == 0) {
        char path[MAX_PATH_LEN + MAX_NAME_LEN] = "", err[MAX_ERR_LEN] = "";
        json_get_string(body, "path", path, sizeof(path));
        bool del = json_get_bool(body, "delete_after", false);
        int jid = pkg_enqueue(path, del, err, sizeof(err));
        if (jid < 0) {
            char eesc[MAX_ERR_LEN * 2], resp[768];
            json_escape(eesc, sizeof(eesc), err);
            snprintf(resp, sizeof(resp), "{\"error\":\"%s\"}", eesc);
            send_json(fd, 400, resp);
        } else {
            char resp[64]; snprintf(resp, sizeof(resp), "{\"ok\":true,\"id\":%d}", jid);
            send_json(fd, 200, resp);
        }
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/pkg/clear") == 0) {
        pkg_clear_finished(); send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/pkg/cancel") == 0) {
        int jid = json_get_int(body, "id", 0);
        if (jid > 0 && pkg_cancel(jid) == 0) send_json(fd, 200, "{\"ok\":true}");
        else send_json(fd, 404, "{\"error\":\"Tarefa nao encontrada.\"}");
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/saves/list") == 0) {
        char *buf = (char *)malloc(131072);
        if (buf) { saves_list_json(buf, 131072); send_resp(fd, 200, "OK", "application/json; charset=utf-8", buf, strlen(buf)); free(buf); }
        else send_json(fd, 500, "{\"error\":\"oom\"}");
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/saves/config") == 0) {
        char buf[1024]; saves_config_json(buf, sizeof(buf)); send_json(fd, 200, buf);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/saves/config") == 0) {
        char err[256] = ""; saves_update_config(body, err, sizeof(err)); send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/saves/bind") == 0) {
        char usb[64] = "", err[256] = "";
        json_get_string(body, "usb_root", usb, sizeof(usb));
        if (saves_bind_usb(usb, err, sizeof(err)) != 0) {
            char eesc[512], resp[640]; json_escape(eesc, sizeof(eesc), err);
            snprintf(resp, sizeof(resp), "{\"error\":\"%s\"}", eesc); send_json(fd, 400, resp);
        } else send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/saves/pause") == 0) {
        saves_set_paused(true); send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/saves/resume") == 0) {
        saves_set_paused(false); saves_wake(); send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/saves/now") == 0) {
        saves_set_paused(false); saves_wake(); send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/saves/restore") == 0) {
        char err[256] = "";
        if (saves_submit_restore(body, err, sizeof(err)) != 0) {
            char eesc[512], resp[640]; json_escape(eesc, sizeof(eesc), err);
            snprintf(resp, sizeof(resp), "{\"error\":\"%s\"}", eesc); send_json(fd, 400, resp);
        } else send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/saves/zip") == 0) {
        char ps[8] = "ps5", uid[32] = "", title[16] = "", save[200] = "", src[160] = "";
        query_param(query, "ps", ps, sizeof(ps));
        query_param(query, "uid", uid, sizeof(uid));
        query_param(query, "title", title, sizeof(title));
        query_param(query, "save", save, sizeof(save));
        query_param(query, "source", src, sizeof(src));
        if (saves_stream_zip(fd, ps, uid, title, save, src) != 0) send_json(fd, 404, "{\"error\":\"Save nao encontrado.\"}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/disks/bind-downloads") == 0) {
        char usb[64] = "", sub[128] = "homebrew", id[40] = "";
        json_get_string(body, "usb_root", usb, sizeof(usb));
        json_get_string(body, "subpath", sub, sizeof(sub));
        if (disks_bind_marker(usb, OFICINA_DL_MARKER, id, sizeof(id)) != 0) {
            send_json(fd, 400, "{\"error\":\"Falha ao vincular disco de downloads.\"}");
        } else {
            pthread_mutex_lock(&g_mutex);
            snprintf(g_settings.dl_usb_id, sizeof(g_settings.dl_usb_id), "%s", id);
            snprintf(g_settings.dl_subpath, sizeof(g_settings.dl_subpath), "%s", sub[0] ? sub : "homebrew");
            snprintf(g_settings.default_dir, sizeof(g_settings.default_dir), "%s/%s", usb, g_settings.dl_subpath);
            settings_save_locked();
            pthread_mutex_unlock(&g_mutex);
            log_msg("sys", "bound downloads USB %s/%s (id=%.8s...)", usb, g_settings.dl_subpath, id);
            send_json(fd, 200, "{\"ok\":true}");
        }
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/debrid") == 0) {
        char buf[256];
        pthread_mutex_lock(&g_mutex);
        snprintf(buf, sizeof(buf),
            "{\"active_provider\":\"%s\",\"has_torbox\":%s,\"has_realdebrid\":%s,\"has_alldebrid\":%s,\"has_premiumize\":%s}",
            g_debrid.active_provider,
            g_debrid.torbox_key[0] ? "true" : "false",
            g_debrid.realdebrid_key[0] ? "true" : "false",
            g_debrid.alldebrid_key[0] ? "true" : "false",
            g_debrid.premiumize_key[0] ? "true" : "false");
        pthread_mutex_unlock(&g_mutex);
        send_json(fd, 200, buf);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/debrid") == 0) {
        char val[256];
        pthread_mutex_lock(&g_mutex);
        if (json_get_string(body, "active_provider", val, sizeof(val)) == 0 && val[0]) strncpy(g_debrid.active_provider, val, sizeof(g_debrid.active_provider) - 1);
        if (json_get_string(body, "torbox_key", val, sizeof(val)) == 0) strncpy(g_debrid.torbox_key, val, sizeof(g_debrid.torbox_key) - 1);
        if (json_get_string(body, "realdebrid_key", val, sizeof(val)) == 0) strncpy(g_debrid.realdebrid_key, val, sizeof(g_debrid.realdebrid_key) - 1);
        if (json_get_string(body, "alldebrid_key", val, sizeof(val)) == 0) strncpy(g_debrid.alldebrid_key, val, sizeof(g_debrid.alldebrid_key) - 1);
        if (json_get_string(body, "premiumize_key", val, sizeof(val)) == 0) strncpy(g_debrid.premiumize_key, val, sizeof(g_debrid.premiumize_key) - 1);
        debrid_save();
        pthread_mutex_unlock(&g_mutex);
        send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/debrid/auth/start") == 0) {
        char prov[32] = "", resp[1536] = "";
        json_get_string(body, "provider", prov, sizeof(prov));
        int rc = debrid_auth_start(prov, resp, sizeof(resp));
        send_json(fd, rc == 0 ? 200 : 400, resp);
    } else if (strcmp(method, "GET") == 0 && strcmp(target, "/api/debrid/auth/poll") == 0) {
        char resp[512] = "";
        debrid_auth_poll(resp, sizeof(resp));
        send_json(fd, 200, resp);
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/debrid/auth/cancel") == 0) {
        debrid_auth_cancel();
        send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/debrid/download") == 0) {
        char provider[32] = "", link[MAX_URL_LEN] = "", dir[MAX_PATH_LEN] = "";
        char out_url[MAX_URL_LEN] = "", out_name[MAX_NAME_LEN] = "", out_err[MAX_ERR_LEN] = "";
        json_get_string(body, "provider", provider, sizeof(provider));
        json_get_string(body, "link", link, sizeof(link));
        json_get_string(body, "dir", dir, sizeof(dir));
        int conns = json_get_int(body, "conns", 0);
        if (debrid_unrestrict(provider, link, out_url, sizeof(out_url), out_name, sizeof(out_name), out_err, sizeof(out_err)) != 0) {
            char eesc[MAX_ERR_LEN * 2], resp[1024];
            json_escape(eesc, sizeof(eesc), out_err);
            snprintf(resp, sizeof(resp), "{\"error\":\"%s\",\"code\":\"debrid_failed\"}", eesc);
            send_json(fd, 400, resp);
        } else {
            int id = dl_add(out_url, dir, out_name, "", conns, true, false, false);
            char resp[64]; snprintf(resp, sizeof(resp), "{\"ok\":true,\"id\":%d}", id);
            send_json(fd, 200, resp);
        }
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/settings") == 0) {
        pthread_mutex_lock(&g_mutex);
        char s[MAX_PATH_LEN];
        if (json_get_string(body, "lang", s, sizeof(s)) == 0 && s[0]) strncpy(g_settings.lang, s, sizeof(g_settings.lang) - 1);
        if (json_get_string(body, "default_dir", s, sizeof(s)) == 0 && s[0]) {
            strncpy(g_settings.default_dir, s, sizeof(g_settings.default_dir) - 1);
            if (!is_usb_path(s)) g_settings.dl_usb_id[0] = '\0';
        }
        if (json_get_bool(body, "clear_dl_usb", false)) g_settings.dl_usb_id[0] = '\0';
        int ci = json_get_int(body, "default_conns_internal", g_settings.default_conns_internal);
        int cu = json_get_int(body, "default_conns_usb", g_settings.default_conns_usb);
        g_settings.default_conns_internal = (ci < 1) ? 1 : (ci > MAX_CONNS ? MAX_CONNS : ci);
        g_settings.default_conns_usb = (cu < 1) ? 1 : (cu > MAX_CONNS ? MAX_CONNS : cu);
        g_settings.default_insecure = json_get_bool(body, "default_insecure", g_settings.default_insecure);
        g_settings.auto_resume_on_start = json_get_bool(body, "auto_resume_on_start", g_settings.auto_resume_on_start);
        g_settings.notify_toast = json_get_bool(body, "notify_toast", g_settings.notify_toast);
        g_settings.quiet_notifications = json_get_bool(body, "quiet_notifications", g_settings.quiet_notifications);
        g_settings.prioritize_saves_usb = json_get_bool(body, "prioritize_saves_usb", g_settings.prioritize_saves_usb);
        settings_save_locked();
        pthread_mutex_unlock(&g_mutex);
        send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/open-browser") == 0) {
        char url[MAX_URL_LEN] = "";
        if (json_get_string(body, "url", url, sizeof(url)) != 0 || ps5_open_browser_url(url) != 0) send_json(fd, 400, "{\"error\":\"Falha ao abrir navegador.\"}");
        else send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/catch/cancel") == 0) {
        catch_cancel(); send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/launcher/reinstall") == 0) {
        int rc = launcher_install_tile(true);
        send_json(fd, rc == 0 ? 200 : 500, rc == 0 ? "{\"ok\":true}" : "{\"error\":\"Falha ao reinstalar atalho.\"}");
    } else if (strcmp(method, "POST") == 0 && strcmp(target, "/api/shutdown") == 0) {
        send_json(fd, 200, "{\"ok\":true}"); g_running = 0;
    } else {
        send_json(fd, 404, "{\"error\":\"Nao encontrado\"}");
    }

    free(req);
    close(fd);
}

void *http_server_thread(void *arg) {
    (void)arg;
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) { log_msg("sys", "socket() failed: %d", errno); return NULL; }
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#ifdef SO_REUSEPORT
    setsockopt(srv, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt));
#endif
    struct sockaddr_in addr; memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET; addr.sin_addr.s_addr = INADDR_ANY; addr.sin_port = htons(OFICINA_PORT);
    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) { log_msg("sys", "bind(:%d) failed: %d", OFICINA_PORT, errno); close(srv); return NULL; }
    if (listen(srv, 16) < 0) { log_msg("sys", "listen() failed: %d", errno); close(srv); return NULL; }
    log_msg("sys", "Web UI listening on http://%s:%d", g_local_ip, OFICINA_PORT);

    while (g_running) {
        fd_set rfds; FD_ZERO(&rfds); FD_SET(srv, &rfds);
        struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
        if (select(srv + 1, &rfds, NULL, NULL, &tv) <= 0) continue;
        struct sockaddr_in cli; socklen_t clilen = sizeof(cli);
        int cfd = accept(srv, (struct sockaddr *)&cli, &clilen);
        if (cfd >= 0) handle_client(cfd);
    }
    close(srv);
    return NULL;
}
