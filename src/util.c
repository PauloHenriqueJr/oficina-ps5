#include "common.h"
#include "icon_png.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int sceNotificationSend(int user_id, bool is_logged, const char *payload);

#define LOG_RING_CAP  200
#define LOG_LINE_MAX  256

typedef struct {
    char tag[16];
    char line[LOG_LINE_MAX];
} LogEntry;

static pthread_mutex_t g_log_mtx = PTHREAD_MUTEX_INITIALIZER;
static LogEntry        g_log_ring[LOG_RING_CAP];
static int             g_log_head = 0;
static int             g_log_count = 0;

int64_t now_epoch_sec(void) {
    return (int64_t)time(NULL);
}

uint64_t now_mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

bool ends_with_ci(const char *s, const char *suffix) {
    if (!s || !suffix) return false;
    size_t sl = strlen(s), xl = strlen(suffix);
    if (sl < xl) return false;
    return strcasecmp(s + sl - xl, suffix) == 0;
}

void log_msg(const char *tag, const char *fmt, ...) {
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char full[640];
    int n = snprintf(full, sizeof(full), "[%02d:%02d:%02d] %-7s | %s\n",
                     tm.tm_hour, tm.tm_min, tm.tm_sec, tag ? tag : "sys", msg);

    pthread_mutex_lock(&g_log_mtx);
    strncpy(g_log_ring[g_log_head].tag, tag ? tag : "sys", sizeof(g_log_ring[0].tag) - 1);
    g_log_ring[g_log_head].tag[sizeof(g_log_ring[0].tag) - 1] = '\0';
    int cplen = (n > 0 && n < LOG_LINE_MAX) ? n : LOG_LINE_MAX - 1;
    memcpy(g_log_ring[g_log_head].line, full, (size_t)cplen);
    g_log_ring[g_log_head].line[cplen] = '\0';
    g_log_head = (g_log_head + 1) % LOG_RING_CAP;
    if (g_log_count < LOG_RING_CAP) g_log_count++;

    int fd = open(OFICINA_LOG_FILE, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd >= 0) {
        if (n > 0) write(fd, full, (size_t)n);
        fsync(fd);
        close(fd);
    }
    pthread_mutex_unlock(&g_log_mtx);
}

void logs_copy_filtered(const char *filter, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    size_t pos = 0;
    pthread_mutex_lock(&g_log_mtx);
    int start = (g_log_head - g_log_count + LOG_RING_CAP) % LOG_RING_CAP;
    for (int i = 0; i < g_log_count; i++) {
        const LogEntry *e = &g_log_ring[(start + i) % LOG_RING_CAP];
        bool keep = true;
        if (filter && filter[0] && strcmp(filter, "all") != 0) {
            if (strcmp(filter, "errors") == 0) {
                keep = (strcasestr(e->line, "ERR") != NULL || strcasestr(e->line, "FAIL") != NULL ||
                        strcasestr(e->line, "WARN") != NULL || strcasestr(e->line, "FALH") != NULL);
            } else if (strcmp(filter, "dl") == 0) {
                keep = (strcmp(e->tag, "dl") == 0 || strcmp(e->tag, "probe") == 0 ||
                        strcmp(e->tag, "http") == 0 || strcmp(e->tag, "catch") == 0 ||
                        strcmp(e->tag, "debrid") == 0 || strcmp(e->tag, "queue") == 0 ||
                        strcmp(e->tag, "worker") == 0);
            } else {
                keep = (strcasecmp(e->tag, filter) == 0);
            }
        }
        if (!keep) continue;
        size_t ll = strlen(e->line);
        if (pos + ll + 1 >= out_sz) break;
        memcpy(out + pos, e->line, ll);
        pos += ll;
        out[pos] = '\0';
    }
    pthread_mutex_unlock(&g_log_mtx);
}

void logs_clear(void) {
    pthread_mutex_lock(&g_log_mtx);
    g_log_head = 0;
    g_log_count = 0;
    int fd = open(OFICINA_LOG_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) close(fd);
    pthread_mutex_unlock(&g_log_mtx);
}

void ensure_dir_recursive(const char *path) {
    if (!path || !path[0]) return;
    char tmp[MAX_PATH_LEN];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0777);
            *p = '/';
        }
    }
    mkdir(tmp, 0777);
}

int write_file_atomic(const char *path, const char *data, size_t len) {
    char tmp[MAX_PATH_LEN + 16];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return -1;
    size_t w = 0;
    while (w < len) {
        ssize_t n = write(fd, data + w, len - w);
        if (n <= 0) {
            close(fd);
            unlink(tmp);
            return -1;
        }
        w += (size_t)n;
    }
    fsync(fd);
    close(fd);
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

char *read_file_alloc(const char *path, size_t *out_len) {
    if (out_len) *out_len = 0;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 0 || st.st_size > 16 * 1024 * 1024) {
        close(fd);
        return NULL;
    }
    size_t sz = (size_t)st.st_size;
    char *buf = (char *)malloc(sz + 1);
    if (!buf) {
        close(fd);
        return NULL;
    }
    size_t r = 0;
    while (r < sz) {
        ssize_t n = read(fd, buf + r, sz - r);
        if (n <= 0) break;
        r += (size_t)n;
    }
    close(fd);
    buf[r] = '\0';
    if (out_len) *out_len = r;
    return buf;
}

bool is_usb_path(const char *path) {
    if (!path) return false;
    return strncmp(path, "/mnt/usb", 8) == 0 ||
           strncmp(path, "/mnt/ext", 8) == 0 ||
           strncmp(path, "/usb", 4) == 0;
}

int get_disk_space(const char *path, int64_t *total_bytes, int64_t *free_bytes) {
    struct statfs sf;
    if (statfs(path, &sf) != 0) return -1;
    if (total_bytes) *total_bytes = (int64_t)sf.f_blocks * (int64_t)sf.f_bsize;
    if (free_bytes)  *free_bytes  = (int64_t)sf.f_bavail * (int64_t)sf.f_bsize;
    return 0;
}

void sanitize_filename(char *name) {
    if (!name) return;
    size_t o = 0;
    for (size_t i = 0; name[i] && o < MAX_NAME_LEN - 1; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 0x20 || strchr("/\\:*?\"<>|", (char)c)) name[o++] = '_';
        else name[o++] = (char)c;
    }
    while (o > 0 && (name[o - 1] == ' ' || name[o - 1] == '.')) o--;
    name[o] = '\0';
    if (!name[0] || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        strcpy(name, "download.bin");
    }
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void url_decode(char *dst, const char *src, size_t dst_sz) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < dst_sz; i++) {
        if (src[i] == '%' && src[i + 1] && src[i + 2]) {
            int a = hex_val(src[i + 1]), b = hex_val(src[i + 2]);
            if (a >= 0 && b >= 0) {
                dst[j++] = (char)((a << 4) | b);
                i += 2;
                continue;
            }
        }
        dst[j++] = src[i];
    }
    dst[j] = '\0';
}

void extract_filename_from_url(const char *url, char *out, size_t out_sz) {
    out[0] = '\0';
    if (!url) return;
    const char *end = url + strcspn(url, "?#");
    const char *slash = NULL;
    for (const char *p = url; p < end; p++) {
        if (*p == '/') slash = p;
    }
    if (!slash || slash + 1 >= end) return;
    char raw[MAX_NAME_LEN];
    size_t len = (size_t)(end - (slash + 1));
    if (len >= sizeof(raw)) len = sizeof(raw) - 1;
    memcpy(raw, slash + 1, len);
    raw[len] = '\0';
    url_decode(out, raw, out_sz);
    sanitize_filename(out);
}

void extract_filename_from_cd(const char *header_val, char *out, size_t out_sz) {
    out[0] = '\0';
    if (!header_val) return;
    const char *p = strcasestr(header_val, "filename*=");
    if (p) {
        p += 10;
        const char *q = strchr(p, '\'');
        if (q) {
            q = strchr(q + 1, '\'');
            if (q) p = q + 1;
        }
        char raw[MAX_NAME_LEN];
        size_t i = 0;
        while (*p && *p != ';' && i + 1 < sizeof(raw)) raw[i++] = *p++;
        raw[i] = '\0';
        url_decode(out, raw, out_sz);
        sanitize_filename(out);
        return;
    }
    p = strcasestr(header_val, "filename=");
    if (!p) return;
    p += 9;
    if (*p == '"') {
        p++;
        size_t i = 0;
        while (*p && *p != '"' && i + 1 < out_sz) out[i++] = *p++;
        out[i] = '\0';
    } else {
        size_t i = 0;
        while (*p && *p != ';' && *p != '\r' && *p != '\n' && i + 1 < out_sz) out[i++] = *p++;
        out[i] = '\0';
    }
    sanitize_filename(out);
}

void json_escape(char *dst, size_t dst_sz, const char *src) {
    static const char hex[] = "0123456789abcdef";
    size_t j = 0;
    if (!dst || dst_sz == 0) return;
    for (const unsigned char *p = (const unsigned char *)(src ? src : ""); *p && j + 7 < dst_sz; p++) {
        if (*p == '"') { dst[j++] = '\\'; dst[j++] = '"'; }
        else if (*p == '\\') { dst[j++] = '\\'; dst[j++] = '\\'; }
        else if (*p == '\n') { dst[j++] = '\\'; dst[j++] = 'n'; }
        else if (*p == '\r') { dst[j++] = '\\'; dst[j++] = 'r'; }
        else if (*p == '\t') { dst[j++] = '\\'; dst[j++] = 't'; }
        else if (*p < 0x20) {
            dst[j++] = '\\'; dst[j++] = 'u'; dst[j++] = '0'; dst[j++] = '0';
            dst[j++] = hex[*p >> 4]; dst[j++] = hex[*p & 15];
        } else {
            dst[j++] = (char)*p;
        }
    }
    dst[j] = '\0';
}

static const char *json_find_value(const char *json, const char *key) {
    if (!json || !key) return NULL;
    char pat[128];
    int pl = snprintf(pat, sizeof(pat), "\"%s\"", key);
    if (pl <= 0) return NULL;
    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        p += pl;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == ':') {
            p++;
            while (*p && isspace((unsigned char)*p)) p++;
            return p;
        }
    }
    return NULL;
}

int json_get_string(const char *json, const char *key, char *out, size_t out_sz) {
    if (out && out_sz > 0) out[0] = '\0';
    const char *v = json_find_value(json, key);
    if (!v || *v != '"') return -1;
    v++;
    size_t j = 0;
    while (*v && *v != '"' && j + 1 < out_sz) {
        if (*v == '\\' && v[1]) {
            v++;
            if (*v == 'n') out[j++] = '\n';
            else if (*v == 'r') out[j++] = '\r';
            else if (*v == 't') out[j++] = '\t';
            else out[j++] = *v;
        } else {
            out[j++] = *v;
        }
        v++;
    }
    out[j] = '\0';
    return 0;
}

int json_get_int(const char *json, const char *key, int default_val) {
    const char *v = json_find_value(json, key);
    if (!v || (!isdigit((unsigned char)*v) && *v != '-')) return default_val;
    return atoi(v);
}

int64_t json_get_int64(const char *json, const char *key, int64_t default_val) {
    const char *v = json_find_value(json, key);
    if (!v || (!isdigit((unsigned char)*v) && *v != '-')) return default_val;
    return strtoll(v, NULL, 10);
}

bool json_get_bool(const char *json, const char *key, bool default_val) {
    const char *v = json_find_value(json, key);
    if (!v) return default_val;
    if (strncmp(v, "true", 4) == 0) return true;
    if (strncmp(v, "false", 5) == 0) return false;
    return default_val;
}

void detect_local_ip(char *out, size_t out_sz) {
    strcpy(out, "127.0.0.1");
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list) != 0) return;
    for (struct ifaddrs *ifa = list; ifa; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
        if (!(ifa->ifa_flags & IFF_UP) || (ifa->ifa_flags & IFF_LOOPBACK)) continue;
        const unsigned char *b = (const unsigned char *)&((struct sockaddr_in *)ifa->ifa_addr)->sin_addr.s_addr;
        if (b[0] == 0 || b[0] == 127) continue;
        snprintf(out, out_sz, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
        break;
    }
    freeifaddrs(list);
}

static bool ensure_notification_icon(void) {
    static bool ready = false;
    if (ready && access(OFICINA_ICON_PATH, R_OK) == 0) return true;
    ensure_dir_recursive(OFICINA_ICON_DIR);
    if (write_file_atomic(OFICINA_ICON_PATH, (const char *)ICON_PNG, ICON_PNG_LEN) == 0) {
        chmod(OFICINA_ICON_PATH, 0644);
        ready = true;
        return true;
    }
    return false;
}

const char *tr_lang(const char *pt, const char *en, const char *es, const char *fr,
                    const char *de, const char *it, const char *ja, const char *zh) {
    const char *l = g_settings.lang;
    if (!l || !l[0] || strncmp(l, "pt", 2) == 0) return pt;
    if (strncmp(l, "es", 2) == 0) return es ? es : en;
    if (strncmp(l, "fr", 2) == 0) return fr ? fr : en;
    if (strncmp(l, "de", 2) == 0) return de ? de : en;
    if (strncmp(l, "it", 2) == 0) return it ? it : en;
    if (strncmp(l, "ja", 2) == 0) return ja ? ja : en;
    if (strncmp(l, "zh", 2) == 0) return zh ? zh : en;
    return en ? en : pt;
}

static pthread_mutex_t g_notify_mtx = PTHREAD_MUTEX_INITIALIZER;
static char            g_last_ntitle[256] = "";
static char            g_last_nbody[512] = "";
static uint64_t        g_last_nms = 0;

void ps5_notify(const char *title, const char *body, bool is_progress) {
    if (!g_settings.notify_toast) return;
    if (is_progress && g_settings.quiet_notifications) return;

    const char *t = title ? title : OFICINA_NAME;
    const char *b = body ? body : "";

    /* Deduplicate identical notifications within 6 seconds to prevent double toasts. */
    uint64_t now_ms = now_mono_ms();
    pthread_mutex_lock(&g_notify_mtx);
    if (g_last_nms > 0 && (now_ms - g_last_nms) < 6000 &&
        strcmp(g_last_ntitle, t) == 0 && strcmp(g_last_nbody, b) == 0) {
        pthread_mutex_unlock(&g_notify_mtx);
        return;
    }
    snprintf(g_last_ntitle, sizeof(g_last_ntitle), "%s", t);
    snprintf(g_last_nbody, sizeof(g_last_nbody), "%s", b);
    g_last_nms = now_ms;

    static unsigned serial = 0;
    struct timespec ts;
    struct tm utc;
    char created_at[32], id[96];
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0 || !gmtime_r(&ts.tv_sec, &utc)) {
        pthread_mutex_unlock(&g_notify_mtx);
        return;
    }
    strftime(created_at, sizeof(created_at), "%Y-%m-%dT%H:%M:%S.000Z", &utc);
    snprintf(id, sizeof(id), "oficina-%lld-%ld-%u", (long long)ts.tv_sec, ts.tv_nsec, ++serial);
    pthread_mutex_unlock(&g_notify_mtx);

    char tesc[256], besc[512];
    json_escape(tesc, sizeof(tesc), t);
    json_escape(besc, sizeof(besc), b);

    char *payload = (char *)malloc(4096);
    if (!payload) return;
    bool has_icon = ensure_notification_icon();
    int n = snprintf(payload, 4096,
        "{\"rawData\":{"
        "\"viewTemplateType\":\"ToastTemplateB\","
        "\"channelType\":\"SystemFeedback\","
        "\"bundleName\":\"" OFICINA_NAME "\",\"useCaseId\":\"IDC\","
        "\"soundEffect\":\"none\",\"toastOverwriteType\":\"No\","
        "\"isImmediate\":true,\"priority\":100,"
        "\"viewData\":{"
          "%s%s%s"
          "\"message\":{\"body\":\"%s\"},"
          "\"subMessage\":{\"body\":\"%s\"}}},"
        "\"createdDateTime\":\"%s\",\"localNotificationId\":\"%s\"}",
        has_icon ? "\"icon\":{\"type\":\"Url\",\"parameters\":{\"url\":\"" OFICINA_ICON_PATH "\"}}," : "",
        has_icon ? "" : "",
        "",
        tesc, besc[0] ? besc : OFICINA_NAME " | v" OFICINA_VERSION,
        created_at, id);
    if (n > 0 && n < 4096) {
        sceNotificationSend(0xfe, true, payload);
    }
    free(payload);
}

const char *state_to_str(DlState st) {
    switch (st) {
        case DL_STATE_QUEUED:      return "queued";
        case DL_STATE_PROBING:     return "probing";
        case DL_STATE_DOWNLOADING: return "downloading";
        case DL_STATE_PAUSED:      return "paused";
        case DL_STATE_DONE:        return "done";
        case DL_STATE_ERROR:       return "error";
        case DL_STATE_CANCELLED:   return "cancelled";
        default:                   return "error";
    }
}

DlState str_to_state(const char *s) {
    if (!s) return DL_STATE_PAUSED;
    if (strcmp(s, "queued") == 0)      return DL_STATE_QUEUED;
    if (strcmp(s, "probing") == 0)     return DL_STATE_PROBING;
    if (strcmp(s, "downloading") == 0) return DL_STATE_DOWNLOADING;
    if (strcmp(s, "paused") == 0)      return DL_STATE_PAUSED;
    if (strcmp(s, "done") == 0)        return DL_STATE_DONE;
    if (strcmp(s, "error") == 0)       return DL_STATE_ERROR;
    if (strcmp(s, "cancelled") == 0)   return DL_STATE_CANCELLED;
    return DL_STATE_PAUSED;
}
